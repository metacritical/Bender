"""Trace a strictly rounded recurrence from Bender bytecode to linked ARM64.

Run on macOS ARM64 with native executors, Apple Clang and SBCL. The temporary
directory contains the inputs, generated C, disassembly and checked outputs.
AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
import os
from pathlib import Path
import platform
import re
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "test/fixtures/wpo-affine-step.ben"
LISP = """
(defun affine-step (x y z n)
  (declare (type double-float x y z n)
           (optimize (speed 3) (safety 3) (sb-c::float-accuracy 3)))
  (loop for i of-type double-float from 0d0 below n by 1d0
        do (setf x (+ (* x y) z)))
  x)
"""
CASES = [
    (2., 4., 3., 0), (2., 4., 3., 1), (2., 3., -7., 2),
    (1. + 2.**-27, 1. - 2.**-27, -1., 1), (-0., 1., -0., 1),
    (0., 1., 1., 127), (0., 1., 1., 128), (0., 1., 1., 129),
    (2.**-1022, 0.5, 0., 2),
]


def check(ok, message):
    if not ok:
        raise ValueError(message)


def inspect_arithmetic(text, label):
    """Check that each multiply has a dependent add, independent of register names."""
    instructions = re.findall(r"\b(fmul|fadd|fmadd|fmsub|fnmadd|fnmsub)\s+"
                              r"(d\d+),\s*(d\d+),\s*(d\d+)", text.lower())
    check(all(op in ("fmul", "fadd") for op, *_ in instructions), label + ": fused arithmetic")
    products = [i for i, ins in enumerate(instructions) if ins[0] == "fmul"]
    check(products, label + ": no scalar multiply")
    for i in products:
        dest = instructions[i][1]
        check(i + 1 < len(instructions) and instructions[i + 1][0] == "fadd"
              and dest in instructions[i + 1][2:], label + ": missing dependent sum")


def verify(out, compiler_root):
    check(platform.system() == "Darwin" and platform.machine() == "arm64", "requires macOS ARM64")
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    vm = compiler_root / "build/bender"
    env.update(CC="clang", BENDER_NO_PROFILE="1", BENDER_PATH=str(compiler_root / "lib"),
               BENDER_TOOLS=str(compiler_root / "tools"), XDG_CACHE_HOME=str(out / "cache"))

    def run(args, **overrides):
        p = subprocess.run(args, cwd=out, env={**env, **overrides}, capture_output=True,
                           text=True, timeout=300)
        check(p.returncode == 0, f"{args[0]}: {p.stderr}")
        return p.stdout, p.stderr

    if not vm.is_file():
        raise ValueError("build Bender with NATIVE_EXECUTORS=1 first")
    bytecode, _ = run([vm, "--no-jit", APP, "bytecode"])
    (out / "bytecode.txt").write_text(bytecode)
    pcs = re.findall(r"\((\w+) ([^)]+)\)", bytecode)
    mul_pc, = (i for i, row in enumerate(pcs) if row[0] == "mul")
    mul, add = (row[1].split() for row in pcs[mul_pc:mul_pc + 2])
    check(pcs[mul_pc + 1][0] == "add" and mul[0] in add[1:], "unexpected bytecode data flow")
    sbcl = ["sbcl", "--noinform", "--no-sysinit", "--no-userinit", "--non-interactive", "--eval", LISP]
    sb, _ = run([*sbcl, "--eval", "(disassemble #'affine-step)"])
    (out / "sbcl.asm").write_text(sb)
    inspect_arithmetic(sb, "SBCL")
    cc_probe = out / "cc-probe"
    cc_probe.write_text('#!/bin/sh\nexec clang -DBENDER_NATIVE_LOOP_STRIP_PROBE "$@"\n')
    cc_probe.chmod(0o700)
    for arm in ("plain", "app", "boxed", "probe"):
        flags = ["--no-wpo"] if arm == "plain" else ["--production"]
        stdout, stderr = run([vm, "build", APP, *flags, "--no-jit", "--no-pgo",
                              "--no-incremental", "-o", arm], CC=str(cc_probe) if arm == "probe" else "clang",
                             **({"BENDER_NATIVE_LOOP_STRIP": "0"} if arm == "boxed" else {}))
        (out / (arm + ".log")).write_text(stdout + stderr)
    native = out / "app-native"
    c = (native / "native.c").read_text()
    check(c == (out / "probe-native/native.c").read_text(), "probe changed generated C")
    entry, = re.findall(r"^(\d+) affine-step$", (native / "native-executors.txt").read_text(), re.M)
    symbol, = re.findall(rf"NXLS_STRICT_FP int32_t (nxls_nx_{entry}_\d+)\(", c)
    check("NXLS_STRICT_FP int32_t nxls_" not in (out / "boxed-native/native.c").read_text(),
          "boxed control still contains a native loop strip")
    body = c.split(f"int32_t {symbol}(", 1)[1].split("#undef NXLS_RETURN", 1)[0]
    for pc, (dest, lhs, rhs), op in ((mul_pc, mul, "*"), (mul_pc + 1, add, "+")):
        check(f"nxls_d{dest}_ = nxls_d{lhs}_ {op} nxls_d{rhs}_;" in body and
              f"NXLS_RETIRE({pc})" in body, f"PC {pc}: unexpected generated operation")
    for arm in ("plain", "app"):
        directory = out / (arm + "-native")
        arm_id, = re.findall(r"^(\d+) affine-step$", (directory / "native-executors.txt").read_text(), re.M)
        arm_symbol, = re.findall(rf"NXLS_STRICT_FP int32_t (nxls_nx_{arm_id}_\d+)\(",
                                 (directory / "native.c").read_text())
        asm, _ = run(["/usr/bin/objdump", "-d", "--no-show-raw-insn",
                      "--disassemble-symbols=_" + arm_symbol, out / arm])
        (out / (arm + ".asm")).write_text(asm)
        inspect_arithmetic(asm, "linked Bender strip: " + arm)
    rows = []
    for x, y, z, n in CASES:
        v = x
        for _ in range(n):
            v = v * y + z
        bits = struct.pack(">d", v).hex()
        args = list(map(str, (x, y, z, n)))
        lisp_args = " ".join(format(float(a), ".17e").replace("e", "d") for a in args)
        sb_bits, _ = run([*sbcl, "--eval",
                          f'(format t "~16,\'0X" (ldb (byte 64 0) '
                          f'(sb-kernel:double-float-bits (affine-step {lisp_args}))))'])
        check(sb_bits.strip().lower() == bits, f"SBCL {args}")
        for cmd, overrides in (([vm, "--no-jit", APP], {}), ([out / "plain"], {}), ([out / "boxed"], {}),
                               ([out / "app"], {}),
                               ([out / "app"], {"BENDER_NATIVE_FORCE_DEOPT": "1"})):
            actual, _ = run([*cmd, *args], **overrides)
            check(actual.strip() == bits, f"{cmd[0]} {args}: {actual} != {bits}")
        rows.append(" ".join([*args, bits]))
    for label, args, wanted in (("entered", ["0", "1", "1", "129"], 129.),
                                ("refused", ["8", "nil", "1", "0"], 8.)):
        actual, log = run([out / "probe", *args])
        check(actual.strip() == struct.pack(">d", wanted).hex(), "probe output")
        counts, = re.findall(rf"loop-strip-probe {symbol} refused=(\d+) exits=(\d+) interrupts=\d+", log)
        refusals, exits = map(int, counts)
        check(exits > 0 if label == "entered" else refusals > 0 and exits == 0, "strip execution counter")
        (out / ("probe-" + label + ".log")).write_text(log)
    (out / "outputs.txt").write_text("\n".join(rows) + "\n")
    print(run([vm, "-v"])[0].strip(), run(["sbcl", "--version"])[0].strip(),
          f"{len(rows)} bit-exact cases; verified {symbol}, PCs {mul_pc} and {mul_pc + 1}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path, help="new evidence directory")
    parser.add_argument("--root", type=Path, default=ROOT, help="checkout containing the measured compiler")
    args = parser.parse_args()
    verify(args.out.resolve(), args.root.resolve())

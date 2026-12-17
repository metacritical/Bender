"""AI-authored spectral-norm code generation and allocation audit (macOS ARM64)."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import statistics
import subprocess
from tempfile import TemporaryDirectory
import time

ROOT = Path(__file__).resolve().parents[3]
GAME = ROOT / "bench/benchmarksgame"
VM = ROOT / "build/bender"
SBCL = ["sbcl", "--noinform", "--no-userinit", "--no-sysinit", "--non-interactive"]
INSPECT = """
(each f [A Au Atu]
  (def d (disasm f))
  (printf "%s: %d slots" (d :name) (d :slotcount))
  (eachp [pc op] (d :bytecode) (printf "%2d %j" pc op)))
"""
BITS = """
(each n [8 19 64]
  (def data (array/new-filled n 0))
  (for i 0 n (put data i (/ (- i 10) 13)))
  (def out (array/new-filled n 0))
  (each f [Au Atu]
    (f n data out)
    (each x out (printf "%a" x))))
"""
SBCL_INSPECT = """
(progn
  (game-main 100)
  (let* ((n 128)
         (sweeps 512)
         (v (make-array n :element-type ELEMENT :initial-element 1.0d0))
         (w (make-array n :element-type ELEMENT :initial-element 0.0d0)))
    (spectralnorm-au n v w)
    (sb-ext:gc :full t)
    (let ((before (sb-ext:get-bytes-consed)))
      (dotimes (repeat sweeps) (spectralnorm-au n v w))
      (let ((allocated (- (sb-ext:get-bytes-consed) before)))
        (format t "probe ~d ~d ~d~%" (* sweeps n n) allocated
                (sb-kernel:double-float-bits (aref w 0))))))
  (disassemble (function spectralnorm-au))
  (disassemble (function spectralnorm-a)))
"""
SBCL_LOCAL_CALL = """
(declaim (optimize (speed 3) (safety 3)))

(defun local-float (x y)
  (declare (type double-float x y))
  (labels ((local-op (a b)
             (declare (type double-float a b))
             (/ a b)))
    (declare (notinline local-op))
    (+ x (local-op x y))))

(assert (= (local-float 2.0d0 4.0d0) 2.5d0))
(disassemble #'local-float)
"""


def run(cmd, log, env, *, timeout=90, expected=None):
    p = subprocess.run(cmd, cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                       text=True, capture_output=True, timeout=timeout)
    log.write_text(p.stdout + p.stderr)
    if p.returncode or (expected is not None and p.stdout != expected):
        raise ValueError(f"{cmd} failed exit or output check; see {log}")
    return p.stdout


def native_evidence(vm, stock, c, want, n, out, env):
    flags = ["clang", "-O3", "-ffp-contract=off", "-fno-fast-math"]
    run([*flags, "-S", "-emit-llvm", c, "-o", out / "clang.ll"], out / "clang-llvm.log", env)
    run([*flags, "-S", c, "-o", out / "clang.s"], out / "clang-asm.log", env)
    with TemporaryDirectory(dir=out) as temporary:
        scratch = Path(temporary)
        exe = scratch / "clang-spectral"
        run([*flags, c, "-o", exe], out / "clang-build.log", env)
        run([exe, "100"], out / "clang-check.txt", env, expected=want)
        oracle = run([exe, n], out / "clang-bench-answer.txt", env)

        aot = scratch / "aot"
        run([vm, "--aot", stock, "--native", "--no-jit", "--no-auto-pgo", "-o", aot],
            out / "aot-build.log", env)
        run([aot, "100"], out / "aot-check.txt", env, expected=want)
        for name in ("native.c", "native-names.txt", "native-executors.txt"):
            evidence = scratch / "aot-native" / name
            output_name = "aot-native.c.txt" if name == "native.c" else name
            (out / output_name).write_text(evidence.read_text())
    return oracle


def audit(vm, out, blocks):
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "SBCL_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_TOOLS=str(ROOT / "tools"),
               BENDER_NUM_THREADS="1", BENDER_LANES="0")
    for cmd, log in ((["uname", "-smr"], "host.txt"), (["sbcl", "--version"], "sbcl-version.txt"),
                     (["clang", "--version"], "clang-version.txt"),
                     ([vm, "--version"], "bender-version.txt")):
        run(cmd, out / log, env)
    want = (GAME / "expected/spectralnorm.100.out").read_text()
    stock = GAME / "spectralnorm.ben"
    source = stock.read_text()
    opt = "(setdyn :optimize 2)\n" + source
    half = "(/ (* t (+ t 1)) 2)"
    if source.count(half) != 1:
        raise ValueError("unexpected spectral-norm denominator")
    variants = {"stock": source, "opt2": opt, "opt2-half": opt.replace(half, "(* (* t (+ t 1)) 0.5)")}
    files = {}
    bits = None
    for name, text in variants.items():
        path = files[name] = out / f"{name}.ben"
        path.write_text(text)
        definitions = text.split("(defn main ", 1)[0]
        for label, driver in (("bytecode", INSPECT), ("bits", BITS)):
            fixture = out / f"{name}-{label}.ben"
            fixture.write_text(definitions + driver)
            result = run([vm, "--no-jit", fixture], out / f"{name}-{label}.txt", env)
            if label == "bits":
                if len(result.splitlines()) != 182:
                    raise ValueError(f"{name} did not print all Au/Atu results")
                if bits is None:
                    bits = result
                elif bits != result:
                    raise ValueError(f"{name} changed Au/Atu output bits")
        run([vm, "--no-jit", path, "100"], out / f"{name}-check.txt", env, expected=want)

    revision = run(["git", "rev-parse", "HEAD"], out / "revision.txt", env).strip()
    result = {"revision": revision, "bender_sha256": sha256(vm.read_bytes()).hexdigest(),
              "bender": {}, "sbcl": {}, "inputs": {}}
    best = GAME / "sbcl-best/spectralnorm.lisp"
    boxed = GAME / "sbcl/spectralnorm.lisp"
    boxed_text = boxed.read_text()
    inline_site = "(defun spectralnorm-a (i j)"
    if boxed_text.count(inline_site) != 1:
        raise ValueError("unexpected SBCL helper definition")
    inline_only = boxed_text.replace(inline_site, "(declaim (inline spectralnorm-a))\n" + inline_site)
    typed_safe = best.read_text().replace("(safety 0)", "(safety 3)", 1)
    boxed_inline = typed_safe.replace("(simple-array double-float (*))", "simple-vector")
    boxed_inline = boxed_inline.replace(" :element-type 'double-float", "")
    sbcl_sources = {"stock-boxed": (boxed_text, "t"), "stock-inline-only": (inline_only, "t"),
                    "boxed-inline-safe": (boxed_inline, "t"),
                    "packed-safe": (typed_safe, "'double-float"),
                    "packed-best": (best.read_text(), "'double-float")}
    reference_bits = None
    for name, (text, element) in sbcl_sources.items():
        fixture = out / f"{name}.lisp"
        fixture.write_text(text)
        output = run([*SBCL, "--load", fixture, "--eval", SBCL_INSPECT.replace("ELEMENT", element)],
                     out / f"{name}-disasm.txt", env)
        if output.splitlines()[0] + "\n" != want:
            raise ValueError(f"{name} failed rounded benchmark output")
        match = re.search(r"^probe (\d+) (\d+) (\d+)$", output, re.M)
        if not match:
            raise ValueError(f"{name} did not print allocation probe")
        iterations, allocated, first = map(int, match.groups())
        if reference_bits is None:
            reference_bits = first
        elif first != reference_bits:
            raise ValueError(f"{name} changed Au first-row result bits")
        result["sbcl"][name] = dict(iterations=iterations, bytes_consed=allocated, first_bits=first)

    local_call = out / "local-call.lisp"
    local_call.write_text(SBCL_LOCAL_CALL)
    run([*SBCL, "--load", local_call], out / "local-call-disasm.txt", env)

    run([vm, stock, "100"], out / "jit-coverage.txt", dict(env, BENDER_JIT_LOOPS="1", BENDER_JIT_REPORT="1"),
        expected=want)

    c = GAME / "ports/c/spectralnorm.c"
    n = "600"
    oracle = native_evidence(vm, stock, c, want, n, out, env)
    rows = {k: [] for k in variants}
    names = list(rows)
    for block in range(blocks):
        for i in range(len(names)):
            name = names[(block + (i if not block % 2 else -i)) % len(names)]
            usage = out / f"{block}-{name}.time"
            start = time.perf_counter_ns()
            run(["/usr/bin/time", "-l", "-o", usage, vm, "--no-jit", files[name], n],
                out / f"{block}-{name}.out", env, expected=oracle)
            elapsed = (time.perf_counter_ns() - start) / 1e6
            instructions = re.search(r"^\s*(\d+)\s+instructions retired$", usage.read_text(), re.M)
            if not instructions:
                raise ValueError(f"/usr/bin/time did not report instructions; see {usage}")
            rows[name].append(dict(instructions=int(instructions[1]), elapsed_ms=elapsed))
    for name, samples in rows.items():
        result["bender"][name] = dict(samples=samples, instructions=statistics.median(r["instructions"] for r in samples),
                                       ms=statistics.median(r["elapsed_ms"] for r in samples))
    for path in (stock, boxed, best, c):
        result["inputs"][str(path.relative_to(ROOT))] = sha256(path.read_bytes()).hexdigest()
    (out / "summary.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps({key: result[key] for key in ("bender", "sbcl")}, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.add_argument("--bender", type=Path, default=VM)
    parser.add_argument("--blocks", type=int, default=4)
    args = parser.parse_args()
    if args.blocks < 2:
        parser.error("at least two blocks are required")
    audit(args.bender.resolve(), args.out.resolve(), args.blocks)

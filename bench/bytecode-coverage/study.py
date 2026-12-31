#!/usr/bin/env python3
"""Replay the existing scalar studies and P1 peers; retain exact words and native listings.

python3 -B bench/bytecode-coverage/study.py --out NEW_DIR [--linked LINKED_CAPTURE_DIR]
Uses the existing build/bender, Apple Silicon SBCL and optionally linked.py's existing
production P1 images. These are program and value captures, not paired timing trials.
AI-authored by OpenAI GPT-6.2 Astra.
"""
import argparse
import ctypes
import json
import math
from pathlib import Path
import re
import runpy
import struct
import sys

from standard_capture import ROOT, VM, artifact, bytecode, run, write

STUDY = ROOT / "study"
P1 = ROOT / "bench/ttfx-kernels"
KERNELS = STUDY / "bench-study-kernels.ben"
WEIGHTED = ROOT / "test/fixtures/native-weighted-loop.ben"
REF = ROOT / "docs/internals"
INPUTS = REF / "bender-sbcl-study-inputs.json"
HISTORICAL = REF / "bender-sbcl-study-evidence"
LISP = [STUDY / "bench-study-sbcl.lisp", STUDY / "bench-weighted-sbcl.lisp", P1 / "p1.lisp"]
SBCL = ["sbcl", "--noinform", "--no-sysinit", "--no-userinit", "--non-interactive"]
ENV = {"BENDER_NO_PROFILE": "1", "PYTHONDONTWRITEBYTECODE": "1", "LC_ALL": "C"}


def load(path):
    return json.loads(path.read_text())


def checked(dst, label, argv, **env):
    record = run(dst, label, argv, ROOT, {**ENV, **env})
    if record["exit"] != 0:
        raise ValueError(f"{dst}/{label}: exit {record['exit']}; see .err and .json")
    return (dst / (label + ".out")).read_text()


def exact(actual, expected, label):
    if actual != expected:
        raise ValueError(f"{label}: expected {expected}, got {actual}")


def bits(number):
    return struct.pack(">d", number).hex()


def fasl(out, source):
    return out / "sbcl-code" / source.stem / "compiled.fasl"


def capture_code(out, hot):
    code = out / "sbcl-code"
    checked(out, "sbcl-capture", [sys.executable, "-B", ROOT / "tools/sbcl-codegen/capture.py",
                                  "--out", code, *LISP])
    functions = load(code / "summary.json")["functions"]
    matched = {}
    for row in functions:
        name = row["function"].split("::")[-1].lower()
        if name in hot:
            path = code / row["disassembly"]
            if row["instruction_count"] < 1 or "; disassembly for " not in path.read_text():
                raise ValueError(f"missing native instructions: {path}")
            matched[name] = {"listing": artifact(path), "instructions": row["instruction_count"]}
    exact(sorted(matched), sorted(hot), "compiled SBCL functions")
    for src in LISP:
        manifest = load(fasl(out, src).parent / "manifest.json")
        exact(manifest["source_sha256"], artifact(src)["sha256"], str(src))
        exact(manifest["fasl_sha256"], artifact(fasl(out, src))["sha256"], str(fasl(out, src)))
    return matched


def ben_kernel(source, name):
    module = "./" + source.relative_to(ROOT).with_suffix("").as_posix()
    return f'(get-in (require "{module}") [\'{name} :value])'


def module_listing(out, source, functions):
    # A definitions-only file has no application roots; the AOT callgraph may
    # drop exports. Inspect the same required functions the VM replay calls.
    dst = out / "bytecode" / source.stem
    module = "./" + source.relative_to(ROOT).with_suffix("").as_posix()
    program = f"""(def env (require "{module}"))
(each name '[{' '.join(functions)}]
  (def kernel (get-in env [name :value]))
  (printf "DEF\\t%s\\t%s" name (disasm kernel :source))
  (eachp [pc ins] (disasm kernel :bytecode) (printf "INS\\t%d\\t%q" pc ins)))"""
    text = checked(dst, "module", [VM, "--no-jit", "-e", program])
    names = re.findall(r"^DEF\t([^\t]+)\t(.+)\nINS\t0\t", text, re.M)
    exact(names, [(f, source.relative_to(ROOT).as_posix()) for f in functions], str(source))
    return {"listing": artifact(dst / "module.out"), "definitions": functions}


def vm_repetitions(dst, source, name, n, scale, reps):
    # Hex floats preserve every bit, including signed zero; this times no printing.
    program = f'''(def kernel {ben_kernel(source, name)})
(var sum 0)
(repeat {reps} (def value (kernel {n} {scale})) (+= sum value) (printf "call %a" value))
(printf "sum %a" sum)'''
    lines = checked(dst, "vm", [VM, "--no-jit", "-e", program]).splitlines()
    if source == WEIGHTED:
        exact(lines.pop(0), "124875", "weighted fixture's top-level smoke output")
    tags = [line.split()[0] for line in lines]
    exact(tags, ["call"] * reps + ["sum"], "VM output shape")
    words = [bits(float.fromhex(line.split()[1])) for line in lines]
    return words[:-1], words[-1]


def studies(out, inputs):
    golden = {r["name"]: r for r in load(HISTORICAL / "correctness.json")}
    rows = []
    for case in inputs["cases"]:
        name, n, scale, reps = (case[k] for k in ("name", "n", "scale", "repetitions"))
        dst = out / name
        calls, checksum = vm_repetitions(dst, KERNELS, name, n, scale, reps)
        for count, want in [(1, calls[0]), (reps, checksum)]:
            argv = [*SBCL, "--load", fasl(out, LISP[0]), "--eval", "(bench-study-sbcl:main)"]
            result = json.loads(checked(dst, f"sbcl-{count}", argv, STUDY_CASE=name, N=str(n),
                                        SCALE=str(scale), REPS=str(count)))
            exact([result[k] for k in ("mode", "case", "n", "scale", "repetitions", "checksum_bits")],
                  ["sbcl", name, n, scale, count, want], name)
        exact(calls, [golden[name]["result_bits"]] * reps, name + " per-call results")
        exact(checksum, golden[name]["checksum_bits"], name + " checksum")
        rows.append({**case, "result_bits": calls[0], "checksum_bits": checksum})
    return rows


def helpers(out, inputs):
    width = next(c["n"] for c in inputs["cases"] if c["name"] == "study-call")
    edges = (0, width - 1)
    fixtures = {"study-rational-a": [(i, j) for i in edges for j in edges],
                "study-mandel-iter": inputs["mandel_points"]}
    golden = {(p["cr_bits"], p["ci_bits"]): p["bender_bits"]
              for p in load(HISTORICAL / "mandel-point-gate.json")}
    results = {}
    for name, pairs in fixtures.items():
        lines = [f'(def kernel {ben_kernel(KERNELS, name)})']
        forms = []
        for x, y in pairs:
            lines.append(f'(printf "%a %a %a" {x} {y} (kernel {x} {y}))')
            dx, dy = (f"{float(v):.17e}".replace("e", "d") for v in (x, y))
            forms.append(f"(list {dx} {dy} (bench-study-sbcl:{name} {dx} {dy}))")
        body = "(dolist (row (list " + " ".join(forms) + """))
          (format t "~{~(~16,'0x~)~^ ~}~%"
            (mapcar (lambda (x) (ldb (byte 64 0) (sb-kernel:double-float-bits x))) row)))"""
        dst = out / name
        vm = checked(dst, "vm", [VM, "--no-jit", "-e", "\n".join(lines)]).splitlines()
        cl = checked(dst, "sbcl", [*SBCL, "--load", fasl(out, LISP[0]), "--eval", body]).splitlines()
        words = [[bits(float.fromhex(v)) for v in line.split()] for line in vm]
        exact(words, [line.split() for line in cl], name + " operands and results")
        exact([row[:2] for row in words], [[bits(x), bits(y)] for x, y in pairs], name + " inputs")
        if name == "study-mandel-iter":
            for x, y, value in words:
                exact(value, golden[x, y], "archived Mandel point")
        results[name] = words
    return results


def weighted(out):
    dst = out / "weighted"
    calls, checksum = vm_repetitions(dst, WEIGHTED, "weighted-reduction", 1000000, 0.25, 100)
    result = json.loads(checked(dst, "sbcl", [*SBCL, "--load", fasl(out, LISP[1]), "--eval",
                                              "(bench-weighted-sbcl:main)"],
                                SBCL_WEIGHTED_N="1000000", SBCL_WEIGHTED_SCALE="0.25",
                                SBCL_WEIGHTED_REPETITIONS="100"))
    exact(calls, [bits(124999875000)] * 100, "weighted single-call value")
    exact([result[k] for k in ("mode", "n", "repetitions", "checksum_bits")],
          ["sbcl", 1000000, 100, checksum], "weighted")
    exact(checksum, "42a6bcc2a117c000", "weighted archived checksum")
    return {"n": 1000000, "scale": 0.25, "repetitions": 100, "result_bits": calls[0],
            "checksum_bits": checksum, "bender_source": str(WEIGHTED.relative_to(ROOT)),
            "scope": "Source recurrence on the VM; the historical resident experiment used an explicit descriptor."}


def captured_image(linked, source, mode):
    directory = linked / "sources" / source.relative_to(ROOT)
    receipt = load(directory / (mode + ".json"))
    exact(receipt["exit"], 0, f"{source.name}/{mode} linked capture")
    attempt = directory / receipt["attempt"]
    build = load(attempt / "build.json")
    argv = build["argv"]
    image = attempt / "image"
    exact((build["exit"], argv[1:3], argv[argv.index("--backend") + 1], Path(argv[-1]).resolve()),
          (0, ["build", str(source)], mode, image.resolve()), "P1 build provenance")
    return image


def p1(out, linked, revision):
    n = "10000"  # run_p1.py's default workload size
    expected = runpy.run_path(str(P1 / "p1_oracle.py"))["grid_bytes"]()
    checks = {"sbcl": [*SBCL, "--load", fasl(out, LISP[2]), "--end-toplevel-options", n]}
    images = {}
    if linked:
        cap = load(linked / "capture.json")
        exact(cap["revision"], revision, "linked revision")
        exact(cap["vm_sha256"], artifact(VM)["sha256"], "linked runtime")
        source_hashes = {src["source"]: src["sha256"] for src in cap["files"]}
    for name in ("p1", "p1-split"):
        source = P1 / (name + ".ben")
        checks[name + "-vm"] = [VM, "--no-jit", source, n]
        if linked:
            exact(source_hashes[str(source.relative_to(ROOT))], artifact(source)["sha256"], str(source))
            for mode in ("c", "direct"):
                image = captured_image(linked, source, mode)
                label = name + "-" + mode
                images[label] = artifact(image)
                checks[label] = [image, n]  # top-level application, not a runner accepting a source argument
    seconds = {}
    for label, cmd in checks.items():
        lines = checked(out / "p1", label, cmd).splitlines()
        if len(lines) != 12 or not lines[2].startswith("seconds="):
            raise ValueError(f"{label}: expected two probes, kernel interval and nine results")
        numbers = lines[:2] + lines[3:]
        if label == "sbcl":
            if not all(re.fullmatch(r"[0-9A-F]{16}", v) for v in numbers):
                raise ValueError("invalid P1 SBCL word")
            words = bytes.fromhex("".join(numbers))
        else:
            words = b"".join(struct.pack(">d", float.fromhex(v)) for v in numbers)
        exact(words, struct.pack(">dd", 1.0, 1.0) + expected, label)
        seconds[label] = float(lines[2][8:])
        if not math.isfinite(seconds[label]) or seconds[label] < 0:
            raise ValueError(f"{label}: invalid kernel interval")
    return {"iterations": int(n), "oracle": "bench/ttfx-kernels/p1_oracle.py:grid_bytes",
            "grid_hex": expected.hex(), "probes_hex": bits(1.0) * 2,
            "kernel_seconds": seconds, "existing_images": images}


def capture(out, linked):
    out.mkdir(parents=True, exist_ok=False)
    revision = checked(out, "revision", ["git", "rev-parse", "HEAD"]).strip()
    version = checked(out, "vm-version", [VM, "-v"]).strip()
    if revision[:9] not in version or ctypes.CDLL(None).fegetround() != 0:
        raise ValueError("expected matching Bender revision and round-to-nearest environment")
    inputs = load(INPUTS)
    exact(artifact(KERNELS)["sha256"], inputs["bender_source_sha256"], "fixed Bender source")
    exact(artifact(LISP[0])["sha256"], inputs["sbcl_source_sha256"], "fixed SBCL source")
    names = [c["name"] for c in inputs["cases"]]
    hot = names + ["study-rational-a", "study-mandel-iter", "weighted-kernel", "out-quad"]
    listings = capture_code(out, hot)
    bender = {str(src.relative_to(ROOT)): module_listing(out, src, functions)
              for src, functions in [(KERNELS, hot[:8]), (WEIGHTED, ["weighted-reduction"])]}
    for src, functions in [(P1 / "p1.ben", ["out-quad"]), (P1 / "p1-split.ben", ["out-quad", "p1-loop"])]:
        bc = bytecode(src, out / "bytecode" / src.stem, ENV)
        if not bc["ok"] or not set(functions) <= set(bc["definitions"]):
            raise ValueError(f"missing Bender definitions in {src}")
        bender[str(src.relative_to(ROOT))] = bc
    result = {"revision": revision, "vm_version": version,
              "sbcl_version": checked(out, "sbcl-version", ["sbcl", "--version"]).strip(),
              "inputs": artifact(INPUTS), "sbcl_hot_functions": listings, "bender_bytecode": bender,
              "six_cases": studies(out, inputs), "helper_operand_result_bits": helpers(out, inputs),
              "weighted": weighted(out), "p1": p1(out, linked, revision),
              "legacy_paths": "study/bench-study-build.sh and study/bench-study-correct.py reference moved test/bench-study-* files. Invoked study/ sources directly."}
    write(out / "summary.json", result)
    print(f"{len(names)} fixed cases; {len(listings)} native hot functions; "
          f"{len(result['p1']['kernel_seconds'])} oracle-checked P1 programs. {out / 'summary.json'}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--linked", type=Path, help="linked.py capture with completed P1 C/direct builds")
    args = parser.parse_args()
    capture(args.out.resolve(), args.linked.resolve() if args.linked else None)

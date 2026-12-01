"""AI-authored Clang PGO comparison for all eight vendored Julia microbenchmarks."""
import argparse
import hashlib
import itertools
import json
import math
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import time

REPO = Path(__file__).resolve().parents[3]
SUITE = REPO / "bench/micro/upstream"
BENDER = SUITE / "bender/perf.ben"
JULIA = SUITE / "julia/perf.jl"
NAMES = ("recursion_fibonacci", "parse_integers", "userfunc_mandelbrot", "recursion_quicksort",
         "iteration_pi_sum", "matrix_statistics", "matrix_multiply", "print_to_file")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def output(*cmd):
    return subprocess.check_output(cmd, text=True, cwd=REPO).strip()


def build(root, label, flags, env):
    binary = root / label
    cmd = ["xcrun", "clang", "-O2", "-g", "-std=c99", "-Isrc/include", "-Isrc/conf",
           "-fvisibility=hidden", "-fPIC", "-DBENDER_NATIVE_EXECUTORS", "-rdynamic", *flags,
           "build/c/bender.c", "build/c/shell.c", "-lm", "-lpthread", "-ldl", "-o", str(binary)]
    with (root / f"{label}.log").open("w") as log:
        subprocess.run(cmd, cwd=REPO, env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
    return {"command": cmd, "sha256": digest(binary)}


def run_suite(cmd, tag, env):
    load = os.getloadavg()[0]
    t = time.perf_counter()
    proc = subprocess.run(cmd, cwd=REPO, env=env, text=True, capture_output=True, check=True)
    wall = time.perf_counter() - t
    ms = {}
    for line in proc.stdout.splitlines():
        language, name, elapsed = line.split(",")
        value = float(elapsed)
        if language != tag or name in ms or not (math.isfinite(value) and value > 0):
            raise ValueError(f"invalid timing: {line}")
        ms[name] = value
    if tuple(ms) != NAMES:
        raise ValueError(f"incomplete or reordered suite: {list(ms)}")
    return {"kernel_ms": ms, "wall_s": wall, "load_before": load, "load_after": os.getloadavg()[0]}


def validate(root, env):
    # Time-free driver, identical kernel bodies. All eight Bender entries return a
    # number; for printfd also check every emitted byte against an independent oracle.
    src = BENDER.read_text()
    before = src.index("(defn timeit ")
    after = src.index("# -----", before)
    body = '(defn timeit [name thunk] (printf "%s,%.17g" name (thunk)))\n'
    check = root / "check.ben"
    check.write_text((src[:before] + body + src[after:]).replace('"/dev/null"', '(os/getenv "PRINT_CHECK")'))
    expected_bytes = "".join(f"{i} {i + 1}\n" for i in range(1, 100001)).encode()
    rows = {}
    for label in ("standard", "pgo"):
        file = root / f"check-{label}.txt"
        proc = subprocess.run([root / label, check], cwd=REPO, env=dict(env, PRINT_CHECK=str(file)),
                              text=True, capture_output=True, check=True)
        lines = [line.split(",") for line in proc.stdout.splitlines()]
        if tuple(name for name, value in lines) != NAMES or file.read_bytes() != expected_bytes:
            raise ValueError(f"{label}: failed workload/output checks")
        rows[label] = dict(lines)
    if rows["standard"] != rows["pgo"] or not all(math.isfinite(float(x)) for x in rows["pgo"].values()):
        raise ValueError(f"VM result mismatch: {rows}")
    for name, expected in (("recursion_fibonacci", "6765"), ("userfunc_mandelbrot", "14791"),
                           ("iteration_pi_sum", "1.6448340718480652"), ("print_to_file", "100000")):
        if rows["pgo"][name] != expected:
            raise ValueError(f"unexpected {name}: {rows['pgo'][name]}")
    return {"returned_values": rows, "print_bytes": len(expected_bytes),
            "print_sha256": hashlib.sha256(expected_bytes).hexdigest()}


def main(root):
    root.mkdir(parents=True, exist_ok=False)
    settings = {"BENDER_NO_PROFILE": "1", "BENDER_NATIVE_EXECUTORS": "0", "BENDER_TIMESLICE": "1",
                "JULIA_NUM_THREADS": "1", "OPENBLAS_NUM_THREADS": "1", "VECLIB_MAXIMUM_THREADS": "1",
                "OMP_NUM_THREADS": "1", "SDKROOT": output("xcrun", "--show-sdk-path")}
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "LLVM_PROFILE_"))}
    env.update(settings)
    sources = [BENDER, JULIA, REPO / "build/c/bender.c", REPO / "build/c/shell.c"]
    receipt = {"authorship": "AI-authored experiment", "revision": output("git", "rev-parse", "HEAD"),
               "host": platform.platform(), "clang": output("xcrun", "clang", "--version").splitlines()[0],
               "julia": output("julia", "--version"), "settings": settings,
               "sources": {str(p.relative_to(REPO)): digest(p) for p in sources}, "builds": {}, "blocks": []}
    for name, flags in (("standard", []), ("training-vm", ["-fprofile-instr-generate"])):
        receipt["builds"][name] = build(root, name, flags, env)
    # One sweep of all workloads, at their normal sizes, using a distinct seed
    # for random inputs and two calls per kernel (one warm-up, one measured).
    training = root / "training.ben"
    src = BENDER.read_text()
    if src.count("(def NITER 5)") != 1 or src.count("(math/rng 1776)") != 4:
        raise ValueError("unexpected training source")
    training.write_text(src.replace("(def NITER 5)", "(def NITER 1)").replace("(math/rng 1776)", "(math/rng 1777)"))
    raw = root / "suite.profraw"
    run_suite([root / "training-vm", training], "bender", dict(env, LLVM_PROFILE_FILE=str(raw)))
    merged = root / "suite.profdata"
    subprocess.run(["xcrun", "llvm-profdata", "merge", raw, "-o", merged], check=True)
    receipt["training"] = {"script_sha256": digest(training), "profile_sha256": digest(merged)}
    receipt["builds"]["pgo"] = build(root, "pgo", [f"-fprofile-instr-use={merged}",
                                       "-Werror=profile-instr-out-of-date", "-Werror=profile-instr-unprofiled"], env)
    receipt["validation"] = validate(root, env)
    arms = {"julia": [shutil.which("julia"), "--startup-file=no", "-t1", JULIA],
            "standard": [root / "standard", BENDER], "pgo": [root / "pgo", BENDER]}
    # Two position- and order-balanced cycles. Retain every completed block.
    for order in list(itertools.permutations(arms)) * 2:
        block = {arm: run_suite(arms[arm], "julia" if arm == "julia" else "bender", env) for arm in order}
        receipt["blocks"].append(block)
        (root / "partial.json").write_text(json.dumps(receipt, indent=2) + "\n")
    (root / "partial.json").rename(root / "results.json")
    for name in NAMES:
        times = [statistics.median(b[a]["kernel_ms"][name] for b in receipt["blocks"]) for a in arms]
        print(name, *times, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new scratch directory")
    main(parser.parse_args().output.resolve())

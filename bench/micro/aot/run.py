"""AI-authored diagnostic: compare Julia, Bender VM and three offline images."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import time

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
SUITE = HERE.parent / "upstream"
VM = REPO / "build/bender"
BENDER = SUITE / "bender/perf.ben"
JULIA = SUITE / "julia/perf.jl"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(root):
    root.mkdir(mode=0o700, parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    settings = dict(BENDER_TOOLS=str(REPO / "tools"), BENDER_NO_PROFILE="1",
                    BENDER_TIMESLICE="1", JULIA_NUM_THREADS="1", OPENBLAS_NUM_THREADS="1",
                    OMP_NUM_THREADS="1", VECLIB_MAXIMUM_THREADS="1")
    env.update(settings)
    julia = shutil.which("julia")
    if not julia:
        raise RuntimeError("Julia required")
    def output(*cmd):
        return subprocess.check_output(cmd, cwd=REPO, env=env, text=True).strip()

    expected = json.loads((HERE.parent / "vm-pgo/results-2026-12-01.json").read_text())["validation"]
    names = list(expected["returned_values"]["standard"])
    arms = {"julia": [julia, "--startup-file=no", "-t1", str(JULIA)], "vm": [str(VM), str(BENDER)]}
    receipt = {"authorship": "AI-authored comparison", "revision": output("git", "rev-parse", "HEAD"),
               "settings": settings, "host": platform.platform(), "clang": output("cc", "--version"),
               "julia": output(julia, "--version"), "blas": output(julia, "--startup-file=no", "-t1", "-e",
               "using LinearAlgebra; println(BLAS.get_config()); println(BLAS.get_num_threads())"),
               "hashes": {str(p.relative_to(REPO)): digest(p) for p in
                          (BENDER, JULIA, VM, REPO / "build/libbender.a")},
               "builds": {}, "validation": {}, "blocks": []}
    for arm in ("plain", "native", "native-strips"):
        binary = root / arm
        args = [] if arm == "plain" else ["--native", "--no-auto-pgo"]
        opts = dict(BENDER_NATIVE_EXECUTORS="0" if arm == "plain" else "1",
                    BENDER_NATIVE_SCALAR_STRIPS="1" if arm == "native-strips" else "0")
        cmd = [str(VM), "--aot", str(BENDER), *args, "-o", str(binary)]
        begin = time.perf_counter()
        log = subprocess.run(cmd, cwd=REPO, env=dict(env, **opts), text=True,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (root / f"{arm}.build.log").write_text(log.stdout)
        log.check_returncode()
        receipt["builds"][arm] = {"command": cmd, "settings": opts, "sha256": digest(binary),
                                  "build_s": time.perf_counter() - begin,
                                  "codegen": [s for s in log.stdout.splitlines()
                                              if s.startswith(("native-executor ", "native-skip ", "native-lib "))]}
        arms[arm] = [str(binary)]
    receipt["commands"] = arms
    for arm, cmd in arms.items():
        if arm == "julia":
            continue  # The vendored Julia suite executes its own assertions.
        dst = root / f"{arm}.txt"
        lines = subprocess.check_output(cmd, cwd=REPO, env=dict(env, BENDER_MICRO_CHECK_FILE=str(dst)),
                                        text=True).splitlines()
        rows = [line.split(",")[1:] for line in lines if line.startswith("check,")]
        if [name for name, _ in rows] != names:
            raise ValueError(f"{arm}: missing or repeated check row")
        vals = dict(rows)
        # The archived reference is host/library specific for the BLAS result.
        if vals != expected["returned_values"]["standard"] or digest(dst) != expected["print_sha256"]:
            raise ValueError(f"{arm}: result mismatch {vals}, {digest(dst)}")
        receipt["validation"][arm] = {"values": vals, "print_bytes": dst.stat().st_size, "print_sha256": digest(dst)}
    # Five fresh launches per arm. Each occupies every launch position once.
    labels = list(arms)
    for block_index in range(len(labels)):
        order = [labels[(block_index + k) % len(labels)] for k in (0, 1, 4, 2, 3)]
        block = {}
        for arm in order:
            load = os.getloadavg()[0]
            begin = time.perf_counter()
            p = subprocess.run(arms[arm], cwd=REPO, env=env, text=True, capture_output=True, check=True)
            wall = time.perf_counter() - begin
            rows = [s.split(",") for s in p.stdout.splitlines()]
            if [name for _, name, _ in rows] != names:
                raise ValueError(f"{arm}: unexpected timing rows {rows}")
            ms = {name: float(value) for tag, name, value in rows}
            if any(tag != ("julia" if arm == "julia" else "bender") for tag, _, _ in rows) or not all(
                    t > 0 and math.isfinite(t) for t in ms.values()):
                raise ValueError(f"{arm}: invalid timing {rows}")
            block[arm] = dict(kernel_ms=ms, wall_s=wall, load_before=load, load_after=os.getloadavg()[0])
        receipt["blocks"].append(block)
        (root / "partial.json").write_text(json.dumps(receipt, indent=2) + "\n")
    (root / "partial.json").rename(root / "results.json")
    for name in names:
        print(name, *(statistics.median(b[a]["kernel_ms"][name] for b in receipt["blocks"]) for a in labels))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="new scratch directory")
    run(parser.parse_args().directory.resolve())

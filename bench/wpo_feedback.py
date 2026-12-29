"""AI-authored held-out Stage 1 comparison; independent of canonical scores."""
import argparse
import hashlib
import itertools
import json
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess
import time

from bench_all import ROOT


def digest(data):
    return hashlib.sha256(data).hexdigest()


def measure(out, name, size, blocks):
    source = ROOT / "bench/benchmarksgame" / (name + ".ben")
    compiler = ROOT / "build/bender"
    base = out / name
    base.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_JIT="off", BENDER_NUM_THREADS="1", BENDER_LANES="0",
               XDG_CACHE_HOME=str(base / "cache"), BENDER_AUTO_PGO_MIN_CALLS="1")
    quiet = dict(env, BENDER_NO_PROFILE="1")
    train = "1000"

    def run(argv, settings=quiet):
        return subprocess.run(argv, env=settings, cwd=base, stdin=subprocess.DEVNULL,
                              capture_output=True, check=True, timeout=300)

    def build(arm, label, flags):
        exe = base / arm
        result = run([compiler, "build", source, "--no-jit", "--no-incremental",
                      *flags, "-o", exe], env)
        log = result.stdout + result.stderr
        (base / (label + ".log")).write_bytes(log)
        emitted = (base / (arm + "-native/native.c")).read_bytes()
        return {"binary": digest(exe.read_bytes()), "generated": digest(emitted),
                "branch_hints": emitted.count(b"WPO branch"),
                "accepted": sum(map(int, re.findall(rb"wpo-profile .*?accepted=(\d+)", log)))}

    report = {"training": train, "held_out": size, "source": digest(source.read_bytes()),
              "arms": {}, "blocks": []}
    arms = report["arms"]
    arms["native"] = build("native", "native", ["--no-wpo", "--no-pgo"])
    arms["static"] = build("static", "static", ["--production", "--no-pgo"])
    report["cold"] = build("trained", "cold", ["--production"])
    if report["cold"]["accepted"] or arms["static"]["accepted"]:
        raise RuntimeError("unexpected profile on cold build")
    expected = run([compiler, "--no-jit", source, train]).stdout
    if run([base / "trained", train], dict(env, BENDER_WPO_TRAIN_VM="1")).stdout != expected:
        raise RuntimeError("training output mismatch")
    arms["trained"] = build("trained", "trained", ["--production"])
    if not arms["trained"]["accepted"]:
        raise RuntimeError(f"{name}: no accepted training evidence; see {base}/trained.log")
    oracle = run([compiler, "--no-jit", source, size]).stdout
    report["output"] = digest(oracle)
    for arm in arms:
        for settings in (quiet, dict(quiet, BENDER_NATIVE_FORCE_DEOPT="1",
                                    BENDER_NATIVE_NO_CONTINUATION="1")):
            if run([base / arm, size], settings).stdout != oracle:
                raise RuntimeError(f"{arm}: held-out output mismatch")

    orders = list(itertools.permutations(arms))
    for index in range(blocks):
        row = {}
        for arm in orders[index % len(orders)]:
            with (base / "stdout").open("wb") as stream:
                start = time.perf_counter_ns()
                result = subprocess.run([base / arm, size], env=quiet, cwd=base,
                                        stdin=subprocess.DEVNULL, stdout=stream,
                                        stderr=subprocess.PIPE, check=True, timeout=300)
                row[arm] = (time.perf_counter_ns() - start) / 1e6
            if result.stderr or (base / "stdout").read_bytes() != oracle:
                raise RuntimeError(f"{arm}: unexpected timed output")
        report["blocks"].append(row)
    report["median_ms"] = {arm: statistics.median(b[arm] for b in report["blocks"])
                           for arm in arms}
    print(name, report["median_ms"], arms["trained"], flush=True)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--blocks", type=int, default=6)
    args = parser.parse_args()
    if args.blocks <= 0 or args.blocks % 6:
        parser.error("--blocks must be a positive multiple of six")
    out = args.out.resolve()
    out.mkdir(parents=True)
    report = {"platform": platform.platform(), "compiler": digest((ROOT / "build/bender").read_bytes()),
              "revision": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT,
                                                  text=True).strip()}
    for name, size in (("fasta", "700000"), ("nbody", "500000")):
        report[name] = measure(out, name, size, args.blocks)
        (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()

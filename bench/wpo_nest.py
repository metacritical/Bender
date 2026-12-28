"""AI-authored ARM64 native N-body qualification, independent of Game scores."""
import argparse
import json
import os
from pathlib import Path
import platform
import re
from statistics import median
import subprocess
from time import perf_counter_ns

from bench_all import ROOT, PASSES


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True)
    game = ROOT / "bench/benchmarksgame"
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_TOOLS=str(ROOT / "tools"))
    flags = {f"BENDER_WPO_{key}": "1" for key in PASSES}
    arms = ["off", "wpo", "c"]
    for arm in ["off", "wpo", "probe"]:
        extra = ["--ldflags", "-DBENDER_NATIVE_LOOP_STRIP_PROBE"] if arm == "probe" else []
        with (out / (arm + ".log")).open("wb") as log:
            subprocess.run([ROOT / "build/bender", "--aot", game / "nbody.ben", "--native",
                            "--no-auto-pgo", "--no-jit", *extra, "-o", out / arm],
                           env=env if arm == "off" else {**env, **flags}, cwd=ROOT,
                           check=True, stdout=log, stderr=subprocess.STDOUT)
    subprocess.run(["cc", "-O3", "-ffp-contract=off", "-fno-fast-math",
                    game / "ports/c/nbody.c", "-lm", "-o", out / "c"], check=True)

    def run(arm, size, expected):
        start = perf_counter_ns()
        proc = subprocess.run([out / arm, str(size)], env=env, capture_output=True, check=True)
        ms = (perf_counter_ns() - start) / 1e6
        if proc.stdout != expected or (arm != "probe" and proc.stderr):
            raise RuntimeError((arm, proc.stdout, proc.stderr))
        return ms, proc.stderr.decode()

    oracle = (game / "expected/nbody.1000.out").read_bytes()
    _, log = run("probe", 1000, oracle)
    reads = sum(map(int, re.findall(r"numeric-prefix \S+ reads=(\d+)", log)))
    if not reads:
        raise RuntimeError("no optimized reads observed")
    steps = 500000
    expected = subprocess.check_output([out / "c", str(steps)])
    for arm in arms:
        run(arm, 1000, oracle)
        run(arm, steps, expected)
    blocks = []
    for i in range(12):
        order = arms[i % 3:] + arms[:i % 3]
        if i % 2:
            order.reverse()
        blocks.append({arm: run(arm, steps, expected)[0] for arm in order})
    report = dict(revision=subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip(),
                  platform=platform.platform(), steps=steps, probe_reads_at_1000=reads,
                  stdout=expected.decode(), blocks_ms=blocks,
                  median_ms={arm: median(row[arm] for row in blocks) for arm in arms},
                  paired_ratio=median(row["wpo"] / row["off"] for row in blocks))
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    print(report["median_ms"], report["paired_ratio"])


if __name__ == "__main__":
    main()

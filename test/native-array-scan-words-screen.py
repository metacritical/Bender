#!/usr/bin/env python3
"""AI-authored matched C/ARM64 read-scan benchmark, with full demand checks."""

import argparse
import hashlib
import json
import os
from itertools import permutations
from pathlib import Path
import random
from statistics import geometric_mean, median
import subprocess
from time import monotonic_ns


def screen(root, output, compact):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_LANES="0")
    result = {
        "authorship": "AI-authored matched read-only scan benchmark",
        "status": "running",
        "machine": subprocess.check_output(
            ["/usr/sbin/sysctl", "-n", "machdep.cpu.brand_string"], text=True
        ).strip(),
        "compiler": (root / "compiler.txt").read_text().splitlines()[0],
        "sha256": {Path(p).name: sha for sha, p in
                   (line.split(maxsplit=1) for line in (root / "sha256.txt").read_text().splitlines())},
        "before": os.getloadavg(),
        "cases": {},
    }
    def check_artifacts():
        for name in ("probe", "qsort.ben", "scan-glue.h"):
            assert hashlib.sha256((root / name).read_bytes()).hexdigest() == result["sha256"][name]

    check_artifacts()
    with output.open("x"):
        pass

    def save():
        output.write_text(json.dumps(result, indent=2) + "\n")

    rng = random.Random(20261204)
    for case in ("qsort", "scan"):
        variants = ("c", "raw", "compact") if compact else ("c", "raw")
        orders = list(permutations(variants)) * (3 if compact else 8)
        rng.shuffle(orders)
        calls, warmups = (24, 2) if case == "qsort" else (2048, 32)
        trials = []
        data = result["cases"][case] = {"trials": trials}
        for order in orders:
            pair = {}
            for arm in order:
                command = [root / "probe", root / "qsort.ben", case, arm]
                start = monotonic_ns()
                p = subprocess.run(command, check=True, env=env, text=True, capture_output=True, timeout=60)
                wall = monotonic_ns() - start
                row = json.loads(p.stdout)
                assert (row["arm"], row["case"], row["calls"], row["warmups"]) == (arm, case, calls, warmups)
                assert row["cells"] == 5000 and row["batches"] and row["credits"]
                assert 0 < row["elapsed_ns"] < wall
                oracle = {k: v for k, v in row.items() if k not in ("arm", "elapsed_ns")}
                if case == "qsort":
                    assert "vector" in oracle
                else:
                    assert oracle["credits"] == 9999
                assert data.setdefault("oracle", oracle) == oracle
                pair[arm] = {"elapsed_ns": row["elapsed_ns"], "process_ns": wall}
            trials.append({"order": order, "arms": pair})
            save()
        arms = [row["arms"] for row in trials]
        data["median_ms_per_call"] = {
            a: median(t[a]["elapsed_ns"] for t in arms) / (calls * 1_000_000) for a in variants
        }
        data["comparison"] = {}
        for a in variants[1:]:
            ratios = [t[a]["elapsed_ns"] / t["c"]["elapsed_ns"] for t in arms]
            data["comparison"][a] = {"paired_over_c": geometric_mean(ratios),
                                     "wins": sum(r < 1 for r in ratios)}
        print(case, data["median_ms_per_call"], data["comparison"], flush=True)
    check_artifacts()
    result.update(status="complete", after=os.getloadavg())
    save()


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("artifacts", type=Path)
    p.add_argument("receipt", type=Path)
    p.add_argument("--compact", action="store_true", help="include the compact ARM64 leaf")
    a = p.parse_args()
    screen(a.artifacts.resolve(strict=True), a.receipt, a.compact)

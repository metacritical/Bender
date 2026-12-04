#!/usr/bin/env python3
"""AI-authored matched, full-demand canonical pisum benchmark harness."""

import argparse
import hashlib
from itertools import permutations
import json
import os
from pathlib import Path
import random
from statistics import geometric_mean, median
import subprocess
from time import monotonic_ns


def screen(root, output, batched):
    driver = root / "native-backend-pisum"
    source = root / "pisum.ben"
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_LANES="0")
    compiler = (root / "compiler.txt").read_text().splitlines()[0]
    arms = ("c", "carry", "batched") if batched else ("c", "raw", "carry")
    orders = list(permutations(arms)) * 2
    random.Random(20261204).shuffle(orders)
    trials = []
    oracle = None

    with output.open("x"):
        pass
    report = {
        "authorship": "AI-authored canonical pisum screen",
        "status": "running",
        "roi": "warm complete source function, region dispatch via matched breakpoint harness",
        "machine": subprocess.check_output(["/usr/sbin/sysctl", "-n", "machdep.cpu.brand_string"],
                                           text=True).strip(),
        "compiler": compiler,
        "flags": (root / "flags.txt").read_text().strip(),
        "sha256": {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                   for p in (driver, source, root / "pisum-glue.c")},
        "before": os.getloadavg(),
        "trials": trials,
    }

    def save():
        output.write_text(json.dumps(report, indent=2) + "\n")

    for order in orders:
        pair = {}
        for arm in order:
            start = monotonic_ns()
            p = subprocess.run([driver, source, arm], env=env, check=True, text=True,
                               capture_output=True, timeout=60)
            process_ns = monotonic_ns() - start
            row = json.loads(p.stdout)
            assert row["arm"] == arm and process_ns > row["elapsed_ns"] > 0
            assert (row["map_ns"] > 0) == (arm != "c")
            contract = {k: v for k, v in row.items() if k not in ("arm", "elapsed_ns", "map_ns")}
            assert contract["entries_per_call"] == contract["array_stores_per_call"] == 500
            assert contract["timed_calls"] == 3 and contract["warmup_calls"] == 1
            if oracle is None:
                oracle = contract
            assert contract == oracle
            pair[arm] = {k: row[k] for k in ("elapsed_ns", "map_ns")} | {"process_ns": process_ns}
        trials.append({"order": order, "arms": pair})
        save()
    rows = [{a: t["arms"][a]["elapsed_ns"] for a in arms} for t in trials]
    report["oracle"] = oracle
    report["summary"] = {
        a: {
            "median_ms_per_call": median(r[a] for r in rows) / 3_000_000,
            "paired_over_c": geometric_mean(r[a] / r["c"] for r in rows),
            "wins_vs_c": sum(r[a] < r["c"] for r in rows),
            "map_median_us": median(t["arms"][a]["map_ns"] for t in trials) / 1_000,
        }
        for a in arms
    }
    report.update(status="complete", after=os.getloadavg())
    save()
    print(json.dumps(report["summary"], indent=2))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("build_directory", type=Path)
    p.add_argument("receipt", type=Path)
    p.add_argument("--batched", action="store_true", help="measure C, register carry and the batched leaf")
    a = p.parse_args()
    screen(a.build_directory.resolve(strict=True), a.receipt, a.batched)

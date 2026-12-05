#!/usr/bin/env python3
"""AI-authored matched screen of the C and in-memory ARM64 loop prototypes."""

import argparse
import hashlib
import json
import math
import os
from pathlib import Path
from statistics import geometric_mean, median
import subprocess


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def screen(executable, output, candidate):
    source = Path(__file__).resolve().parent / "fixtures/native-scalar-loop.ben"
    n, repetitions = 4096, 2048
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_LANES="0")
    report = {
        "authorship": "AI-authored scalar-region backend screen",
        "status": "running", "n": n, "repetitions": repetitions, "candidate": candidate,
        "input_sha256": {"driver": sha(executable), "fixture": sha(source)},
        "before": os.getloadavg(), "cases": {},
    }

    def save():
        output.write_text(json.dumps(report, indent=2) + "\n")

    def run(case, backend):
        p = subprocess.run([str(executable), case, backend, str(n), "0.25", str(repetitions), str(source)],
                           check=True, timeout=60, env=env, text=True, capture_output=True)
        row, = [json.loads(line) for line in p.stdout.splitlines() if line.startswith("{")]
        assert row["case"] == case and row["backend"] == backend
        assert (row["n"], row["repetitions"]) == (n, repetitions)
        assert row["source_vm_oracle"] and row["instrumented"] is False
        assert row["preflight_only"] is False and row["elapsed_ns"] > 0
        return row

    def contract(row):
        return {k: v for k, v in row.items() if k not in ("backend", "elapsed_ns")}

    arms = ("c", candidate)
    for case in ("branch-weighted", "branch-extra", "branch-copy", "branch-root"):
        oracle = contract(run(case, "c"))
        assert contract(run(case, candidate)) == oracle
        trials = []
        data = report["cases"][case] = {"oracle": oracle, "trials": trials}
        for i in range(8):
            order = arms if i % 2 == 0 else arms[::-1]
            rows = {a: run(case, a) for a in order}
            assert all(contract(row) == oracle for row in rows.values())
            trials.append({"order": order, "elapsed_ns": {a: r["elapsed_ns"] for a, r in rows.items()}})
            save()
        values = {a: [t["elapsed_ns"][a] for t in trials] for a in arms}
        ratios = [raw / c for c, raw in zip(values["c"], values[candidate])]
        assert all(math.isfinite(x) and x > 0 for x in ratios)
        data["median_ms"] = {a: median(v) / 1_000_000 for a, v in values.items()}
        data["paired_candidate_over_c"] = geometric_mean(ratios)
        data["candidate_wins"] = sum(x < 1 for x in ratios)
        print(case, data["median_ms"], f"{candidate}/C={data['paired_candidate_over_c']:.3f}", flush=True)
    report.update(status="complete", after=os.getloadavg())
    save()


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("driver", type=Path)
    p.add_argument("receipt", type=Path)
    p.add_argument("--candidate", choices=("raw", "carry"), default="raw")
    args = p.parse_args()
    with args.receipt.open("x"):
        pass
    screen(args.driver.resolve(strict=True), args.receipt, args.candidate)

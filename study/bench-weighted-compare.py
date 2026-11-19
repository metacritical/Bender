#!/usr/bin/env python3
"""AI-authored fixed matched Bender/SBCL comparison; no retries or tuning."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import random
import re
import signal
import statistics
import subprocess

p = argparse.ArgumentParser()
p.add_argument("manifest", type=Path)
p.add_argument("output", type=Path)
a = p.parse_args()
m = json.loads(a.manifest.read_text())
for name, expected in m["files"].items():
    if hashlib.sha256(Path(name).read_bytes()).hexdigest() != expected:
        raise RuntimeError("changed frozen input: " + name)
a.output.mkdir(parents=True, exist_ok=False)
(a.output / "manifest.json").write_text(json.dumps(m, indent=2) + "\n")
(a.output / "protocol.json").write_text(json.dumps({
    "pairs": 16, "warmup_each": 1, "iterations_per_call": 1000000,
    "calls": 100, "scale": 0.25, "bootstrap_seed": 20261118,
    "bootstrap_resamples": 10000, "outlier_policy": "retain all",
    "order": "alternating bender/sbcl then sbcl/bender",
    "timeout_seconds": 120,
}, indent=2) + "\n")

def run(mode, name):
    env = {**os.environ, "BENDER_NO_PROFILE": "1"}
    env.pop("SBCL_WEIGHTED_DISASSEMBLE", None)
    proc = subprocess.Popen(["/usr/bin/time", "-l", *m["commands"][mode]],
                            text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            start_new_session=True, env=env)
    timeout = False
    try:
        out, err = proc.communicate(timeout=120)
    except subprocess.TimeoutExpired:
        timeout = True
        os.killpg(proc.pid, signal.SIGKILL)
        out, err = proc.communicate()
    (a.output / (name + ".stdout")).write_text(out)
    (a.output / (name + ".stderr")).write_text(err)
    status = "timeout" if timeout else str(proc.returncode)
    (a.output / (name + ".status")).write_text(status + "\n")
    if timeout or proc.returncode:
        raise RuntimeError(name + " failed " + status + "; no retry")
    row = json.loads(out)
    if row["n"] != 1000000 or row["repetitions"] != 100 or row["checksum_bits"].lower() != "42a6bcc2a117c000":
        raise RuntimeError(name + " numerical/workload mismatch; no retry")
    if (mode == "bender" and row.get("mode") != "resident") or (mode == "sbcl" and row.get("mode") != "sbcl"):
        raise RuntimeError(name + " wrong execution mode")
    if not (isinstance(row["elapsed_ns"], (int, float)) and math.isfinite(row["elapsed_ns"]) and row["elapsed_ns"] > 0):
        raise RuntimeError(name + " invalid elapsed interval")
    row["language"] = mode
    for key, pattern in [("process_instructions", r"(\d+)\s+instructions retired"),
                         ("process_cycles", r"(\d+)\s+cycles elapsed")]:
        match = re.search(pattern, err)
        row[key] = int(match[1]) if match else None
    return row

for mode in ["bender", "sbcl"]:
    run(mode, "warmup-" + mode)
rows = []
for i in range(16):
    order = ["bender", "sbcl"] if i % 2 == 0 else ["sbcl", "bender"]
    pair = {mode: run(mode, f"pair-{i:02d}-{mode}") for mode in order}
    rows.append({"index": i, "order": order, **pair})
    (a.output / "pairs.json").write_text(json.dumps(rows, indent=2) + "\n")
    print(f"pair{i:02d}: " + " ".join(f"{x}={pair[x]['elapsed_ns']}ns/{pair[x]['process_instructions']}inst" for x in order), flush=True)

rng = random.Random(20261118)
def summary(key):
    if any(r[x][key] is None for r in rows for x in ["bender", "sbcl"]):
        return None
    logs = [math.log(r["sbcl"][key] / r["bender"][key]) for r in rows]
    boot = sorted(math.exp(statistics.mean(rng.choices(logs, k=16))) for _ in range(10000))
    return {"bender_median": statistics.median(r["bender"][key] for r in rows),
            "sbcl_median": statistics.median(r["sbcl"][key] for r in rows),
            "sbcl_bender_geomean": math.exp(statistics.mean(logs)),
            "paired_bootstrap95": [boot[249], boot[9749]]}

result = {key: summary(key) for key in ["elapsed_ns", "process_instructions", "process_cycles"]}
result["scope"] = "weighted loop only; different scheduler and startup semantics; process counters not body counts"
(a.output / "summary.json").write_text(json.dumps(result, indent=2) + "\n")
print(json.dumps(result, indent=2))

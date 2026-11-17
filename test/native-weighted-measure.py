#!/usr/bin/env python3
"""AI-authored fixed same-executable 16-pair weighted-loop protocol.
Run only after correctness and activation gates. No retries or trimming.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import random
import re
import statistics
import subprocess
import os
import signal

p = argparse.ArgumentParser()
p.add_argument("executable", type=Path)
p.add_argument("output", type=Path)
a = p.parse_args()
exe = a.executable.resolve()
a.output.mkdir(exist_ok=False, parents=True)
(a.output / "protocol.json").write_text(json.dumps({
    "executable": str(exe), "sha256": hashlib.sha256(exe.read_bytes()).hexdigest(),
    "pairs": 16, "n": 1000000, "repetitions": 100,
    "order": "alternating control,resident then resident,control",
    "warmup": "one child each, excluded", "bootstrap_seed": 20261117,
    "bootstrap_resamples": 10000, "outlier_policy": "retain all",
}, indent=2) + "\n")
manifest_path = exe.parent / "build-manifest.json"
manifest = json.loads(manifest_path.read_text())
for name, expected in manifest["files"].items():
    assert hashlib.sha256(Path(name).read_bytes()).hexdigest() == expected, name
(a.output / "build-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
checksum = None

def run(mode, label):
    global checksum
    proc = subprocess.Popen(["/usr/bin/time", "-l", str(exe), mode],
                            text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            start_new_session=True)
    timed_out = False
    try:
        stdout, stderr = proc.communicate(timeout=120)
    except subprocess.TimeoutExpired:
        timed_out = True
        os.killpg(proc.pid, signal.SIGKILL)
        stdout, stderr = proc.communicate()
    (a.output / (label + ".stdout")).write_text(stdout)
    (a.output / (label + ".stderr")).write_text(stderr)
    status = "timeout" if timed_out else str(proc.returncode)
    (a.output / (label + ".status")).write_text(status + "\n")
    if timed_out or proc.returncode:
        raise RuntimeError(f"{label} failed {status}; no retry")
    row = json.loads(stdout)
    assert row["mode"] == mode and row["n"] == 1000000 and row["repetitions"] == 100
    if checksum is None:
        checksum = row["checksum_bits"]
    assert checksum == row["checksum_bits"], "output mismatch; no retry"
    for key, pattern in [("process_instructions", r"(\d+)\s+instructions retired"),
                         ("process_cycles", r"(\d+)\s+cycles elapsed")]:
        m = re.search(pattern, stderr)
        row[key] = int(m[1]) if m else None
    return row

for mode in ["control", "resident"]:
    run(mode, "warmup-" + mode)
pairs = []
for i in range(16):
    modes = ["control", "resident"] if i % 2 == 0 else ["resident", "control"]
    rows = {mode: run(mode, f"pair-{i:02d}-{mode}") for mode in modes}
    pairs.append({"index": i, "order": modes, **rows})
    (a.output / "pairs.json").write_text(json.dumps(pairs, indent=2) + "\n")
    print(f"pair {i:02d}: " + " ".join(f"{m}={rows[m]['elapsed_ns']}" for m in modes), flush=True)

rng = random.Random(20261117)
def result(key):
    if any(row[m][key] is None for row in pairs for m in ["control", "resident"]):
        return None
    logs = [math.log(row["resident"][key] / row["control"][key]) for row in pairs]
    boot = sorted(math.exp(statistics.mean(rng.choices(logs, k=16))) for _ in range(10000))
    return {"resident_control_geomean": math.exp(statistics.mean(logs)),
            "paired_bootstrap95": [boot[249], boot[9749]],
            "control_median": statistics.median(row["control"][key] for row in pairs),
            "resident_median": statistics.median(row["resident"][key] for row in pairs)}
summary = {key: result(key) for key in ["elapsed_ns", "process_instructions", "process_cycles"]}
summary["checksum_bits"] = checksum
summary["scope"] = "weighted scalar reduction only; same executable; boundary costs included"
(a.output / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
print(json.dumps(summary, indent=2))

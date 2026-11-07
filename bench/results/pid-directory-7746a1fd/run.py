#!/usr/bin/env python3
"""P1 (pid directory) regression check: 1M wave.ben, pre-P1 vs P1, plus the
1M density check (test/lanes-1m-regression.ben, 4 lanes, 1M parked procs).

    python3 bench/results/pid-directory-ba57d0bf/run.py \
        --pre tmp/pre-p1-bin/bender --post tmp/p1-bin/bender \
        --out bench/results/pid-directory-ba57d0bf

Method as bench/code-cache-run.py: inherited BENDER_*/JANET_* cleared,
BENDER_LANES=11, BENDER_NO_PROFILE=1, batch 1, fresh process per trial,
600 s timeout, strictly sequential, arm order alternating per repetition,
load1 gate before every trial (> 6: wait up to 5 min, else run and flag;
flagged trials are excluded from medians but kept).
"""
import argparse
import hashlib
import json
import os
import re
import statistics
import subprocess
import time
from pathlib import Path

KV = re.compile(r"([a-z_]+)=([0-9.]+)")


def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def gate():
    load = os.getloadavg()[0]
    waited = 0
    while load > 6.0 and waited < 300:
        time.sleep(15)
        waited += 15
        load = os.getloadavg()[0]
    return round(load, 2), waited, load > 6.0


def run(argv, env_extra, out, name):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update({"BENDER_NO_PROFILE": "1"})
    env.update(env_extra)
    load, waited, flagged = gate()
    t0 = time.monotonic()
    try:
        p = subprocess.run(argv, env=env, capture_output=True, text=True, timeout=600)
        code, so, se, to = p.returncode, p.stdout, p.stderr, False
    except subprocess.TimeoutExpired as e:
        code, to = None, True
        so = e.stdout.decode() if isinstance(e.stdout, bytes) else (e.stdout or "")
        se = e.stderr.decode() if isinstance(e.stderr, bytes) else (e.stderr or "")
    wall = (time.monotonic() - t0) * 1000
    (out / "logs" / f"{name}.stdout").write_text(so)
    (out / "logs" / f"{name}.stderr").write_text(se)
    metrics = {}
    for line in se.splitlines():
        if "total_ms=" in line:
            metrics = {k: float(v) for k, v in KV.findall(line)}
    return {"name": name, "load1_before": load, "load_wait_s": waited, "flagged": flagged,
            "exit": code, "timed_out": to, "external_wall_ms": round(wall, 1),
            "metrics": metrics, "stdout_tail": so[-300:]}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pre", required=True)
    ap.add_argument("--post", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--reps", type=int, default=3)
    args = ap.parse_args()
    out = Path(args.out)
    (out / "logs").mkdir(parents=True, exist_ok=False)
    arms = {"pre-P1": args.pre, "P1": args.post}
    meta = {"binaries": {k: {"path": v, "sha256": sha(v)} for k, v in arms.items()},
            "wave": {"path": "bench/cross-runtime/wave.ben",
                     "sha256": sha("bench/cross-runtime/wave.ben"), "n": 1000000,
                     "env": {"BENDER_LANES": "11", "BENDER_NO_PROFILE": "1"}},
            "density": {"path": "test/lanes-1m-regression.ben",
                        "sha256": sha("test/lanes-1m-regression.ben")},
            "started": time.strftime("%Y-%m-%dT%H:%M:%S%z")}
    trials = []
    with open(out / "trials.jsonl", "w") as j:
        for rep in range(1, args.reps + 1):
            order = list(arms) if rep % 2 == 1 else list(reversed(list(arms)))
            for arm in order:
                t = run([arms[arm], "bench/cross-runtime/wave.ben", "1000000"],
                        {"BENDER_LANES": "11"}, out, f"wave-r{rep}-{arm}")
                t.update({"workload": "wave", "arm": arm, "rep": rep,
                          "ok": t["exit"] == 0 and "procs=1000000 result=1000000" in t["stdout_tail"]})
                trials.append(t)
                j.write(json.dumps(t, sort_keys=True) + "\n"); j.flush()
                print(f"wave r{rep} {arm:6s} load={t['load1_before']} flag={t['flagged']} ok={t['ok']} {t['metrics']}", flush=True)
        for arm in ["P1", "pre-P1"]:
            t = run([arms[arm], "test/lanes-1m-regression.ben"], {}, out, f"density-{arm}")
            t.update({"workload": "density", "arm": arm, "rep": 1,
                      "ok": t["exit"] == 0 and "clean shutdown reached" in (t["stdout_tail"] + open(out / "logs" / f"density-{arm}.stderr").read()[-300:])})
            trials.append(t)
            j.write(json.dumps(t, sort_keys=True) + "\n"); j.flush()
            print(f"density {arm:6s} load={t['load1_before']} flag={t['flagged']} ok={t['ok']} exit={t['exit']} wall_ms={t['external_wall_ms']}", flush=True)
    meta["finished"] = time.strftime("%Y-%m-%dT%H:%M:%S%z")
    (out / "run.json").write_text(json.dumps(meta, indent=2, sort_keys=True) + "\n")
    summary = {}
    for arm in arms:
        rows = [t for t in trials if t["workload"] == "wave" and t["arm"] == arm and t["ok"] and not t["flagged"]]
        cell = {"used": len(rows)}
        for k in ("spawn_ms", "wave_ms", "total_ms"):
            v = [r["metrics"][k] for r in rows if k in r["metrics"]]
            if v:
                cell[k] = {"median": statistics.median(v), "min": min(v), "max": max(v)}
        summary[arm] = cell
    (out / "summary.json").write_text(json.dumps(summary, indent=2, sort_keys=True) + "\n")


if __name__ == "__main__":
    main()

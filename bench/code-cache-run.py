#!/usr/bin/env python3
"""Code cache on/off vs saved baseline: sequential, rotated, load-gated runs.

Run from the repository root:

    python3 bench/code-cache-run.py --out bench/results/code-cache-<rev>

Method (mirrors bench/wave-controlled-run.py and the lanes audit manifest):
fresh process per trial, inherited BENDER_*/JANET_* cleared, BENDER_LANES=11,
BENDER_NO_PROFILE=1, BENDER_SPAWN_BATCH unset (batch 1), timeout 600 s.
Trials are strictly sequential. Before each trial load1 is read; above the
threshold the runner waits (up to --load-wait s) for it to drop and, if it does
not, runs anyway and FLAGS the trial. Flagged trials are reported but excluded
from medians. Failures and timeouts are recorded, never dropped.

Writes <out>/trials.jsonl (one line per trial, appended and flushed), stdout
and stderr per trial under <out>/logs/, and <out>/summary.json.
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

ARMS = {
    "CC-on": {"bin": "tmp/cc-bench/bender-cc", "env": {}},
    "CC-off": {"bin": "tmp/cc-bench/bender-cc", "env": {"BENDER_CODE_CACHE": "0"}},
    "BASE": {"bin": "tmp/batch-experiments/bender-baseline", "env": {}},
}
# Saved-baseline fenced source: the audit's tuple-compatible diagnostic (the
# saved revision predates the uniform handle accessors wave-fenced.ben uses).
AUDIT_DIR = "bench/results/lanes-" + "rel" + "ease-ea372ca2"
WORKLOADS = {
    "wave": {"src": {"*": "bench/cross-runtime/wave.ben"},
             "arms": ["CC-on", "CC-off", "BASE"]},
    "wave-fenced": {"src": {"*": "bench/cross-runtime/wave-fenced.ben",
                            "BASE": AUDIT_DIR + "/baseline-wave-fenced.ben"},
                    "arms": ["CC-on", "CC-off", "BASE"]},
    "wave-defproc": {"src": {"*": "bench/cross-runtime/wave-defproc.ben"},
                     "arms": ["CC-on", "CC-off"]},
}
SIZES = [100000, 500000, 1000000]
METRIC = re.compile(r"([a-z_]+)=([0-9.]+)")


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def rotate(seq, k):
    k %= len(seq)
    return seq[k:] + seq[:k]


def base_env():
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env["BENDER_LANES"] = "11"
    env["BENDER_NO_PROFILE"] = "1"
    return env


def gate(threshold, max_wait):
    load = os.getloadavg()[0]
    waited = 0.0
    while load > threshold and waited < max_wait:
        time.sleep(15)
        waited += 15
        load = os.getloadavg()[0]
    return load, waited, load > threshold


def parse(stdout, stderr):
    metrics = {}
    for line in stderr.splitlines():
        if line.startswith("procs="):
            for key, value in METRIC.findall(line):
                metrics[key] = float(value)
    result = None
    for line in stdout.splitlines():
        m = re.match(r"procs=(\d+) result=(\d+)", line.strip())
        if m:
            result = (int(m.group(1)), int(m.group(2)))
    return metrics, result


def run_trial(out, idx, rep, workload, arm, n, args):
    spec = ARMS[arm]
    src = WORKLOADS[workload]["src"].get(arm, WORKLOADS[workload]["src"]["*"])
    env = base_env()
    env.update(spec["env"])
    argv = [spec["bin"], src, str(n)]
    load, waited, flagged = gate(args.load_threshold, args.load_wait)
    name = f"{idx:03d}-r{rep}-{workload}-{arm}-n{n}"
    started = time.monotonic()
    timed_out = False
    try:
        proc = subprocess.run(argv, env=env, capture_output=True, text=True,
                              timeout=args.timeout)
        code, stdout, stderr = proc.returncode, proc.stdout, proc.stderr
    except subprocess.TimeoutExpired as exc:
        timed_out = True
        code = None
        stdout = exc.stdout.decode() if isinstance(exc.stdout, bytes) else (exc.stdout or "")
        stderr = exc.stderr.decode() if isinstance(exc.stderr, bytes) else (exc.stderr or "")
    wall = time.monotonic() - started
    (out / "logs" / f"{name}.stdout").write_text(stdout)
    (out / "logs" / f"{name}.stderr").write_text(stderr)
    metrics, result = parse(stdout, stderr)
    ok = (not timed_out and code == 0 and result is not None and result[1] == n)
    return {
        "index": idx, "rep": rep, "workload": workload, "arm": arm, "n": n,
        "argv": argv, "env_overrides": {"BENDER_LANES": "11", "BENDER_NO_PROFILE": "1",
                                        **spec["env"]},
        "load1_before": round(load, 2), "load_wait_s": waited, "flagged": flagged,
        "exit": code, "timed_out": timed_out, "ok": ok,
        "result": result[1] if result else None,
        "metrics": metrics, "external_wall_s": round(wall, 3),
        "log": f"logs/{name}",
    }


def summarize(trials):
    cells = {}
    for t in trials:
        cells.setdefault((t["workload"], t["n"], t["arm"]), []).append(t)
    summary = []
    for (workload, n, arm), rows in sorted(cells.items()):
        good = [r for r in rows if r["ok"] and not r["flagged"]]
        entry = {"workload": workload, "n": n, "arm": arm, "trials": len(rows),
                 "passed": sum(1 for r in rows if r["ok"]),
                 "flagged": sum(1 for r in rows if r["flagged"]),
                 "used": len(good), "phases": {}}
        keys = sorted({k for r in good for k in r["metrics"] if k.endswith("_ms")})
        for key in keys + ["external_wall_s"]:
            vals = [(r["metrics"].get(key) if key != "external_wall_s"
                     else r["external_wall_s"] * 1000.0) for r in good]
            vals = [v for v in vals if v is not None]
            if vals:
                name = "external_wall_ms" if key == "external_wall_s" else key
                entry["phases"][name] = {"median": statistics.median(vals),
                                         "min": min(vals), "max": max(vals)}
        summary.append(entry)
    return summary


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", required=True)
    ap.add_argument("--reps", type=int, default=3)
    ap.add_argument("--timeout", type=float, default=600)
    ap.add_argument("--load-threshold", type=float, default=6.0)
    ap.add_argument("--load-wait", type=float, default=300)
    args = ap.parse_args()
    out = Path(args.out)
    (out / "logs").mkdir(parents=True, exist_ok=False)
    meta = {"started": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
            "binaries": {arm: {"path": s["bin"], "sha256": sha256(s["bin"])}
                         for arm, s in ARMS.items()},
            "sources": {w: {a: {"path": p, "sha256": sha256(p)} for a, p in s["src"].items()}
                        for w, s in WORKLOADS.items()},
            "sizes": SIZES, "reps": args.reps, "timeout_s": args.timeout,
            "load_threshold": args.load_threshold, "load_wait_s": args.load_wait,
            "cpu_count": os.cpu_count()}
    (out / "run.json").write_text(json.dumps(meta, indent=2) + "\n")
    trials = []
    idx = 0
    with open(out / "trials.jsonl", "w") as journal:
        for rep in range(args.reps):
            for n in rotate(SIZES, rep):
                for workload in rotate(list(WORKLOADS), rep):
                    for arm in rotate(WORKLOADS[workload]["arms"], rep):
                        idx += 1
                        t = run_trial(out, idx, rep + 1, workload, arm, n, args)
                        trials.append(t)
                        journal.write(json.dumps(t, sort_keys=True) + "\n")
                        journal.flush()
                        print(f"{idx:3d} r{rep + 1} {workload:12s} {arm:6s} n={n:>7d} "
                              f"load={t['load1_before']:5.2f}{' FLAG' if t['flagged'] else ''} "
                              f"ok={t['ok']} wall={t['external_wall_s']:.2f}s {t['metrics']}",
                              flush=True)
    meta["finished"] = time.strftime("%Y-%m-%dT%H:%M:%S%z")
    (out / "run.json").write_text(json.dumps(meta, indent=2) + "\n")
    (out / "summary.json").write_text(json.dumps(summarize(trials), indent=2) + "\n")


if __name__ == "__main__":
    main()

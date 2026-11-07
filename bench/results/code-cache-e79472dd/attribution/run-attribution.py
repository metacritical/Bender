#!/usr/bin/env python3
"""CC-on vs CC-off 1M spawn-phase attribution with the P0 lane probes.

Run from the repository root with a frozen copy of the binary:

    python3 bench/results/code-cache-e79472dd/attribution/run-attribution.py \
        --bin tmp/attr-<sha>/bender --out bench/results/code-cache-e79472dd/attribution

Two workloads per arm and repetition:
  * timed  -- bench/cross-runtime/wave.ben, unmodified (the timing numbers);
  * probe  -- wave-probe.ben (same spawn loop/wave + lanes-stats snapshots
              every 100K spawns, at the end of spawn and at the end).
Optional --fenced adds bench/cross-runtime/wave-fenced.ben timed runs.

Method as bench/code-cache-run.py: inherited BENDER_*/JANET_* cleared,
BENDER_LANES=11, BENDER_NO_PROFILE=1, BENDER_SPAWN_BATCH unset (batch 1),
fresh process, 600 s timeout, strictly sequential, arm order alternating per
repetition, load1 gate before EVERY trial (> 6: wait up to 5 min, else run and
flag; flagged trials are kept but excluded from medians). trials.jsonl keeps
every trial; logs/ keeps raw stdout/stderr.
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

ARMS = {"CC-on": {}, "CC-off": {"BENDER_CODE_CACHE": "0"}}
HERE = Path(__file__).resolve().parent
WORKLOADS = {
    "timed": Path("bench/cross-runtime/wave.ben"),
    "probe": HERE / "wave-probe.ben",
    "fenced": Path("bench/cross-runtime/wave-fenced.ben"),
}
KV = re.compile(r"([a-z_0-9]+)=(-?[0-9][0-9.e+-]*)")
CACHE_KV = re.compile(r":([a-z-]+) (-?[0-9][0-9.e+-]*|true|false)")


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def load_gate():
    load = os.getloadavg()[0]
    waited = 0
    while load > 6.0 and waited < 300:
        time.sleep(15)
        waited += 15
        load = os.getloadavg()[0]
    return load, waited, load > 6.0


def parse(stderr):
    metrics, probes, cache = {}, {}, {}
    for line in stderr.splitlines():
        if line.startswith("procs=") or line.startswith("submit") or "total_ms=" in line:
            metrics.update({k: float(v) for k, v in KV.findall(line)})
        elif line.startswith("probe "):
            tag = line.split(" ", 2)[1]
            probes[tag] = {k: float(v) for k, v in KV.findall(line)}
        elif line.startswith("cache "):
            tag = line.split(" ", 2)[1]
            cache[tag] = {k: (v if v in ("true", "false") else float(v))
                          for k, v in CACHE_KV.findall(line)}
    return metrics, probes, cache


def run_trial(args, out, idx, rep, arm, workload):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update({"BENDER_LANES": "11", "BENDER_NO_PROFILE": "1"})
    env.update(ARMS[arm])
    load, waited, flagged = load_gate()
    argv = [args.bin, str(WORKLOADS[workload]), str(args.n)]
    started = time.monotonic()
    try:
        p = subprocess.run(argv, env=env, capture_output=True, text=True, timeout=600)
        code, so, se, to = p.returncode, p.stdout, p.stderr, False
    except subprocess.TimeoutExpired as e:
        code, to = None, True
        so = e.stdout.decode() if isinstance(e.stdout, bytes) else (e.stdout or "")
        se = e.stderr.decode() if isinstance(e.stderr, bytes) else (e.stderr or "")
    wall = time.monotonic() - started
    name = f"{idx:02d}-r{rep}-{workload}-{arm}"
    (out / "logs" / f"{name}.stdout").write_text(so)
    (out / "logs" / f"{name}.stderr").write_text(se)
    metrics, probes, cache = parse(se)
    ok = (not to and code == 0 and f"procs={args.n} result={args.n}" in so)
    return {"index": idx, "rep": rep, "arm": arm, "workload": workload, "n": args.n,
            "load1_before": round(load, 2), "load_wait_s": waited, "flagged": flagged,
            "exit": code, "timed_out": to, "ok": ok, "external_wall_ms": round(wall * 1000, 1),
            "metrics": metrics, "probes": probes, "cache": cache, "log": f"logs/{name}"}


def med(vals):
    vals = [v for v in vals if v is not None]
    if not vals:
        return None
    return {"median": statistics.median(vals), "min": min(vals), "max": max(vals), "n": len(vals)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--n", type=int, default=1000000)
    ap.add_argument("--reps", type=int, default=3)
    ap.add_argument("--fenced", action="store_true")
    args = ap.parse_args()
    out = Path(args.out)
    (out / "logs").mkdir(parents=True, exist_ok=False)
    workloads = ["timed", "probe"] + (["fenced"] if args.fenced else [])
    meta = {"binary": args.bin, "binary_sha256": sha(args.bin), "n": args.n, "reps": args.reps,
            "sources": {w: {"path": str(WORKLOADS[w]), "sha256": sha(WORKLOADS[w])} for w in workloads},
            "env": {"BENDER_LANES": "11", "BENDER_NO_PROFILE": "1", "BENDER_SPAWN_BATCH": "unset"},
            "arms": ARMS, "cpu_count": os.cpu_count(),
            "started": time.strftime("%Y-%m-%dT%H:%M:%S%z")}
    trials, idx = [], 0
    with open(out / "trials.jsonl", "w") as journal:
        for rep in range(1, args.reps + 1):
            order = list(ARMS) if rep % 2 == 1 else list(reversed(list(ARMS)))
            for workload in workloads:
                for arm in order:
                    idx += 1
                    t = run_trial(args, out, idx, rep, arm, workload)
                    trials.append(t)
                    journal.write(json.dumps(t, sort_keys=True) + "\n")
                    journal.flush()
                    m = t["metrics"]
                    print(f"{idx:02d} r{rep} {workload:6s} {arm:6s} load={t['load1_before']} "
                          f"flag={t['flagged']} ok={t['ok']} spawn={m.get('spawn_ms')} "
                          f"wave={m.get('wave_ms')} total={m.get('total_ms')}", flush=True)
    meta["finished"] = time.strftime("%Y-%m-%dT%H:%M:%S%z")
    (out / "run.json").write_text(json.dumps(meta, indent=2, sort_keys=True) + "\n")
    summary = {}
    for workload in workloads:
        for arm in ARMS:
            rows = [t for t in trials if t["arm"] == arm and t["workload"] == workload]
            used = [t for t in rows if t["ok"] and not t["flagged"]]
            cell = {"trials": len(rows), "used": len(used),
                    "flagged": sum(t["flagged"] for t in rows),
                    "failed": sum(not t["ok"] for t in rows)}
            keys = sorted({k for t in used for k in t["metrics"]})
            cell["metrics"] = {k: med([t["metrics"].get(k) for t in used]) for k in keys}
            cell["external_wall_ms"] = med([t["external_wall_ms"] for t in used])
            if workload == "probe":
                for tag in ("spawn-end", "end"):
                    pk = sorted({k for t in used for k in t["probes"].get(tag, {})})
                    cell[tag] = {k: med([t["probes"].get(tag, {}).get(k) for t in used]) for k in pk}
            summary[f"{workload}/{arm}"] = cell
    (out / "summary.json").write_text(json.dumps(summary, indent=2, sort_keys=True) + "\n")


if __name__ == "__main__":
    main()

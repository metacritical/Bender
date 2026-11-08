#!/usr/bin/env python3
"""Summarize trials.jsonl: per group (trial name without -rN), the median and
range of each key metric over clean trials (exit 0, not flagged), plus the
failure and flag counts. Writes summary.json and prints markdown tables.

    python3 summarize.py bench/results/p2-<hash>
"""
import json, re, statistics, sys
from pathlib import Path

KEYS = {
    "wave": ["spawn_ms", "wave_ms", "total_ms"],
    "fenced": ["submit_ms", "fence_ms", "ready_wave_ms", "total_ms"],
    "fenced16": ["submit_ms", "fence_ms", "ready_wave_ms", "total_ms"],
    "comms": ["same_lane_msgs_s", "cross_lane_msgs_s", "fanout_msgs_s"],
    "hop": ["same_us", "cross_us", "ratio"],
    "density": ["max_rss_bytes", "peak_footprint_bytes", "time_real_s"],
    "rss": ["max_rss_bytes", "peak_footprint_bytes", "spawn_all_ms", "lane_majors"],
    "drain": ["spawn_ms", "wave_ms", "total_ms"],
    "prof": ["same_lane_msgs_s", "cross_lane_msgs_s", "spawn_ms", "wave_ms", "total_ms"],
    "phase": ["spawn_ms", "drain_ms", "wave_ms", "total_ms", "backlog_at_t1",
              "wave.completion_minors", "wave.cm_ms_nothing", "wave.cm_ms_work", "wave.cm_ms_global",
              "wave.scoped_minors", "wave.scoped_minor_ms", "wave.scoped_minors_other",
              "wave.scoped_minor_ms_other", "wave.global_minors", "wave.global_minor_ms",
              "wave.majors", "wave.major_ms", "wave.tasks_run", "wave.wakes", "wave.polls",
              "wave.handoffs", "wave.procs_spawned", "wave.main_majors", "wave.main_major_ms",
              "drain.procs_spawned", "drain.majors", "drain.major_ms", "drain.scoped_minors_other",
              "drain.scoped_minor_ms_other", "drain.global_minors", "drain.global_minor_ms",
              "spawn.majors", "spawn.major_ms", "spawn.global_minors", "spawn.global_minor_ms",
              "spawn.scoped_minors_other", "spawn.scoped_minor_ms_other", "spawn.procs_spawned"],
    "stall": ["spawn_ms", "wave_ms", "total_ms"],
}

def group(name):
    return re.sub(r"-r\d+$", "", name)

def main():
    out = Path(sys.argv[1])
    trials = [json.loads(l) for l in (out / "trials.jsonl").read_text().splitlines() if l.strip()]
    groups = {}
    for t in trials:
        groups.setdefault(group(t["name"]), []).append(t)
    summary = {}
    for g, ts in groups.items():
        kind = g.split("-")[0]
        clean = [t for t in ts if t["exit"] == 0 and not t["flagged"]]
        row = {"n": len(ts), "clean": len(clean),
               "failed": [{"name": t["name"], "exit": t["exit"], "timed_out": t["timed_out"]}
                          for t in ts if t["exit"] != 0],
               "flagged": [t["name"] for t in ts if t["flagged"]],
               "load1": [t["load1_before"] for t in ts], "metrics": {}}
        for k in KEYS.get(kind, []):
            vals = [t["metrics"][k] for t in clean if k in t["metrics"]]
            if vals:
                row["metrics"][k] = {"median": statistics.median(vals), "min": min(vals),
                                     "max": max(vals), "n": len(vals)}
        summary[g] = row
    (out / "summary.json").write_text(json.dumps(summary, indent=2))
    for g in sorted(summary):
        r = summary[g]
        ms = ", ".join(f"{k}={v['median']:.6g} [{v['min']:.6g}..{v['max']:.6g}]"
                       for k, v in r["metrics"].items())
        fl = f" FAILED={[(f['name'], f['exit']) for f in r['failed']]}" if r["failed"] else ""
        fg = f" FLAGGED={r['flagged']}" if r["flagged"] else ""
        print(f"{g}: clean {r['clean']}/{r['n']} load1={r['load1']}{fl}{fg} :: {ms}")

if __name__ == "__main__":
    main()

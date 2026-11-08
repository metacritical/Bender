#!/usr/bin/env python3
"""P2 benchmark set: baseline 7a5a7f84 vs P2, plus the P2 no-drain variant.

    python3 run.py --base tmp/p2-base/bender --p2 tmp/p2-bin/bender \
        --nodrain tmp/p2-nodrain/bender --out bench/results/p2-<hash>

Method (as bench/results/pid-directory-7746a1fd/run.py): inherited
BENDER_*/JANET_* cleared, BENDER_NO_PROFILE=1, fresh process per trial,
strictly sequential, arm order alternating per repetition, load1 gate before
every trial (> 6: wait up to 5 min, else run and flag; flagged trials are
excluded from medians but kept). BENDER_LANES=11 for the wave runs.
"""
import argparse, hashlib, json, os, re, statistics, subprocess, time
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

def run(argv, env_extra, out, name, timeout=900, time_l=False):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env["BENDER_NO_PROFILE"] = "1"
    env.update(env_extra)
    if time_l:
        argv = ["/usr/bin/time", "-l"] + argv
    load, waited, flagged = gate()
    t0 = time.monotonic()
    try:
        p = subprocess.run(argv, env=env, capture_output=True, text=True, timeout=timeout)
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
        if "total_ms=" in line or line.startswith("hop ") or "same-lane:" in line:
            metrics.update({k: float(v) for k, v in KV.findall(line)})
        m = re.search(r"same-lane:\s+\d+ round trips \(\d+ sends\) in ([0-9.]+)s = (\d+) msgs/s", line)
        if m:
            metrics["same_lane_msgs_s"] = float(m.group(2))
        m = re.search(r"(\d+)\s+maximum resident set size", line)
        if m:
            metrics["max_rss_bytes"] = float(m.group(1))
    for line in so.splitlines():
        m = re.search(r"same-lane:\s+\d+ round trips \(\d+ sends\) in ([0-9.]+)s = (\d+) msgs/s", line)
        if m:
            metrics["same_lane_msgs_s"] = float(m.group(2))
        if line.startswith("n="):
            metrics.update({k: float(v) for k, v in KV.findall(line)})
    rec = {"name": name, "argv": argv, "env": env_extra, "load1_before": load,
           "load_wait_s": waited, "flagged": flagged, "exit": code, "timed_out": to,
           "external_wall_ms": round(wall, 1), "metrics": metrics}
    print(json.dumps(rec), flush=True)
    with open(out / "trials.jsonl", "a") as f:
        f.write(json.dumps(rec) + "\n")
    return rec

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--base", required=True)
    ap.add_argument("--p2", required=True)
    ap.add_argument("--nodrain", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--reps", type=int, default=3)
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    out = Path(a.out)
    (out / "logs").mkdir(parents=True, exist_ok=True)
    arms = {"base": a.base, "p2": a.p2}
    meta = {"binaries": {k: {"path": v, "sha256": sha(v)} for k, v in
                         {"base": a.base, "p2": a.p2, "p2-nodrain": a.nodrain}.items()}}
    (out / "run.json").write_text(json.dumps(meta, indent=2))
    only = set(a.only.split(",")) if a.only else None
    def want(k): return only is None or k in only
    lanes11 = {"BENDER_LANES": "11"}
    # 1. wave / wave-fenced
    if want("wave"):
        for n in (100000, 500000, 1000000):
            for r in range(a.reps):
                order = ["base", "p2"] if r % 2 == 0 else ["p2", "base"]
                for arm in order:
                    run([arms[arm], "bench/cross-runtime/wave.ben", str(n)], lanes11, out,
                        f"wave-{n}-{arm}-r{r}")
                    run([arms[arm], "bench/cross-runtime/wave-fenced.ben", str(n)],
                        dict(lanes11, BENDER_SPAWN_BATCH="16"), out, f"fenced-{n}-{arm}-r{r}")
    # 2. same-lane ping-pong (lanes-comms) and 3. cross-lane hop
    if want("comms"):
        for r in range(a.reps):
            order = ["base", "p2"] if r % 2 == 0 else ["p2", "base"]
            for arm in order:
                run([arms[arm], "bench/lanes-comms.ben", "200000", "2000"], {}, out, f"comms-{arm}-r{r}")
                run([arms[arm], "bench/lanes-hop.ben", "100000"], {}, out, f"hop-{arm}-r{r}")
    # 4. 1M density, 4 lanes, clean exit, peak RSS
    if want("density"):
        for r in range(1):
            for arm in ["base", "p2"]:
                run([arms[arm], "test/lanes-1m-regression.ben"], {}, out, f"density-{arm}-r{r}",
                    time_l=True)
    # 5. rss-flat
    if want("rss"):
        for arm in ["base", "p2"]:
            for n in (100000, 200000, 400000):
                run([arms[arm], "bench/results/pid-review-gates/rss-flat.ben", str(n)], {}, out,
                    f"rss-{n}-{arm}", time_l=True)
    # 7. stall probe (1M, CC on), both arms
    if want("stall"):
        for arm in ["base", "p2"]:
            run([arms[arm], "bench/results/code-cache-e79472dd/attribution/stall/wave-stall-probe.ben",
                 "1000000", "20000"], lanes11, out, f"stall-{arm}")
    # 8. drain cost: 1M wave, P2 vs P2 without the spawn-loop poll_now drain
    if want("drain"):
        for r in range(a.reps):
            order = ["p2", "nodrain"] if r % 2 == 0 else ["nodrain", "p2"]
            for arm in order:
                b = a.p2 if arm == "p2" else a.nodrain
                run([b, "bench/cross-runtime/wave.ben", "1000000"], lanes11, out,
                    f"drain-1000000-{arm}-r{r}")

if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""P2 benchmark set: pre-P2 baseline 7a5a7f84 vs P2 at HEAD, plus P2 without
the producer's spawn-loop drain, plus the PGO profiler cost.

    python3 run.py --base tmp/p2-base/bender --p2 tmp/p2-head/bender \
        --nodrain tmp/p2-head-nodrain/bender --out bench/results/p2-<hash>

Method (as bench/results/pid-directory-7746a1fd/run.py):
- inherited BENDER_*/JANET_* cleared; BENDER_NO_PROFILE=1 except in the
  profiler arms; fresh process per trial; strictly sequential;
- arm order alternates per repetition;
- load1 gate before every trial: > 6 waits up to 5 min, then runs anyway and
  flags the trial; flagged trials are kept but excluded from medians;
- failures (non-zero exit, signal, timeout) are kept with their logs.
BENDER_LANES=11 for the wave runs; the others start their own lanes.
"""
import argparse, hashlib, json, os, re, subprocess, time
from pathlib import Path

KV = re.compile(r"([a-z_]+)=(-?[0-9.]+)")
HERE = Path(__file__).resolve().parent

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

def parse(so, se):
    m = {}
    for line in (se + "\n" + so).splitlines():
        r = re.search(r"(same-lane|cross-lane):\s+\d+ round trips \(\d+ sends\) in ([0-9.e-]+)s = (\d+) msgs/s", line)
        if r:
            m[r.group(1).replace("-", "_") + "_msgs_s"] = float(r.group(3))
            continue
        r = re.search(r"fan-out:.* in ([0-9.e-]+)s \((\d+) msgs/s", line)
        if r:
            m["fanout_msgs_s"] = float(r.group(2))
            continue
        r = re.search(r"(\d+)\s+maximum resident set size", line)
        if r:
            m["max_rss_bytes"] = float(r.group(1))
            continue
        r = re.search(r"(\d+)\s+peak memory footprint", line)
        if r:
            m["peak_footprint_bytes"] = float(r.group(1))
            continue
        r = re.search(r"([0-9.]+) real", line)
        if r and "user" in line:
            m["time_real_s"] = float(r.group(1))
            continue
        if line.startswith("phase "):
            tag = line.split()[1]
            m.update({f"{tag}.{k}": float(v) for k, v in KV.findall(line)})
            continue
        if line.startswith("probe "):
            tag = line.split()[1]
            m.update({f"probe.{tag}.{k}": float(v) for k, v in KV.findall(line)})
            continue
        if (line.startswith("procs=") or line.startswith("hop ") or line.startswith("summary ")
                or line.startswith("n=") or "total_ms=" in line):
            m.update({k: float(v) for k, v in KV.findall(line)})
    return m

def run(argv, env_extra, out, name, timeout=1200, time_l=False, profile=False):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    if not profile:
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
    rec = {"name": name, "argv": argv, "env": env_extra, "profile": profile,
           "load1_before": load, "load_wait_s": waited, "flagged": flagged,
           "exit": code, "timed_out": to, "external_wall_ms": round(wall, 1),
           "metrics": parse(so, se)}
    print(json.dumps({k: rec[k] for k in ("name", "exit", "load1_before", "flagged", "external_wall_ms")}),
          flush=True)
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
    meta_path = out / "run.json"
    meta = json.loads(meta_path.read_text()) if meta_path.exists() else {}
    meta.setdefault("runs", []).append({
        "started": time.strftime("%Y-%m-%dT%H:%M:%S%z"), "only": a.only, "reps": a.reps,
        "binaries": {k: {"path": v, "sha256": sha(v)} for k, v in
                     {"base": a.base, "p2": a.p2, "p2-nodrain": a.nodrain}.items()}})
    meta_path.write_text(json.dumps(meta, indent=2))
    only = set(a.only.split(",")) if a.only else None
    def want(k): return only is None or k in only
    def orders(r, x, y): return [x, y] if r % 2 == 0 else [y, x]
    lanes11 = {"BENDER_LANES": "11"}
    probe = str(HERE / "wave-phase-probe.ben")
    # 1. wave, and wave-fenced without and with BENDER_SPAWN_BATCH=16
    if want("wave"):
        for n in (100000, 500000, 1000000):
            for r in range(a.reps):
                for arm in orders(r, "base", "p2"):
                    run([arms[arm], "bench/cross-runtime/wave.ben", str(n)], lanes11, out,
                        f"wave-{n}-{arm}-r{r}")
                    run([arms[arm], "bench/cross-runtime/wave-fenced.ben", str(n)], lanes11, out,
                        f"fenced-{n}-{arm}-r{r}")
                    run([arms[arm], "bench/cross-runtime/wave-fenced.ben", str(n)],
                        dict(lanes11, BENDER_SPAWN_BATCH="16"), out, f"fenced16-{n}-{arm}-r{r}",
                        timeout=300)
    # 2. same-lane ping-pong (lanes-comms) and 3. the hop benchmark
    if want("comms"):
        for r in range(a.reps):
            for arm in orders(r, "base", "p2"):
                run([arms[arm], "bench/lanes-comms.ben", "200000", "2000"], {}, out, f"comms-{arm}-r{r}")
                run([arms[arm], "bench/lanes-hop.ben", "100000"], {}, out, f"hop-{arm}-r{r}")
    # 4. 1M density, 4 lanes, clean exit, peak RSS
    if want("density"):
        for r in range(a.reps):
            for arm in orders(r, "base", "p2"):
                run([arms[arm], "test/lanes-1m-regression.ben"], {}, out, f"density-{arm}-r{r}",
                    time_l=True)
    # 5. rss-flat
    if want("rss"):
        for n in (100000, 200000, 400000):
            for arm in ["base", "p2"]:
                run([arms[arm], "bench/results/pid-review-gates/rss-flat.ben", str(n)], {}, out,
                    f"rss-{n}-{arm}", time_l=True)
    # 6. stall probe (1M) and the wave-phase probe (1M, plain and drained)
    if want("stall"):
        for r in range(2):
            for arm in orders(r, "base", "p2"):
                run([arms[arm], "bench/results/code-cache-e79472dd/attribution/stall/wave-stall-probe.ben",
                     "1000000", "100000"], lanes11, out, f"stall-{arm}-r{r}")
                for mode in ("plain", "drained"):
                    run([arms[arm], probe, "1000000", mode], lanes11, out, f"phase-{mode}-{arm}-r{r}")
    # 7. drain cost: 1M wave, P2 vs P2 without the spawn-loop poll_now drain
    if want("drain"):
        for r in range(a.reps):
            for arm in orders(r, "p2", "nodrain"):
                b = a.p2 if arm == "p2" else a.nodrain
                run([b, "bench/cross-runtime/wave.ben", "1000000"], lanes11, out,
                    f"drain-1000000-{arm}-r{r}")
    # 8. PGO type profiler cost at HEAD: on (default) vs BENDER_NO_PROFILE=1
    if want("profile"):
        for r in range(a.reps):
            for prof in ([True, False] if r % 2 == 0 else [False, True]):
                tag = "on" if prof else "off"
                run([a.p2, "bench/lanes-comms.ben", "20000", "200"], {}, out,
                    f"prof-comms-{tag}-r{r}", profile=prof, timeout=1800)
                run([a.p2, "bench/cross-runtime/wave.ben", "100000"], lanes11, out,
                    f"prof-wave-100000-{tag}-r{r}", profile=prof, timeout=1800)

if __name__ == "__main__":
    main()

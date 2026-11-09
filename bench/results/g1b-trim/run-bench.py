#!/usr/bin/env python3
"""G1b bench: master vs this branch, both with BENDER_GC_ARENA=1, paired and
alternating, each trial a fresh process, load-gated (waits up to 300 s for a
1-minute load average below 6; the trial is flagged noisy otherwise).

Usage: run-bench.py OUTDIR MASTER_BIN [--quick] [--only wave density churn peak]
Cases:
  wave     bench/cross-runtime/wave.ben 1000000, BENDER_LANES=0 (7 pairs)
  density  bench/results/g1a-arena/density.ben 100000 / 300000 (3 pairs)
  churn    bench/results/g1b-trim/rss-after-churn.ben 100K/200K/400K (3 pairs)
  peak     the suite-gc-arena-rss child: resident after a 256 MiB peak (3 pairs)
"""
import argparse, json, os, re, statistics, subprocess, time
from pathlib import Path

ap = argparse.ArgumentParser()
ap.add_argument("out", type=Path)
ap.add_argument("master", type=Path)
ap.add_argument("--quick", action="store_true")
ap.add_argument("--only", nargs="*")
args = ap.parse_args()
root = Path(__file__).resolve().parents[3]
os.chdir(root)
args.out.mkdir(parents=True, exist_ok=False)
BIN = {"master": args.master.resolve(), "g1b": (root / "build/bender").resolve()}
journal = open(args.out / "trials.jsonl", "w")
want = set(args.only) if args.only else {"wave", "density", "churn", "peak"}

child = args.out / "rss-after-peak.ben"
src = (root / "test/suite-gc-arena-rss.ben").read_text()
child.write_text(src.split("(def child-code ``\n", 1)[1].split("\n``)", 1)[0] + "\n")

def load_gate():
    waited = 0
    l1 = os.getloadavg()[0]
    while l1 > 6 and waited < 300:
        time.sleep(10); waited += 10
        l1 = os.getloadavg()[0]
    return l1, waited, l1 > 6

def run(label, arm, argv, env_extra, parse):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER", "JANET"))}
    env.update({"BENDER_NO_PROFILE": "1", "BENDER_GC_ARENA": "1"}, **env_extra)
    l1, waited, noisy = load_gate()
    t0 = time.monotonic()
    p = subprocess.run(["/usr/bin/time", "-l", str(BIN[arm])] + argv, env=env,
                       capture_output=True, text=True, timeout=900)
    rec = dict(label=label, arm=arm, argv=argv, exit=p.returncode, load1=l1,
               waited_s=waited, noisy=noisy, wall_s=time.monotonic() - t0)
    try:
        rec.update(parse(p.stdout, p.stderr))
    except Exception as e:
        rec.update(parse_error=repr(e), stdout_tail=p.stdout[-300:], stderr_tail=p.stderr[-300:])
    m = re.search(r"(\d+)\s+maximum resident set size", p.stderr)
    if m: rec["peak_rss"] = int(m.group(1))
    journal.write(json.dumps(rec) + "\n"); journal.flush()
    print(label, arm, {k: rec.get(k) for k in ("exit", "value", "load1", "noisy")}, flush=True)

def pairs(label, n, argv, env_extra, parse):
    for i in range(n):
        for arm in (("master", "g1b") if i % 2 == 0 else ("g1b", "master")):
            run(label, arm, argv, env_extra, parse)

def p_wave(out, err):
    m = re.search(r"result=(\d+) spawn_ms=(\d+) wave_ms=(\d+) total_ms=(\d+)", err)
    return dict(value=float(m.group(4)), spawn_ms=int(m.group(2)), wave_ms=int(m.group(3)))

def p_density(out, err):
    m = re.search(r"resident_before=(\d+) resident_after=(\d+)", out)
    return dict(value=float(m.group(2)), resident_before=int(m.group(1)))

def p_churn(out, err):
    m = re.search(r"base_mib=([\d.]+) peak_mib=([\d.]+) after_mib=([\d.]+) after_over_base=([\d.]+)", out)
    return dict(value=float(m.group(4)), base_mib=float(m.group(1)),
                peak_mib=float(m.group(2)), after_mib=float(m.group(3)))

def p_peak(out, err):
    r = {k: float(v) for k, v in re.findall(r":([a-z0-9-]+) (\d+(?:\.\d+)?)", out)}
    return dict(value=r["res"] / r["peak-res"], res_mib=r["res"] / 2**20,
                peak_res_mib=r["peak-res"] / 2**20, trimmed_mib=r["trimmed"] / 2**20,
                hw_mib=r["peak-hw"] / 2**20, hw2_mib=r["hw2"] / 2**20)

reps = 3 if args.quick else 7
if "wave" in want:
    pairs("wave1M-lanes0", reps, ["bench/cross-runtime/wave.ben", "1000000"],
          {"BENDER_LANES": "0"}, p_wave)
if "density" in want:
    for n in (100000, 300000):
        pairs(f"density{n}", 3, ["bench/results/g1a-arena/density.ben", str(n)],
              {"BENDER_LANES": "0"}, p_density)
if "churn" in want:
    for n in (100000, 200000, 400000):
        pairs(f"churn{n}", 3, ["bench/results/g1b-trim/rss-after-churn.ben", str(n)], {}, p_churn)
if "peak" in want:
    pairs("peak256M", 3, [str(child)], {}, p_peak)
journal.close()

recs = [json.loads(l) for l in open(args.out / "trials.jsonl")]
lines = ["| case | master | g1b | g1b/master | noisy | extra (g1b median) |", "|---|---|---|---|---|---|"]
for label in dict.fromkeys(r["label"] for r in recs):
    med = {}
    for arm in ("master", "g1b"):
        vs = [r["value"] for r in recs if r["label"] == label and r["arm"] == arm and "value" in r]
        med[arm] = statistics.median(vs) if vs else float("nan")
    noisy = sum(1 for r in recs if r["label"] == label and r["noisy"])
    keys = [k for k in ("base_mib", "peak_mib", "after_mib", "res_mib", "peak_res_mib",
                        "trimmed_mib", "hw_mib", "hw2_mib", "peak_rss") if any(k in r for r in recs if r["label"] == label)]
    extra = " ".join(f"{k}={statistics.median([r[k] for r in recs if r['label'] == label and r['arm'] == 'g1b' and k in r]):.1f}"
                     for k in keys if any(k in r for r in recs if r["label"] == label and r["arm"] == "g1b"))
    lines.append(f"| {label} | {med['master']:.3f} | {med['g1b']:.3f} | "
                 f"{med['g1b'] / med['master']:.3f} | {noisy} | {extra} |")
(args.out / "summary.md").write_text("\n".join(lines) + "\n")
print("\n".join(lines))

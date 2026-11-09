#!/usr/bin/env python3
"""G1a go/no-go gate (docs/internals/g1-arena-implementation-plan.md §2.5).

Run from the repository root after `make`:
    python3 bench/results/g1a-arena/run-gate.py OUTDIR [--ttfx DIR] [--quick]

Every case runs in fresh child processes, the SAME binary with
BENDER_GC_ARENA=0 (off) and =1 (on), interleaved per pair with the order
alternating. Before each trial load1 is read; above 6 the runner waits (up to
5 min) and flags the sample `noisy` if it is still high. Noisy samples are
kept in trials.jsonl and excluded from medians. Writes OUTDIR/trials.jsonl and
OUTDIR/summary.md.
"""
import argparse, json, os, re, statistics, subprocess, sys, time
from pathlib import Path

ap = argparse.ArgumentParser()
ap.add_argument("out", type=Path)
ap.add_argument("--ttfx", default=str(Path("..").resolve() / "ML/ttfx/janet-port"))
ap.add_argument("--quick", action="store_true", help="fewer pairs, for a smoke run")
ap.add_argument("--only", nargs="*", help="L B M S wave ttfx density")
args = ap.parse_args()
args.out.mkdir(parents=True, exist_ok=True)
journal = (args.out / "trials.jsonl").open("a")
ROOT = Path.cwd()
BIN = ROOT / "build/bender"
BENCH = ROOT / "build/bench-gc-page-for"

def build_bench():
    cmd = ["cc", "-O2", "-Isrc/include", "-Isrc/conf", "-Isrc/core",
           "test/c/bench-gc-page-for.c", "build/libbender.a", "-lm", "-lpthread", "-ldl",
           "-o", str(BENCH)]
    subprocess.run(cmd, check=True)

def base_env():
    env = {k: v for k, v in os.environ.items()
           if not (k.startswith("BENDER") or k.startswith("JANET"))}
    env["BENDER_NO_PROFILE"] = "1"
    return env

def load_gate():
    waited = 0
    l1 = os.getloadavg()[0]
    while l1 > 6 and waited < 300:
        time.sleep(10); waited += 10
        l1 = os.getloadavg()[0]
    return l1, waited, l1 > 6

def run(label, arm, argv, env_extra, parse, stdin=None, cwd=None, timed=False):
    env = base_env(); env.update(env_extra)
    env["BENDER_GC_ARENA"] = "0" if arm == "off" else "1"
    l1, waited, noisy = load_gate()
    full = (["/usr/bin/time", "-l"] + argv) if timed else argv
    t0 = time.monotonic()
    p = subprocess.run(full, env=env, cwd=cwd, input=stdin, capture_output=True, text=True, timeout=900)
    wall = time.monotonic() - t0
    rec = dict(label=label, arm=arm, argv=argv, exit=p.returncode, load1=l1,
               waited_s=waited, noisy=noisy, wall_s=wall)
    try:
        rec.update(parse(p.stdout, p.stderr))
    except Exception as e:  # keep the failure in the data
        rec["parse_error"] = repr(e)
        rec["stdout_tail"] = p.stdout[-400:]; rec["stderr_tail"] = p.stderr[-400:]
    if timed:
        m = re.search(r"(\d+)\s+maximum resident set size", p.stderr)
        if m: rec["peak_rss"] = int(m.group(1))
    journal.write(json.dumps(rec) + "\n"); journal.flush()
    print(label, arm, {k: rec.get(k) for k in ("exit", "value", "load1", "noisy")}, flush=True)
    return rec

def pairs(label, n, argv, env_extra, parse, **kw):
    for i in range(n):
        order = ("off", "on") if i % 2 == 0 else ("on", "off")
        for arm in order:
            run(label, arm, argv, env_extra, parse, **kw)

def p_bench(out, err):
    m = re.search(r"ns_per_op=([\d.]+).*arena=(\d)", out)
    return dict(value=float(m.group(1)), arena=int(m.group(2)))

def p_s(out, err):
    return dict(value=float(re.search(r"ns_per_store=([\d.]+)", out).group(1)))

def p_wave(out, err):
    m = re.search(r"result=(\d+) spawn_ms=(\d+) wave_ms=(\d+) total_ms=(\d+)", err)
    return dict(value=float(m.group(4)), spawn_ms=int(m.group(2)), wave_ms=int(m.group(3)),
                result=int(m.group(1)))

def p_ttfx(out, err):
    return dict(value=float(re.search(r"fps=([\d.]+)", err).group(1)))

def p_density(out, err):
    m = re.search(r"resident_before=(\d+) resident_after=(\d+)", out)
    return dict(value=float(m.group(2)), resident_before=int(m.group(1)))

want = set(args.only) if args.only else {"L", "B", "M", "S", "wave", "ttfx", "density"}
N = 3 if args.quick else 9
if want & {"L", "B", "M"}:
    build_bench()
if "L" in want:
    for pages in (1024, 16384, 131072, 524288):
        pairs(f"L{pages}", N, [str(BENCH), "L", str(pages)], {}, p_bench)
if "B" in want:
    for pages in (1024, 16384, 131072):
        pairs(f"B{pages}", N, [str(BENCH), "B", str(pages)], {}, p_bench)
if "M" in want:
    pairs("M1000000", N, [str(BENCH), "M", "1000000"], {}, p_bench)
if "S" in want:
    pairs("S", N, [str(BIN), "bench/gc-barrier.ben", "10000000"], {}, p_s)
if "wave" in want:
    pairs("wave1M-lanes0", 3 if args.quick else 7,
          [str(BIN), "bench/cross-runtime/wave.ben", "1000000"], {"BENDER_LANES": "0"},
          p_wave, timed=True)
if "ttfx" in want:
    text = "".join("The quick brown fox jumps over the lazy dog, again and again and again ok\n"
                   for _ in range(22))
    pairs("ttfx-decrypt", 3 if args.quick else 5,
          [str(BIN), "bin/ttfx-cli.ben", "--seed", "42", "--bench", "decrypt"], {},
          p_ttfx, stdin=text, cwd=args.ttfx)
if "density" in want:
    for n in (100000, 300000):
        pairs(f"density{n}", 3, [str(BIN), "bench/results/g1a-arena/density.ben", str(n)],
              {"BENDER_LANES": "0"}, p_density, timed=True)
journal.close()

# ---- summary ------------------------------------------------------------
recs = [json.loads(l) for l in (args.out / "trials.jsonl").open()]
def med(label, arm, key="value"):
    xs = [r[key] for r in recs if r["label"] == label and r["arm"] == arm
          and r.get("exit") == 0 and not r.get("noisy") and key in r]
    return (statistics.median(xs), min(xs), max(xs), len(xs)) if xs else None
lines = ["| case | off median (min-max, n) | on median (min-max, n) | on/off | load1 range |",
         "|---|---|---|---:|---|"]
labels = []
for r in recs:
    if r["label"] not in labels: labels.append(r["label"])
for lab in labels:
    key = "value"
    off, on = med(lab, "off", key), med(lab, "on", key)
    loads = [r["load1"] for r in recs if r["label"] == lab]
    if off and on:
        ratio = on[0] / off[0] if off[0] else float("nan")
        lines.append(f"| {lab} | {off[0]:.3f} ({off[1]:.3f}-{off[2]:.3f}, {off[3]}) | "
                     f"{on[0]:.3f} ({on[1]:.3f}-{on[2]:.3f}, {on[3]}) | {ratio:.3f} | "
                     f"{min(loads):.1f}-{max(loads):.1f} |")
d = {}
for n in (100000, 300000):
    for arm in ("off", "on"):
        m = med(f"density{n}", arm, "value")
        if m: d[(n, arm)] = m[0]
if all((n, a) in d for n in (100000, 300000) for a in ("off", "on")):
    for arm in ("off", "on"):
        lines.append(f"| density marginal B/proc ({arm}) | | | "
                     f"{(d[(300000, arm)] - d[(100000, arm)]) / 200000:.0f} | |")
(args.out / "summary.md").write_text("\n".join(lines) + "\n")
print("\n".join(lines))

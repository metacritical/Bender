#!/usr/bin/env python3
"""AI-authored driver for the records micro benchmarks (bench/micro/records).

  python3 bench/micro/records/run.py BENDER OUTDIR [--runs 5] [--no-native]

Runs tree.ben (record / array / table) and vec3.ben (record / table / array)
in the interpreter and as `--aot --native` images built by BENDER, RUNS times
each, and prints wall-clock min and median (ms) and peak RSS (MiB, max over
runs, from wait4's per-child rusage). Output of every run must match the
first run's. A Markdown table goes to stdout and OUTDIR/results.md.
"""
import argparse
import os
import statistics
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
CASES = [("tree", ["record", "array", "table"]), ("vec3", ["record", "table", "array"])]


def run_once(argv):
    t0 = time.perf_counter()
    p = subprocess.Popen(argv, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    out = p.stdout.read()
    _, status, ru = os.wait4(p.pid, 0)
    dt = (time.perf_counter() - t0) * 1000.0
    p.returncode = os.waitstatus_to_exitcode(status)
    if p.returncode != 0:
        sys.exit("failed (%d): %s\n%s" % (p.returncode, " ".join(argv), out.decode(errors="replace")))
    rss = ru.ru_maxrss / (1024.0 * 1024.0) if sys.platform == "darwin" else ru.ru_maxrss / 1024.0
    return dt, rss, out


def measure(argv, runs):
    times, rss, first = [], 0.0, None
    for _ in range(runs):
        dt, r, out = run_once(argv)
        if first is None:
            first = out
        elif out != first:
            sys.exit("output changed between runs: %s" % " ".join(argv))
        times.append(dt)
        rss = max(rss, r)
    return min(times), statistics.median(times), rss, first.decode().strip()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("bender")
    ap.add_argument("outdir")
    ap.add_argument("--runs", type=int, default=5)
    ap.add_argument("--no-native", action="store_true")
    a = ap.parse_args()
    bender = os.path.abspath(a.bender)
    os.makedirs(a.outdir, exist_ok=True)
    rows = []
    for name, modes in CASES:
        src = os.path.join(HERE, name + ".ben")
        image = None
        if not a.no_native:
            image = os.path.join(os.path.abspath(a.outdir), name + "-native")
            subprocess.run([bender, "--aot", src, "--native", "--no-auto-pgo", "-o", image],
                           check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for mode in modes:
            r = measure([bender, src, mode], a.runs)
            rows.append((name, mode, "interp") + r)
            if image:
                rows.append((name, mode, "native") + measure([image, mode], a.runs))
    lines = ["| bench | variant | tier | min ms | median ms | peak RSS MiB | output |",
             "|---|---|---|---:|---:|---:|---|"]
    for name, mode, tier, mn, md, rss, out in rows:
        lines.append("| %s | %s | %s | %.1f | %.1f | %.1f | %s |" % (name, mode, tier, mn, md, rss, out))
    text = "\n".join(lines) + "\n"
    sys.stdout.write(text)
    with open(os.path.join(a.outdir, "results.md"), "w") as f:
        f.write(text)


if __name__ == "__main__":
    main()

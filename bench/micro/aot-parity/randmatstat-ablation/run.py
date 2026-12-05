"""AI-authored phase screen for unchanged randmatstat(t=1000).

Splits the vendored definitions at the BLAS section, appends a driver that
times one iteration body and sub-bodies in the same function shape, and
checks that the parts reconcile with the whole. It calls the vendored
fill/gram/matmul/trace code unchanged, enabling one phase at a time in the
isolated arms.
"""
import argparse
import hashlib
import json
import os
import platform
from pathlib import Path
import re
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
PERF = ROOT / "bench/micro/upstream/bender/perf.ben"

DRIVER = r'''
(def rng (math/rng 1776))
(def st (randn-state))
(defn ns [f] (def t (os/clock :monotonic)) (f) (* 1e9 (- (os/clock :monotonic) t)))
(defn fills [rng st]
  [(fill-randn! (array/new-filled 25 0.0) rng st)
   (fill-randn! (array/new-filled 25 0.0) rng st)
   (fill-randn! (array/new-filled 25 0.0) rng st)
   (fill-randn! (array/new-filled 25 0.0) rng st)])
(defn pq [abcd]
  (def P (array/new-filled 100 0.0))
  (def Q (array/new-filled 100 0.0))
  (def [a b c d] abcd)
  (for i 0 5
    (for j 0 5
      (def x (a (+ (* i 5) j)))
      (put P (+ (* i 20) j) x)
      (put P (+ (* i 20) (+ j 5)) (b (+ (* i 5) j)))
      (put P (+ (* i 20) (+ j 10)) (c (+ (* i 5) j)))
      (put P (+ (* i 20) (+ j 15)) (d (+ (* i 5) j)))
      (put Q (+ (* i 10) j) x)
      (put Q (+ (* i 10) (+ j 5)) (b (+ (* i 5) j)))
      (put Q (+ (* (+ i 5) 10) j) (c (+ (* i 5) j)))
      (put Q (+ (* (+ i 5) 10) (+ j 5)) (d (+ (* i 5) j)))))
  [P Q])
(def setup (pq (fills rng st)))
(def P0 (setup 0)) (def Q0 (setup 1))
(def G0 (gram! (array/new-filled 400 0.0) P0 5 20))
(def H0 (gram! (array/new-filled 100 0.0) Q0 10 10))
# Same body shape as one randmatstat iteration, with optional steps omitted.
(defn iter [rng st do-fill do-gram do-trace]
  (var P P0) (var Q Q0)
  (when do-fill
    (def s (pq (fills rng st)))
    (set P (s 0)) (set Q (s 1)))
  (var g G0) (var h H0)
  (when do-gram
    (set g (gram! (array/new-filled 400 0.0) P 5 20))
    (set h (gram! (array/new-filled 100 0.0) Q 10 10)))
  (if do-trace (+ (trace4 g 20) (trace4 h 10)) (+ (g 0) (h 0))))
(defn run [f] (var s 0) (for i 0 20 (f)) (for i 0 100 (+= s (ns f))) (/ s 100))
(def arms
  [["whole" (fn [] (randmatstat 1000))]
   ["iteration" (fn [] (iter rng st true true true))]
   ["fills_pq" (fn [] (iter rng st true false false))]
   ["gram" (fn [] (iter rng st false true false))]
   ["matmul_trace" (fn [] (iter rng st false false true))]
   ["fill_only" (fn [] (fills rng st))]
   ["pq_only" (fn [] (pq (fills rng st)))]
   ["gram20" (fn [] (gram! (array/new-filled 400 0.0) P0 5 20))]
   ["gram10" (fn [] (gram! (array/new-filled 100 0.0) Q0 10 10))]
   ["t4_20" (fn [] (trace4 G0 20))]
   ["t4_10" (fn [] (trace4 H0 10))]])
(each [name f] arms
  (print (string/format "{\"arm\":\"%s\",\"ns\":%0.1f}" name (run f))))
(print (string/format "{\"arm\":\"check\",\"value\":%0.17g}" (randmatstat 10)))
'''


def run(out: Path, affine: bool):
    out.mkdir(parents=True, exist_ok=False)
    src = PERF.read_text()
    cut = src.index("# --------------------------------------------------- matrix multiply BLAS --")
    source = out / "app.ben"
    source.write_text(src[:cut] + DRIVER)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "SCAN_", "CLIP_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_NATIVE_EXECUTORS="1", BENDER_JIT="off",
               BENDER_NATIVE_ARRAY_AFFINE="1" if affine else "0",
               BENDER_SCHED_RUNNEXT="0", BENDER_TIMESLICE="1", LC_ALL="C", TZ="UTC")
    binary = out / "probe"
    subprocess.run([ROOT / "build/bender", "--aot", source, "--native", "--no-auto-pgo",
                    "-o", binary], cwd=ROOT, env=env, check=True, capture_output=True)
    text = subprocess.run([binary], cwd=ROOT, env=env, check=True,
                          capture_output=True, text=True).stdout
    rows = [json.loads(line) for line in text.splitlines() if line.startswith("{")]
    by = {r["arm"]: r["ns"] for r in rows if r["arm"] != "check"}
    check = next(r["value"] for r in rows if r["arm"] == "check")
    iter_ns = by["iteration"]
    parts = {k: by[k] for k in ("fills_pq", "gram", "matmul_trace")}
    total = sum(parts.values())
    assert abs(total - iter_ns) / iter_ns < 0.20, (total, iter_ns)
    assert abs(by["whole"] / 1000 - iter_ns) / iter_ns < 0.25, (by["whole"], iter_ns)
    receipt = {
        "authorship": "AI-authored phase screen for unchanged randmatstat",
        "perf_sha256": hashlib.sha256(PERF.read_bytes()).hexdigest(),
        "machine": platform.machine(), "platform": platform.platform(),
        "flags": {k: env[k] for k in ("BENDER_NATIVE_EXECUTORS", "BENDER_JIT", "BENDER_NATIVE_ARRAY_AFFINE")},
        "ns_per_iteration": iter_ns,
        "whole_randmatstat_1000_ns": by["whole"],
        "arms_ns": by, "check": check,
        "share": {k: v / iter_ns for k, v in parts.items()},
    }
    (out / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(json.dumps({"share": receipt["share"], "ns": parts, "iter_ns": iter_ns}, indent=2))


if __name__ == "__main__":
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        sys.exit("randmatstat ablation requires arm64 macOS")
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("output", type=Path)
    p.add_argument("--affine", action="store_true", help="measure with the affine array strip enabled")
    args = p.parse_args()
    run(args.output.resolve(), args.affine)

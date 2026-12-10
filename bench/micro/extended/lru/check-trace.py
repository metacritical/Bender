#!/usr/bin/env python3
"""AI-authored adversarial LRU regression against an independent ordered map."""
from collections import OrderedDict, Counter
from pathlib import Path
import random
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from qualification_runtime import build_image, check_output, regression_cli, run
from lru_variants import live_count_variant, reuse_node_variant, reuse_node_with_writes_variant, stable_length_variant

CAPACITIES = (1, 2, 3, 7, 16, 31)
DRIVER = r'''
# AI-authored trace driver; assert link and live-map invariants on every step.
(defn trace-state [cache]
  (def m (cache :map))
  (var node (cache :head))
  (var prev nil)
  (var ct 0)
  (def vals @[])
  (while node
    (assert (< ct (cache :size)))
    (assert (= 4 (length node)))
    (assert (= prev (node 2)))
    (assert (= node (get m (node 0))))
    (array/push vals (string (node 0) ":" (node 1)))
    (set prev node)
    (set node (node 3))
    (++ ct))
  (assert (= (cache :tail) prev))
  (assert (= ct (length m)))
  (assert (= expect-len (has-key? cache :len)))
  (when expect-len (assert (= ct (cache :len))))
  (string/join vals ","))

(def cache (make-lru (scan-number (string/trim (file/read stdin :line)))))
(var line (file/read stdin :line))
(while line
  (def tokens (string/split " " (string/trim line)))
  (def op (tokens 0))
  (def key (scan-number (tokens 1)))
  (var output "-")
  (case op
    "P" (lru-put cache key (scan-number (tokens 2)))
    "G" (let [hit (lru-get cache key)]
          (when (not (nil? hit)) (set output (string hit))))
    (error "unknown LRU trace opcode"))
  (print (string output "|" (trace-state cache)))
  (set line (file/read stdin :line)))
(os/exit 0)
'''


def trace(cap):
    # Directed cold, singleton, tail, refresh, and overwrite controls before churn.
    xs = [('G', 0), ('P', 0, 0), ('G', 0), ('P', 0, -1), ('P', 1, 0), ('G', 0),
          ('P', 0, 45), ('P', 2, 22), ('G', 1), ('G', 2), ('P', 3, -22), ('G', 0),
          ('P', 1, 0), ('G', 1)]
    xs += [('P', n, n*3) for n in range(100, 100 + cap)]
    xs += [('G', 100 + cap - 1), ('G', 100 + cap//2), ('G', 100),
           ('P', 100 + cap - 1, 0), ('P', 101 + cap, 17), ('G', 101), ('G', 100)]
    for j in range(40):
        xs += [('P', -1, 0 if j % 2 else -j), ('G', -1), ('G', 99)]
    for j in range(257):
        xs += [('P', 1000 + j, j - 128), ('G', 1000 + j), ('G', 1000 + j - cap)]
    rng = random.Random(120 + cap)
    for j in range(1200):
        k = rng.randrange(-3, cap*2 + 3)
        xs.append(('P', k, rng.randrange(-99, 100)) if j % 4 else ('G', k))
    xs += [('G', k) for k in range(-3, cap*2 + 3)]
    return xs


def oracle(cap, ops):
    state = OrderedDict()
    lines = []
    counts = Counter()
    for op, key, *args in ops:
        hit = key in state
        counts[(op, hit)] += 1
        ret = "-"
        if op == "P":
            if not hit and len(state) == cap:
                state.popitem(last=False)
                counts['evicted'] += 1
            state[key] = args[0]
        elif hit:
            ret = str(state[key])
        if key in state:
            state.move_to_end(key)
        snapshot = ",".join(f"{k}:{v}" for k, v in state.items())
        lines.append(f"{ret}|{snapshot}\n")
    if (not all(counts[(op, h)] for op in ("P", "G") for h in (True, False))
            or counts['evicted'] <= 100 or len(state) != cap):
        raise ValueError(f"capacity {cap}: adversarial trace lost coverage")
    return "".join(lines).encode("ascii"), counts['evicted']


def check(bender, native, work, env):
    stock = (HERE / "bender/lru.ben").read_text(encoding="utf-8")
    marker = "(defn main [&]"
    if stock.count(marker) != 1:
        raise ValueError("LRU benchmark driver anchor changed")
    core = stock.split(marker, 1)[0]
    cases = []
    for cap in CAPACITIES:
        ops = trace(cap)
        encoded = str(cap) + "\n" + "".join(" ".join(map(str, op)) + "\n" for op in ops)
        expected, evictions = oracle(cap, ops)
        cases.append((cap, encoded.encode("ascii"), expected, len(ops), evictions))
    variants = (("stock", core, "true"), ("live-count", live_count_variant(core), "false"),
                ("stable-length", stable_length_variant(core), "true"),
                ("reuse-with-writes", reuse_node_with_writes_variant(core), "true"),
                ("reuse-nodes", reuse_node_variant(core), "true"))
    for name, body, expected_length in variants:
        src = work / (name + ".ben")
        app = src.with_suffix(".img")
        src.write_text(body + f"\n(def expect-len {expected_length})\n" + DRIVER,
                       encoding="utf-8")
        build_image(bender, src, app, work, env, native)
        child = env if name in ('stock','live-count') else {**env,'BENDER_HEAP_VERIFY':'1','BENDER_GC_VERIFY':'1'}
        for cap, data, expected, _, _ in cases:
            for mode, argv in (("VM", [bender, "--no-jit", src]), ("AOT", [app])):
                result = run(argv, work, child, input_bytes=data)
                check_output(result, expected, f"LRU {name} {mode} cap={cap}")
    states = 2 * len(variants) * sum(row[3] for row in cases)
    evictions = sum(row[4] for row in cases)
    print(f"LRU ({'native' if native else 'plain'} AOT): {states} exact states, {evictions} logical evictions")


if __name__ == "__main__":
    raise SystemExit(regression_cli(__doc__, check))

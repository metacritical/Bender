#!/usr/bin/env python3
"""AI-authored single-step nbody alias and optional generated route regression."""
import math
import os
from pathlib import Path
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "micro/extended"))
from qualification_runtime import build_image, regression_cli, replace_once, run

DRIVER = r'''
# AI-authored single-step ordinary-array alias diagnostic.
(var line (file/read stdin :line))
(var ordinal 0)
(while line
  (def ids (map scan-number (string/split " " (string/trim line))))
  (assert (= 7 (length ids)))
  (def store @[])
  (for k 0 7
    (def vec @[])
    (for i 0 5 (array/push vec (+ 0.125 (* 0.5 k) (* i (+ 1 k)))))
    (array/push store vec))
  (def args (map |(store $) ids))
  (advance 0.01 (args 0) (args 1) (args 2) (args 3) (args 4) (args 5) (args 6))
  (print "case " ordinal)
  (each v store
    (each x v (print (string/format "%a" x))))
  (++ ordinal)
  (set line (file/read stdin :line)))
(os/exit 0)
'''


def partitions(prefix=(0,)):
    if len(prefix) == 7:
        yield prefix
    else:
        for n in range(max(prefix) + 2):
            yield from partitions((*prefix, n))


def reuse_variant(body):
    # Within each group, stores write the opposite index to the cached load.
    for src, target in (("j", "i"), ("i", "j")):
        load = f"(ms {src})"
        if body.count(load) != 3:
            raise ValueError(f"advance source changed: expected three uses of {load}")
        body = body.replace(load, f"mass-{src}")
        first = f"\n      (put vxs {target} "
        body = replace_once(body, first, f"\n      (def mass-{src} {load})" + first)
    return body


def bits(values):
    return b"".join(struct.pack(">d", v) for v in values)


def reference(ids):
    bank = [[0.125 + 0.5*k + i*(1+k) for i in range(5)] for k in range(7)]
    pos = [bank[x] for x in ids[:3]]
    vel = [bank[x] for x in ids[3:6]]
    ms = bank[ids[6]]
    dt = 0.01
    for i in range(5):
        for j in range(i+1, 5):
            d = [x[i] - x[j] for x in pos]
            ds = (d[0]*d[0] + d[1]*d[1]) + d[2]*d[2]
            mag = dt / (ds * math.sqrt(ds))
            for x, v in zip(d, vel):
                v[i] -= (x * ms[j]) * mag
            for x, v in zip(d, vel):
                v[j] += (x * ms[i]) * mag
    for i in range(5):
        for x, v in zip(pos, vel):
            x[i] += dt*v[i]
    state = [v for x in bank for v in x]
    if not all(map(math.isfinite, state)):
        raise ValueError(f"nonfinite reference: {ids}")
    return bits(state)


def verify(result, cases, expected, label):
    if result.returncode:
        raise ValueError(f"{label}: exit {result.returncode}: {result.stderr[-600:]!r}")
    rows = result.stdout.decode().splitlines()
    if len(rows) != len(cases)*36:
        raise ValueError(f"{label}: incomplete state output")
    for i, ids in enumerate(cases):
        header = 36*i
        if rows[header] != f"case {i}" or bits(map(float.fromhex, rows[header+1:header+36])) != expected[ids]:
            raise ValueError(f"{label}: binary64 state differs at partition {ids}")


def check(bender, native, work, env):
    route = os.environ.get("NBODY_ROUTE_PROBE", "0")
    if route not in ("0", "1") or (route == "1" and not native):
        raise ValueError("NBODY_ROUTE_PROBE must be 0 or 1 and requires --native when set")
    if route == "1":
        from nbody_route_probe import route_images, verify_routes
    src = (HERE / "nbody.ben").read_text(encoding="utf-8")
    if src.count("(defn advance\n") != 1 or src.count("(defn energy\n") != 1:
        raise ValueError("nbody advance/energy source boundary changed")
    stock = src[src.index("(defn advance\n"):src.index("(defn energy\n")]
    cases = list(partitions())
    reversed_controls = list(reversed([x for x in cases if len(set(x)) in (1, 6, 7)]))
    if len(set(cases)) != 877 or len(cases) != 877 or len(reversed_controls) != 23:
        raise ValueError("alias fixture no longer covers the expected identity partitions")
    expected = {case: reference(case) for case in cases}
    streams = [(subset, "".join(" ".join(map(str, x))+"\n" for x in subset).encode())
               for subset in (cases, reversed_controls)]
    for is_stock, body in ((True, stock), (False, reuse_variant(stock))):
        arm = "stock" if is_stock else "reuse"
        d = work / arm
        d.mkdir()
        source, image = d / "nbody.ben", d / "nbody.img"
        source.write_text(body + DRIVER, encoding="utf-8")
        build_image(bender, source, image, d, env, native)
        commands = [("VM", [bender, "--no-jit", source]), ("AOT", [image])]
        if route == "1":
            commands.extend(route_images(bender, source, d, env, is_stock))
        for mode, argv in commands:
            for subset, data in streams:
                result = run(argv, d, env, input_bytes=data)
                label = f"nbody {arm} {mode}"
                verify(result, subset, expected, label)
                if mode.startswith("probe-"):
                    verify_routes(result.stderr, len(subset), mode == "probe-disabled", label)
                elif result.stderr:
                    raise ValueError(f"{label}: unexpected stderr {result.stderr[:600]!r}")
    print(f"nbody ({'native' if native else 'plain'} AOT): 3,600 exact state vectors over 877 partitions and 23 repeats")
    if route == "1":
        print("nbody route: 54,000 generated final-store events across strip and strip-off relinks")


if __name__ == "__main__":
    raise SystemExit(regression_cli(__doc__, check))

#!/usr/bin/env python3
# bench/cross-runtime/wave-gen.py
#
# NOT ACTORS. A plain-generator trampoline baseline for wave.py.
#
# Build a chain of N primed generators. Generator i receives a value via
# send(), adds 1 and yields it back to a driver loop, which forwards it to
# generator i+1. The last stage's value is the result, which MUST equal N.
#
# What it measures: the floor cost of N suspended Python frames plus one
# resume per hop, with no event loop, no mailbox objects and no scheduler.
# There is no concurrency at all: the driver is a for-loop that knows the
# chain order, so a "send" is a direct generator.send(). Read it as the lower
# bound on what any coroutine-based Python wave (wave.py) can achieve, not as
# a competing actor implementation.
#
# Why generators: they are the cheapest suspendable unit in CPython (the same
# frame machinery asyncio coroutines are built on), so the gap to wave.py is
# the cost of asyncio's Task/Queue/event-loop layer.
#
# Mapping to wave.ben: spawn = creating every generator and priming it to its
# first `yield` (the analogue of a proc parked in proc/recv); wave = the driver
# pushing 0 through every stage. Same output shape as wave.ben: deterministic
# `procs=N result=N` on stdout, phase timings on stderr.
#
# Run:  python3 bench/cross-runtime/wave-gen.py <n>

import sys
import time


def stage():
    v = yield          # receive
    yield v + 1        # forward to the driver, which hands it downstream


def main(n: int) -> None:
    # --- spawn: N parked stages ------------------------------------------
    t0 = time.perf_counter()
    chain = []
    for _ in range(n):
        g = stage()
        next(g)        # park at the receive
        chain.append(g)
    t1 = time.perf_counter()

    # --- wave: one value through every stage ------------------------------
    v = 0
    for g in chain:
        v = g.send(v)
    result = v
    t2 = time.perf_counter()

    assert result == n, "wave result must equal stage count"
    print(f"procs={n} result={result}")
    print(f"procs={n} result={result} spawn_ms={1000 * (t1 - t0):.0f} "
          f"wave_ms={1000 * (t2 - t1):.0f} total_ms={1000 * (t2 - t0):.0f}",
          file=sys.stderr)


if __name__ == "__main__":
    if len(sys.argv) < 2 or not sys.argv[1].isdigit() or int(sys.argv[1]) < 1:
        print("usage: wave-gen.py <n>", file=sys.stderr)
        sys.exit(2)
    main(int(sys.argv[1]))

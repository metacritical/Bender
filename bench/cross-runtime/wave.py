#!/usr/bin/env python3
# bench/cross-runtime/wave.py
#
# Trampoline wave over asyncio TASKS: build a chain of N tasks. Task i awaits a
# value on its own mailbox, adds 1, and puts it into task i+1's mailbox. The
# sink reports the final value, which MUST equal N.
#
# A dependency chain, not parallel work: every hop waits for the previous one,
# so it measures spawn cost plus per-hop handoff and event-loop scheduling,
# never parallel speedup.
#
# Why asyncio: a Task is CPython's idiomatic lightweight actor -- a stackless
# coroutine with its own heap frame, parked on an awaitable. The mailbox is an
# asyncio.Queue(maxsize=1): a single-slot mailbox, the closest stdlib analogue
# of a proc mailbox / unbuffered channel. OS threads would be unfair (one OS
# thread per actor) and infeasible at 1M on macOS (4096 threads per process).
# All tasks share ONE thread and ONE event loop: these are concurrent
# coroutines, not parallel actors. The GIL/free-threading question is moot
# because the chain is serial anyway.
#
# Mapping to wave.ben:
#   proc/spawn (fn [] (proc/send down (+ 1 (proc/recv))))
#     -> asyncio.create_task(actor(up, down)), actor = down.put(await up.get() + 1)
#   proc/send head 0 / ev/take done  ->  head.put_nowait(0) / await sink.get()
# Phases are split the same way: spawn = creating every mailbox and task (the
# timer stops when the create calls return, as in wave.ben; a created task has
# not run yet, so its first step up to `await up.get()` is paid inside the
# wave phase); wave = injecting 0 until the sink yields the result. Default GC
# settings, no uvloop: stdlib only.
#
# Run:  python3 bench/cross-runtime/wave.py <n>
# Emits the same line shape as wave.ben: deterministic `procs=N result=N` on
# stdout, phase timings on stderr.

import asyncio
import sys
import time


async def actor(up: asyncio.Queue, down: asyncio.Queue) -> None:
    await down.put(await up.get() + 1)


async def main(n: int) -> None:
    # --- spawn: chain task i -> task i+1, sink mailbox at the end ----------
    t0 = time.perf_counter()
    sink: asyncio.Queue = asyncio.Queue(maxsize=1)
    head = sink
    tasks = []  # keep strong refs: the loop holds tasks only weakly
    for _ in range(n):
        up: asyncio.Queue = asyncio.Queue(maxsize=1)
        tasks.append(asyncio.create_task(actor(up, head)))
        head = up
    t1 = time.perf_counter()

    # --- wave: push one value through the whole chain ----------------------
    head.put_nowait(0)
    result = await sink.get()
    t2 = time.perf_counter()

    assert result == n, "wave result must equal task count"
    print(f"procs={n} result={result}")
    print(f"procs={n} result={result} spawn_ms={1000 * (t1 - t0):.0f} "
          f"wave_ms={1000 * (t2 - t1):.0f} total_ms={1000 * (t2 - t0):.0f}",
          file=sys.stderr)


if __name__ == "__main__":
    if len(sys.argv) < 2 or not sys.argv[1].isdigit() or int(sys.argv[1]) < 1:
        print("usage: wave.py <n>", file=sys.stderr)
        sys.exit(2)
    asyncio.run(main(int(sys.argv[1])))

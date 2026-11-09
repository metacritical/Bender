# Cross-runtime comparison on the default-on build

> **Superseded (2026-11-09).** These numbers are from an early lanes build,
> before the code cache, the pid directory (P1), the C inbox/mailbox (P2) and
> the single-VM GC fix (P3a). Don't quote them. The current comparison is
> [cross-runtime-wave-dd1d66e8](../cross-runtime-wave-dd1d66e8/README.md),
> tagged `erlang-parity-single-vm`. At 1M actors, medians of 3:
>
> | runtime | spawn ms | wave ms | total ms | peak RSS MiB | spawn per actor |
> |---|---:|---:|---:|---:|---:|
> | Bender, single VM (`BENDER_LANES=0`) | 1,371 | 323 | 1,687 | 1,769 | ~1.4 µs |
> | Bender, 11 lanes | 5,063 | 499 | 5,562 | 2,095 | ~5.1 µs |
> | Erlang | 690 | 970 | 1,660 | 2,607 | ~0.69 µs |
> | Go | 738 | 505 | 1,207 | 2,721 | ~0.74 µs |
>
> Against this page: Bender at 1M went from 14.0 s / 11.5 s total to 1.7 s
> (single VM) and 5.6 s (11 lanes), and its spawn cost went from ~8.2 µs to
> ~1.4 µs (single VM) or ~5.1 µs (lanes). Memory is now the lowest of the
> three runtimes.
>
> The "1.31 KB per proc at 1M" figure that appears elsewhere counts procs
> *spawned* with recycled pages, not procs alive at once. A live parked proc
> cost about 2.8 KB at the time (see
> [gmp-scheduler-design.md §3.1](../../../docs/internals/gmp-scheduler-design.md)).
> The whole wave peaking at 1,769 MiB for 1M live actors works out to about
> 1.8 KB per actor, including the GC heap.
>
> The tables below are kept unchanged as a historical record.

Full trampoline wave (N-hop dependency chain, one token). Bender commit at HEAD, default -O2 build, lanes default-on (11 on a 12-core machine), no env vars. Erlang: OTP 29.1.2, ERTS 17.1.1, +S 11:11 +P 8000000. Go: go1.27.3, GOMAXPROCS default (12). Two rotated repetitions per size; all runs correct (result=N) and clean exit.

| N | runtime | spawn ms | wave ms | total ms | wall s | RSS MiB |
|---:|---|---:|---:|---:|---:|---:|
| 100,000 | bender-default | 692 | 574 | 1266 | 1.29 | 356 |
| 100,000 | erlang | 58 | 96 | 154 | 0.29 | 440 |
| 100,000 | go | 56 | 36 | 92 | 0.10 | 279 |
| 200,000 | bender-default | 1430 | 1192 | 2622 | 2.66 | 661 |
| 200,000 | erlang | 117 | 204 | 320 | 0.46 | 695 |
| 200,000 | go | 138 | 70 | 209 | 0.22 | 549 |
| 500,000 | bender-default | 3432 | 3152 | 6585 | 6.69 | 1592 |
| 500,000 | erlang | 316 | 451 | 767 | 0.92 | 1460 |
| 500,000 | go | 318 | 192 | 510 | 0.53 | 1371 |
| 1,000,000 | bender-default | 7003 | 7032 | 14034 | 14.61 | 2125 |
| 1,000,000 | erlang | 682 | 942 | 1624 | 1.78 | 2499 |
| 1,000,000 | go | 676 | 910 | 1586 | 1.63 | 2706 |

Reading: the spawn phase dominates the gap. Erlang and Go spawn about 700K procs per second at 1M; Bender about 143K/s. The wave phase (message traversal) is also about 7x slower, reflecting per-hop cross-lane channel handoff. Memory is comparable to both at 1M.

Raw data: tmp/cross-comparison.json


## Update after the affinity fix (commits 54d4dd69, 416db1a9)

The first table above was measured with a silent regression: the uniform-handle
change broke captured-handle spawn affinity, so every wave hop crossed lanes
and paid two dispatcher forwards (1M total ~14 s). Both defects are fixed:

- find_pid_lane now reads a captured handle's lane field (affinity restored).
- Handle marshal no longer carries the ctl as a marshaled value (dedup made
  later references resolve to nil); it carries lane + serial + the ctl as a
  raw pointer with an explicit incref.
- The dispatcher registers every dispatched spawn in the C lane registry, so
  same-lane sends push straight into the mailbox.

Fixed-build 1M medians (2 reps, same machine, swap-heavy):

| runtime | spawn ms | wave ms | total ms | wall s | RSS MiB |
|---|---:|---:|---:|---:|---:|
| bender-fixed | 8156 | 3353 | 11510 | 13.07 | 2809 |
| erlang | 738 | 1044 | 1782 | 1.96 | 2357 |
| go | 776 | 725 | 1502 | 1.55 | 2713 |
The wave phase improved ~2.1x (7032 -> 3353 ms) and total ~1.2x. The spawn
phase (8.2 s for 1M = ~8.2 us/spawn) is now the dominant remaining cost, which
matches the earlier profiling: closure marshal (funcdef re-serialization) plus
handle allocation. Erlang/Go spawn at ~0.74/0.78 us.
# Cross-runtime comparison on the default-on build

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

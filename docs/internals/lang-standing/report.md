# Five-program language standing: interactive host

See the [evidence-calibrated mechanism explanation](explanation.md) for what the results do and do not show.

AI-authored benchmark study under user direction. Full fresh-process wall time, N=5 paired rotated blocks per program, one warmup each, no trimming. The user explicitly waived a quiet host; browser and other applications remained active. Five blocks cannot balance 11–14 arms across every position, so drift/order and JIT/startup differences limit ranking. Load average at first/last boundaries: 5.92/5.96/4.84 and 3.58/3.64/4.07. Every timed arm passed frozen artifact hash and complete stdout digest. [Protocol](protocol.md), [deviation](deviation.md), [manifest](manifest.json), [raw records](raw.jsonl), and [analysis with every block](analysis.json). Bootstrap intervals are 10,000 fixed-seed resamples of five paired blocks, not uncertainty due to system interference, ports, hardware or runtime versions.

The historical frozen Bender binaries disappeared after a host restart. With explicit parent authorization both AOT arms were newly built from isolated clean `25f97320`; historical build revision `1d23410d` has identical committed compiler/runtime sources but the new binaries do **not** hash-identically match prior artifacts. Runtime and all 10 images, logs, generated sources and rebuilt SBCL FASLs are retained under `artifacts/`; dirty N3/quarantined code excluded. All output was verified against previously frozen performance-size digests. Same output does not guarantee same implementation mechanics, allocation, representation, JIT specialization or all-input semantics.

Runtime versions: Python 3.14.10; Ruby 4.0.9 default and `--yjit`; Node 26.13.0; Bun 1.4.4; Deno 2.9.8; Lua 5.5.1; LuaJIT 2.1.1792588164; Chez 10.4.1; SBCL 2.6.10. C/Rust are pinned prior compiled Mandelbrot binaries. Bender best opts in PC0+proof resident+poll view; only Mandelbrot emits these sites in this cohort; others have no eligible loop emitted.


## mandelbrot (N=1600)

| Runtime | Median ms | Paired runtime / Bender best [95% bootstrap CI] | Five-block range ms |
|---|---:|---:|---:|
| Rust | 165.5 | 0.267 [0.256, 0.281] | 162.7–182.5 |
| C | 165.5 | 0.263 [0.257, 0.269] | 162.2–168.4 |
| deno | 194.2 | 0.322 [0.303, 0.343] | 191.8–219.8 |
| bun | 195.2 | 0.311 [0.302, 0.320] | 188.7–201.0 |
| sbcl-inline | 222.7 | 0.353 [0.341, 0.365] | 209.9–229.9 |
| chez | 274.4 | 0.436 [0.415, 0.469] | 258.2–308.2 |
| node | 370.5 | 0.551 [0.427, 0.652] | 220.2–418.5 |
| luajit | 469.8 | 0.747 [0.729, 0.761] | 468.1–473.7 |
| best | 623.6 | 1.000 [1.000, 1.000] | 618.3–660.3 |
| control | 947.0 | 1.522 [1.467, 1.582] | 939.1–1014.8 |
| lua | 2490.8 | 4.012 [3.886, 4.136] | 2485.8–2596.6 |
| ruby-yjit | 2911.6 | 4.761 [4.517, 5.096] | 2846.2–3378.6 |
| python | 6578.6 | 10.528 [10.176, 10.903] | 6444.2–6908.1 |
| ruby | 7668.4 | 12.323 [11.935, 12.731] | 7662.3–8100.9 |

## nbody (N=5000000)

| Runtime | Median ms | Paired runtime / Bender best [95% bootstrap CI] | Five-block range ms |
|---|---:|---:|---:|
| deno | 362.5 | 0.029 [0.027, 0.032] | 346.5–435.9 |
| bun | 412.1 | 0.031 [0.029, 0.033] | 361.2–427.1 |
| luajit | 461.9 | 0.036 [0.035, 0.037] | 453.5–464.4 |
| node | 670.8 | 0.050 [0.042, 0.058] | 497.1–756.2 |
| chez | 2189.1 | 0.174 [0.166, 0.183] | 2183.4–2280.7 |
| sbcl-inline | 9518.7 | 0.746 [0.708, 0.775] | 9234.4–9856.0 |
| lua | 11450.0 | 0.895 [0.868, 0.923] | 11056.2–11838.3 |
| control | 12324.5 | 0.970 [0.943, 0.996] | 12131.6–12579.6 |
| best | 12609.5 | 1.000 [1.000, 1.000] | 12179.9–13650.7 |
| ruby-yjit | 17314.9 | 1.364 [1.325, 1.401] | 16736.4–18037.6 |
| python | 20378.5 | 1.613 [1.555, 1.656] | 20250.6–21122.6 |
| ruby | 27107.9 | 2.118 [2.048, 2.187] | 26474.4–27317.0 |

## spectralnorm (N=2000)

| Runtime | Median ms | Paired runtime / Bender best [95% bootstrap CI] | Five-block range ms |
|---|---:|---:|---:|
| luajit | 172.0 | 0.049 [0.048, 0.050] | 169.9–174.5 |
| deno | 326.3 | 0.096 [0.090, 0.106] | 298.8–421.2 |
| bun | 371.6 | 0.104 [0.097, 0.108] | 333.8–385.6 |
| node | 512.6 | 0.148 [0.132, 0.165] | 437.7–621.7 |
| sbcl-inline | 1026.1 | 0.294 [0.287, 0.304] | 1013.2–1087.7 |
| chez | 1030.7 | 0.293 [0.287, 0.297] | 1000.0–1076.7 |
| best | 3503.7 | 1.000 [1.000, 1.000] | 3450.7–3634.6 |
| control | 3521.6 | 0.996 [0.984, 1.009] | 3430.1–3578.3 |
| ruby-yjit | 3736.6 | 1.065 [1.042, 1.089] | 3720.6–3808.1 |
| lua | 6881.6 | 1.973 [1.958, 1.988] | 6842.0–7207.8 |
| ruby | 16669.2 | 4.732 [4.655, 4.808] | 16561.6–16725.9 |
| python | 19009.2 | 5.429 [5.293, 5.559] | 18750.5–19497.8 |

## fannkuch (N=10)

| Runtime | Median ms | Paired runtime / Bender best [95% bootstrap CI] | Five-block range ms |
|---|---:|---:|---:|
| bun | 223.3 | 0.061 [0.054, 0.072] | 187.4–303.4 |
| deno | 274.7 | 0.087 [0.072, 0.107] | 259.5–448.7 |
| luajit | 305.9 | 0.084 [0.083, 0.084] | 304.7–319.4 |
| chez | 505.0 | 0.137 [0.135, 0.138] | 502.0–514.1 |
| node | 517.9 | 0.161 [0.132, 0.208] | 470.8–986.0 |
| lua | 2697.7 | 0.728 [0.715, 0.737] | 2655.2–2714.2 |
| control | 3656.7 | 0.994 [0.972, 1.013] | 3644.0–3754.2 |
| best | 3667.9 | 1.000 [1.000, 1.000] | 3660.6–3834.2 |
| ruby-yjit | 3735.1 | 1.001 [0.980, 1.022] | 3570.5–3761.9 |
| python | 4193.5 | 1.135 [1.118, 1.145] | 4174.7–4228.1 |
| ruby | 8171.9 | 2.256 [2.227, 2.293] | 8148.3–8906.2 |

## binary-trees (N=16)

| Runtime | Median ms | Paired runtime / Bender best [95% bootstrap CI] | Five-block range ms |
|---|---:|---:|---:|
| chez | 229.2 | 0.089 [0.084, 0.094] | 212.5–237.8 |
| deno | 236.8 | 0.094 [0.090, 0.097] | 232.4–242.0 |
| bun | 257.5 | 0.107 [0.099, 0.115] | 252.4–293.1 |
| node | 447.7 | 0.174 [0.161, 0.183] | 406.7–453.8 |
| ruby-yjit | 757.6 | 0.302 [0.290, 0.312] | 747.7–786.7 |
| luajit | 840.7 | 0.333 [0.320, 0.340] | 831.9–842.1 |
| ruby | 1387.1 | 0.550 [0.533, 0.560] | 1381.6–1398.8 |
| python | 1581.2 | 0.626 [0.606, 0.637] | 1568.0–1586.2 |
| lua | 2088.2 | 0.834 [0.795, 0.869] | 2056.7–2217.5 |
| best | 2484.8 | 1.000 [1.000, 1.000] | 2470.1–2706.9 |
| control | 2524.5 | 1.016 [0.972, 1.060] | 2486.0–2673.4 |

## Equal-weight common-five summary

Geometric mean of each program’s paired runtime/Bender-best ratio; lower is faster on this five-program set. This is a descriptive ordering, **not a precise ranking** where values are close. Each program has different JIT opportunities and only five blocks. SBCL (three programs) and C/Rust (Mandelbrot only) are excluded rather than imputed.

| Descriptive order | Runtime | Geometric mean ratio vs Bender best |
|---:|---|---:|
| 1 | bun | 0.092 |
| 2 | deno | 0.094 |
| 3 | luajit | 0.130 |
| 4 | node | 0.163 |
| 5 | chez | 0.194 |
| 6 | best | 1.000 |
| 7 | control | 1.082 |
| 8 | ruby-yjit | 1.159 |
| 9 | lua | 1.339 |
| 10 | python | 2.308 |
| 11 | ruby | 2.736 |

Bun/Deno are too close to rank confidently; likewise Bender default/best and Ruby YJIT overlap across this short, interactive-host study. The common-five geometric mean weights each program equally rather than by real workload frequency. `analysis.json` contains block-by-block variation and intervals; individual program CI overlap does not prove equivalence. No production edits or pushes were made by this measurement agent.

# Cross-language benchmark results, 2026-11-25 (first table)

**AI-authored measurement and report**, produced by `bench/benchmarksgame/compare-languages.py` at Bender build HEAD `d3ad955ad` (runtime `1.43.0-dev-53b0b3e01`, which includes the native-registry fast path 58404330c). Apple M2 Pro, macOS 26.6.2, Apple clang 21.0.0, SBCL 2.6.10, rustc 1.99.1, Node 26.13.1, Bun 1.4.3, Deno 2.9.8, Python 3.14.2, Chez 10.4.1, Lua 5.5.1, LuaJIT 2.1.1795119671, Ruby 4.0.10.

## How to read this table

- **Every run's output was checked byte-for-byte** (or by SHA-256 for large outputs) against the frozen perf-size oracles in `bench/benchmarksgame/expected/perf/`. No arm is timed without passing.
- **Absolute times are load-caveated.** The run used the user-approved contamination-guard policy, not a quiet machine: three alternating pairs per program plus a warm-up, each pair re-run once if any non-harness process exceeded 15% CPU. Every pair was flagged; 1-minute load averages ranged 4.4–25.5 during the run. Paired ratios within a pair are more trustworthy than medians; the bootstrap CIs do not account for systematic load.
- **Node, LuaJIT and Ruby were upgraded by Homebrew mid-run** (15:16: node 26.13.0→26.13.1 with a new simdjson, LuaJIT 2.1.1792588164→2.1.1795119671, Ruby 4.0.9→4.0.10). Those arms were re-measured in a separate session for the seven programs already complete; their ratios there are unpaired medians without CI and are marked "unpaired" in the raw report. The Rust compiler was also removed, but the compiled Rust binaries were hash-verified unchanged.
- Algorithm mismatches are recorded in the fairness table of `bench/benchmarksgame/README.md` (regex-redux hand matcher vs PEG; fasta buffering; binary-trees cons vs 2-slot array; k-nucleotide hash table variants). C and Rust ports follow the Bender algorithm; they are single-threaded, no SIMD.
- Ratios are wall time relative to **SBCL-best** (the tuned SBCL arm) and to **C**; >1 means slower than the reference.

## Best Bender arm versus references

| Program | Best Bender arm | Bender s | SBCL-best s | C s | Rust s | Bender / SBCL-best | Bender / C | Bender / Rust |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| nbody | native | 11.82 | 0.293 | 0.238 | 0.231 | **40.95** | 49.9 | 51.0 |
| spectralnorm | native | 32.12 | 1.928 | 1.178 | 1.190 | **19.19** | 27.0 | 27.0 |
| binary-trees | native | 2.116 | 0.130 | 0.286 | 0.286 | **16.72** | 7.43 | 7.35 |
| fannkuch | plain | 3.906 | 0.282 | 0.186 | 0.231 | **13.65** | 21.0 | 16.3 |
| fasta | native | 1.405 | 0.136 | 0.134 | 0.131 | **10.35** | 10.4 | 10.3 |
| mandelbrot | native | 2.189 | 0.235 | 0.192 | 0.181 | **9.28** | 11.6 | 11.9 |
| revcomp | native | 0.336 | 0.124 | 0.184 | 0.025 | **2.70** | 1.85 | 13.5 |
| regex-redux | plain | 1.147 | 0.672 | 1.466 | 0.346 | **1.72** | 0.79 | 3.32 |
| k-nucleotide | native | 2.461 | 2.183 | 0.238 | 0.293 | **1.13** | 10.4 | 8.48 |

Geometric mean over the five programs where every arm ran (binary-trees, mandelbrot, nbody, spectralnorm, fannkuch): best Bender ≈ **17.9× SBCL-best** and **19.3× C**; SBCL as shipped 2.9×, Node 2.1×, Bun 1.5×, Deno 2.1×, Chez 2.6×, LuaJIT 2.2×, Lua 18.2×, Python 37.9×, Ruby 42.0× (all relative to SBCL-best).

## Full per-program arms

Median wall seconds; ratio columns are median paired ratio with 95% bootstrap CI (or "unpaired" for the separate-session arms).

### nbody (5,000,000 steps)

| Arm | s | / SBCL-best | / C |
|---|---:|---:|---:|
| bender-plain | 11.864 | 40.08 [40.05, 42.00] | 49.84 |
| bender-native | 11.825 | 40.95 [40.38, 43.12] | 49.93 |
| sbcl (as shipped, boxed) | 9.678 | 33.05 | 40.01 |
| sbcl-best | 0.293 | 1.00 | 1.22 |
| c | 0.238 | 0.82 | 1.00 |
| rust | 0.231 | 0.79 | 0.96 |
| node | 0.438 | 1.50 (unpaired) | 1.84 |
| bun | 0.454 | 1.56 | 1.91 |
| deno | 0.507 | 1.76 | 2.13 |
| chez | 2.235 | 7.63 | 9.13 |
| luajit | 0.487 | 1.66 (unpaired) | 2.05 |
| lua | 11.207 | 38.27 | 45.16 |
| python | 23.499 | 79.47 | 98.71 |
| ruby | 26.702 | 91.18 (unpaired) | 112.16 |

### spectralnorm (5500)

| Arm | s | / SBCL-best | / C |
|---|---:|---:|---:|
| bender-plain | 77.098 | 39.21 | 63.14 |
| bender-native | 32.123 | 19.19 [16.49, 20.27] | 26.98 |
| sbcl | 7.484 | 4.11 | 6.27 |
| sbcl-best | 1.928 | 1.00 | 1.37 |
| c | 1.178 | 0.73 | 1.00 |
| rust | 1.190 | 0.75 | 1.03 |
| node | 2.081 | 1.05 | 1.67 |
| bun | 2.343 | 1.18 | 1.62 |
| deno | 2.407 | 1.22 | 1.88 |
| chez | 8.019 | 4.05 | 6.36 |
| luajit | 1.294 | 0.67 | 1.10 |
| lua | 54.435 | 28.30 | 45.48 |
| python | 203.933 | 116.18 | 159.17 |
| ruby | 130.943 | 70.41 | 107.01 |

### binary-trees (16)

| Arm | s | / SBCL-best | / C |
|---|---:|---:|---:|
| bender-plain | 2.169 | 16.65 | 7.54 |
| bender-native | 2.116 | 16.72 [11.84, 16.73] | 7.43 |
| sbcl | 0.179 | 1.40 | 0.63 |
| sbcl-best | 0.130 | 1.00 | 0.45 |
| c (malloc/free nodes) | 0.286 | 2.21 | 1.00 |
| rust (Box nodes) | 0.286 | 2.24 | 1.00 |
| node | 0.872 | 6.69 (unpaired) | 3.05 |
| bun | 0.341 | 2.55 | 1.19 |
| deno | 0.339 | 2.60 | 1.19 |
| chez | 0.237 | 1.87 | 0.83 |
| luajit | 1.981 | 15.20 (unpaired) | 6.93 |
| lua | 2.191 | 16.81 | 7.62 |
| python | 1.925 | 14.33 | 6.74 |
| ruby | 2.451 | 18.81 (unpaired) | 8.58 |

### fannkuch (10)

| Arm | s | / SBCL-best | / C |
|---|---:|---:|---:|
| bender-plain | 3.906 | 13.65 [13.22, 16.36] | 20.97 |
| bender-native | 4.262 | 14.90 | 22.88 |
| sbcl | 0.288 | 1.01 | 1.55 |
| sbcl-best | 0.282 | 1.00 | 1.54 |
| c | 0.186 | 0.65 | 1.00 |
| rust | 0.231 | 0.82 | 1.26 |
| node | 0.980 | 3.48 | 4.05 |
| bun | 0.401 | 1.40 | 1.91 |
| deno | 1.103 | 3.91 | 4.56 |
| chez | 0.513 | 1.79 | 2.76 |
| luajit | 0.351 | 1.23 | 1.89 |
| lua | 2.895 | 10.12 | 15.54 |
| python | 5.144 | 18.58 | 28.56 |
| ruby | 9.014 | 32.29 | 49.62 |

### fasta (700,000)

| Arm | s | / SBCL-best | / C |
|---|---:|---:|---:|
| bender-plain | 1.442 | 10.59 | 10.76 |
| bender-native | 1.405 | 10.35 [7.90, 10.39] | 10.44 |
| sbcl | 0.187 | 1.37 | 1.45 |
| sbcl-best | 0.136 | 1.00 | 1.02 |
| c | 0.134 | 0.99 | 1.00 |
| rust | 0.131 | 1.01 | 1.02 |
| node | 0.512 | 3.77 (unpaired) | 3.83 |
| bun | 0.237 | 1.75 | 1.82 |
| deno | 0.241 | 1.79 | 1.80 |

### mandelbrot (1600)

| Arm | s | / SBCL-best | / C |
|---|---:|---:|---:|
| bender-plain | 2.202 | 9.50 | 12.07 |
| bender-native | 2.189 | 9.28 [9.19, 9.44] | 11.56 |
| sbcl | 0.240 | 1.03 | 1.32 |
| sbcl-best | 0.235 | 1.00 | 1.25 |
| c | 0.192 | 0.80 | 1.00 |
| rust | 0.181 | 0.78 | 0.99 |
| node | 0.292 | 1.25 (unpaired) | 1.52 |
| bun | 0.289 | 1.23 | 1.51 |
| deno | 0.388 | 1.68 | 2.11 |
| chez | 0.336 | 1.23 | 1.50 |
| luajit | 0.545 | 2.32 (unpaired) | 2.84 |
| lua | 3.176 | 10.87 | 13.55 |
| python | 8.204 | 31.95 | 38.99 |
| ruby | 7.878 | 33.59 (unpaired) | 40.98 |

### revcomp (fasta-400000 input)

| Arm | s | / SBCL-best | / C |
|---|---:|---:|---:|
| bender-plain | 0.338 | 2.66 | 1.85 |
| bender-native | 0.336 | 2.70 [2.48, 2.74] | 1.85 |
| sbcl (char streams) | 0.332 | 2.68 | 1.81 |
| sbcl-best (byte I/O) | 0.124 | 1.00 | 0.67 |
| c | 0.184 | 1.49 | 1.00 |
| rust | 0.025 | 0.20 | 0.14 |
| node | 0.294 | 2.36 (unpaired) | 1.60 |
| bun | 0.131 | 1.03 | 0.70 |
| deno | 0.280 | 2.25 | 1.57 |

### regex-redux (fasta-400000 input)

| Arm | s | / SBCL-best | / C |
|---|---:|---:|---:|
| bender-plain (PEG) | 1.147 | 1.72 [1.60, 1.72] | 0.79 |
| bender-native | 1.160 | 1.66 | 0.82 |
| sbcl (hand matcher) | 1.898 | 2.81 | 1.34 |
| sbcl-best | 0.672 | 1.00 | 0.46 |
| c (POSIX regex) | 1.466 | 2.18 | 1.00 |
| rust (hand matcher) | 0.346 | 0.52 | 0.24 |
| node (RegExp) | 0.236 | 0.35 (unpaired) | 0.16 |
| bun | 0.074 | 0.11 | 0.05 |
| deno | 0.350 | 0.52 | 0.24 |

### k-nucleotide (fasta-400000 input)

| Arm | s | / SBCL-best | / C |
|---|---:|---:|---:|
| bender-plain | 2.473 | 1.10 | 10.62 |
| bender-native | 2.461 | 1.13 [0.82, 1.19] | 10.43 |
| sbcl (char streams) | 1.103 | 0.51 | 4.65 |
| sbcl-best | 2.183 | 1.00 | 9.12 |
| c (open-addressed table) | 0.238 | 0.11 | 1.00 |
| rust | 0.293 | 0.13 | 1.23 |
| node | 1.234 | 0.57 (unpaired) | 5.19 |
| bun | 0.731 | 0.33 | 3.08 |
| deno | 1.258 | 0.55 | 5.30 |

Note: the "best" SBCL k-nucleotide port is slower than the shipped one here (2.18 s vs 1.10 s); its byte-oriented rewrite needs attention before it is treated as the SBCL bar for that program.

## Observations for the campaign

1. **Numeric kernels dominate the gap**: nbody (41×), spectralnorm (19×), fannkuch (14×), mandelbrot (9×). Scripting-language JITs (Bun, Node, LuaJIT) land within 1–2.5× of SBCL-best on these, so the gap is not inherent to a dynamic language runtime.
2. **binary-trees (17×)** is allocation and interpreter dispatch, with no native code at all (registration refused); C and Rust with malloc'd nodes are themselves 2.2× behind SBCL's cons cells.
3. **Native AOT still does not help** fasta, binary-trees, revcomp, k-nucleotide (≈ plain) and is slower than plain on fannkuch (14.9× vs 13.7×). The remaining VM↔native boundary exits are the suspect.
4. **Strings/I/O programs are close**: k-nucleotide 1.1×, regex-redux 1.7× (and faster than C's POSIX regex), revcomp 2.7×.
5. Bender is roughly **19× C** on the geometric mean; the long-term 1.10× Rust/Node target is far off, and Bun/Node currently beat Bender on every program.

Raw per-run records, manifest, and the generated report are in the result root (`/private/tmp/bg-cross-perf`, machine-local). History rows for this run are in `cross-language-history.md`.

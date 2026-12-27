# Benchmarks across languages

These AI-run results were collected under the project owner's direction.
The tables below link to complete recorded reports, not new measurements
from building the site. Read the matching rules before ranking a row:
some ports have different numeric, library, or scheduling semantics.

The [full 80-case runner and inventory](../bench/README.md) cover the standard
CPU suites and the Stalin old and FDLCC benchmarks. `make bench` runs eight
warm workloads across Bender Native, C, Rust, Julia, Go, SBCL, Zig and LuaJIT
for three blocks. `make bench ARGS="--deep"` runs the full catalog with five
blocks. Add `--list` to inspect coverage or `--wpo` to request experimental
native optimizations for Bender.

## Per-program JIT, AOT, and language results

The complete per-program milliseconds are here, not only the suite totals:

- [Warm CPU micros: each of the eight programs](../bench/results/cpu-refresh-ccdb102e0/README.md#warm-micros)
- [Extended workloads: all eleven programs](../bench/results/cpu-refresh-ccdb102e0/README.md#extended)
- [Benchmarks Game: all nine programs](../bench/results/cpu-refresh-ccdb102e0/README.md#benchmarks-game)
- [Apple matrix: CPU, Metal, MPS, first call, and transfers](../bench/results/cpu-refresh-ccdb102e0/README.md#apple-matrix-hardware)

Each CPU row lists source with the opt-in loop JIT, source with it off,
native AOT, Julia, C, Rust, and SBCL where available. The parentheses in
peer cells are the JIT-minus-peer difference. The Game timings are
**load-flagged**, and stock ports can do different work; consult the
[method and comparability notes](../bench/results/cpu-refresh-ccdb102e0/NOTES.md)
before interpreting a difference.

## First call versus warm execution

This is a **separate**, matched two-workload test on an Apple M2 Pro,
not the stock multilingual panel above. Eight rotated fresh-process
launches per arm; times are medians in milliseconds. All outputs matched.
The host was not qualified as quiet. AOT build time is excluded.

| Workload | Mode | Launch to ready | First call | Launch to first result | Warm call |
|---|---|---:|---:|---:|---:|
| Pi sum | Bender VM | 7.839 | 45.937 | 54.019 | 45.917 |
| Pi sum | Bender loop JIT | 8.325 | 5.391 | 13.774 | 5.332 |
| Pi sum | Bender native AOT | 8.416 | 4.522 | 13.017 | 4.606 |
| Pi sum | Julia | 97.333 | 8.439 | 155.249 | 4.583 |
| Scalar Mandelbrot | Bender VM | 7.903 | 0.381 | 8.384 | 0.379 |
| Scalar Mandelbrot | Bender loop JIT | 8.210 | 0.126 | 8.439 | 0.100 |
| Scalar Mandelbrot | Bender native AOT | 8.378 | 0.055 | 8.432 | 0.048 |
| Scalar Mandelbrot | Julia | 89.139 | 8.733 | 154.379 | 0.051 |

Julia's first-call timer includes kernel compilation. Bender's JIT entered
native code on both first calls. Launch-to-result includes setup and
printing; these are separate medians, so subtracting columns does not
measure a startup or JIT phase. The single offline AOT builds took
812.768 ms for pi sum and 435.352 ms for Mandelbrot.
[Full method, matching, receipts and rerun command](../bench/results/loop-startup-590193fc0/README.md).

## Later indexed-JIT spectral-norm screen

The older Game table above predates the opt-in indexed-reduction JIT.
The AI-run candidate `5801c6b68` was measured separately on the same M2
Pro: two discarded launches, then median of three fresh processes per arm.
Times include launch and JIT compilation but not offline builds. All 65
outputs matched. The host was not qualified as quiet, and these results
must not be paired with the earlier Game table.

| Mode | N=600 ms | N=5500 ms |
|---|---:|---:|
| Bender indexed JIT | 40.041 | 2,184.258 |
| Bender native AOT | 25.386 | 1,289.700 |
| Julia | 308.697 | 1,749.443 |
| SBCL | 40.202 | 1,454.003 |
| C | 17.211 | 1,087.499 |
| Rust | 17.197 | 1,086.218 |
| Bender interpreter | 780.288 | not run |

The single Bender AOT build took 910.474 ms offline. This narrowly guarded
pilot does not read persisted PGO, and this screen does not establish
general JIT performance. [Details and retained receipts](recovery/source-jit-indexed.md#matched-multilingual-cpu-screen).
The separate [SBCL/Clang code-generation audit](../bench/results/spectral-codegen-590193fc0/README.md)
and [two-observation AOT PGO experiment](../bench/results/spectral-warmup-pgo/README.md)
document which changes actually affected execution.

## 26 December 2026: native hotpath optimizations (Benchmarks Game)

A separate **3-arm screen** (`bender-native`, `c`, `rust`) was run at
`67ab761df` (the same four native-hotpath commits `76c8df9e5..d3b37e4f5` plus
regenerated `linalg_native_gen.c`, rebased onto `master` `000b7f623` as
`711c73944..63d620748`). Five interleaved pairs per program; all 12/12
attempts per program were load-flagged because external benchmark work was
active on other cores. Deterministic `/usr/bin/time -l` instruction counts
cover all nine canonical programs plus the three `-tvec` variants.

| Program | Bender wall (s) | C wall (s) | Bender / C (95% CI) | Bender instrs (B) | C instrs (B) |
|---|---:|---:|---:|---:|---:|
| `revcomp` | 0.134 | 0.184 | 0.730 [0.715, 0.984] | 3.009 (1.23x C) | 2.450 |
| `regex-redux` | 1.104 | 1.377 | 0.803 [0.796, 0.808] | 18.884 (0.96x C) | 19.685 |
| `spectralnorm` | 1.322 | 1.157 | 1.140 [1.137, 1.146] | 4.121 (3.39x C) | 1.214 |
| `mandelbrot` | 0.294 | 0.187 | 1.573 [1.554, 1.646] | 3.938 (4.12x C) | 0.956 |
| `binary-trees` | 0.777 | 0.241 | 3.219 [3.033, 3.319] | 12.401 (2.46x C) | 5.049 |
| `fannkuch` | 0.621 | 0.184 | 3.341 [3.314, 3.454] | 10.861 (9.67x C) | 1.123 |
| `nbody` | 0.826 | 0.241 | 3.469 [3.260, 3.503] | 17.212 (7.12x C) | 2.418 |
| `fasta` | 0.944 | 0.132 | 7.126 [7.048, 7.407] | 16.596 (64.82x C) | 0.256 |
| `k-nucleotide` | 1.699 | 0.237 | 7.165 [7.005, 7.511] | 30.578 (10.89x C) | 2.807 |

Geometric mean across all nine programs: Bender **`2.327x` C**, Rust
`0.689x` C. Track 4 also cut `k-nucleotide 400000` VM exits from `4,000,107`
to `108` (`31.72B -> 30.60B` instrs) and `fannkuch-tvec 10` from `187.67B`
(`off`) / `16.11B` (Track 3 alone) to `13.15B` instrs (`13.136B` in the
cross-language run).
[Full report, `-tvec` counts, remaining gaps, and reproduction commands](../bench/results/native-hotpaths-67ab761df/README.md).

## Current comparison panels

For new CPU reports, use the [Natalie and ClojureNative recipe](../bench/micro/ruby-native/README.md)
on the same host. It covers the eight warm micros, eleven extended workloads,
nine Benchmarks Game programs, and the five Ruby compiler blog workloads.

| Report | What is included |
|---|---|
| [26 Dec 2026: native hotpath optimizations (Benchmarks Game)](../bench/results/native-hotpaths-67ab761df/README.md) | Separate 3-arm (`bender-native`, C, Rust) 5-pair load-caveated screen at `67ab761df` (rebased as `63d620748`), plus deterministic `/usr/bin/time -l` instruction counts including `-tvec` variants, `k-nucleotide`/`fannkuch-tvec` Track 4 deltas, and remaining `fasta` hotpath analysis. |
| [18 Dec 2026: fresh million-hop wave at the 128-byte GC pace](../bench/results/wave-refresh-ccdb102e0/README.md) · [per-launch CSV](../bench/results/wave-refresh-ccdb102e0/milliseconds.csv) | Five rotated, exact-output launches each for eleven modes: Bender fibers and actors, Go, Erlang, Rust/Tokio, Python asyncio and Ruby. Separate spawn, handoff, whole process, and offline-build times. The earlier [96-byte baseline](../bench/results/wave-refresh-534d1a714/README.md) is retained for the GC comparison. |
| [18 Dec 2026: CPU comparison and Apple matrix hardware](../bench/results/cpu-refresh-ccdb102e0/README.md) · [CSV](../bench/results/cpu-refresh-ccdb102e0/milliseconds.csv) · [notes](../bench/results/cpu-refresh-ccdb102e0/NOTES.md) | Warm microbenchmarks, extended workloads, and the Benchmarks Game at `ccdb102e0`. Bender source loop-off/on and verified native AOT versus Julia, C, Rust, and SBCL. Metal/MPS timings have separate resident and transfer-inclusive rows; ANE was not run. All Game blocks were load-flagged. |
| [17 Dec 2026: loop-JIT comparison](../bench/results/hot-loop-ef017bec6/README.md) · [CSV](../bench/results/hot-loop-ef017bec6/milliseconds.csv) | Previous CPU panel at `766ed4f10`/`590193fc0`, retained for the loop-JIT coverage history. |
| [17 Dec: first-call and warm JIT versus AOT](../bench/results/loop-startup-590193fc0/README.md) | Matching pi sum and scalar Mandelbrot computations in fresh Bender and Julia processes, including launch markers and separate offline build times. |
| [16 Dec 2026: extended language panel](../bench/results/languages-4863bde4a/README.md) · [all tables](../bench/results/languages-4863bde4a/tables.md) · [CSV](../bench/results/languages-4863bde4a/milliseconds.csv) | All measured languages, per-program timing and gaps, raw five-sample series, representation variants, PGO versus no PGO, and the million-hop wave. |

## Earlier comparisons

| Report | What is included |
|---|---|
| [6 Dec 2026: broad language panel](../bench/micro/results/2026-12-06/table.md) · [scope caveats](../bench/micro/results/2026-12-06/comparability.md) · [JSON](../bench/micro/results/2026-12-06/results.json) | Classic and extended workloads, multiple Bender execution tiers, and language columns including Zig, Go, Swift, Java, JavaScript, Lua, Python, and Haxe where ports were available. Historic matrix rows have a thread-count caveat. |
| [Historical actor and fiber waves](../bench/results/cross-runtime-wave-dd1d66e8/README.md) · [December 3 mode matrix](../bench/micro/trampoline-wave-screen/README.md#historical-cross-runtime-comparison) · [JSON](../bench/micro/trampoline-wave-screen/million-hop-matrix-6e798421.json) | Bender fibers beat single-scheduler Go and Erlang in the December 3 run; Rust/Tokio was faster. The December 16 runner did not pin the reference schedulers the same way. These are serial-latency workloads, not parallel throughput. |
| [28 Nov 2026: ttfx terminal effects](internals/ttfx-results-2026-11-28-b08173f0a.md) | Five effects against Rust, Lua, LuaJIT, and Chez; whole processes, byte-matched output, and a busy-host caveat. |

## How to read the timings

- **Warm kernel** excludes launch. **Whole process** includes startup and
  any runtime compilation the process took on. Neither includes an offline
  build unless a report explicitly says so.
- In the stock warm CPU micro panel, the Bender and Julia ports discard
  an initial run and report their fastest of five timed in-process runs;
  the table reports the median across three process launches. Other
  language ports may have different internal timing conventions.
- Build, profiling, transfer, first call, and warm execution costs are not
  interchangeable. An unreported phase is unknown, not zero.
- A Bender win on one kernel is not a universal speedup. The reports include
  regressions, invalid or missing ports, and output-matching checks.

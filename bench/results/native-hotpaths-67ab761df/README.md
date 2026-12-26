# Native hotpath optimizations — Benchmarks Game screen

AI-run measurement on **26 December 2026** (macOS, Apple Silicon) for the
`perf/native-hotpaths` stack at `67ab761df` (the four AI-authored native
executor commits `76c8df9e5..d3b37e4f5` plus regenerated `linalg_native_gen.c`
on top of `clj/upstream-test-bridge` `f185128d4`). That same four-commit
optimization stack was subsequently rebased without conflict onto local
`master` (`000b7f623`) as `711c73944..63d620748`, with `linalg_native_gen.c`
regenerated at `63d620748`.

This is a **separate 3-arm screen** (`bender-native`, `c`, `rust`) and must
not be mixed row-for-row with the 18 December 2026 multi-language panel
([cpu-refresh-ccdb102e0](../cpu-refresh-ccdb102e0/README.md)). External
benchmark activity (`bench_all.py`) was running on other cores during the
wall-clock runs: **12 of 12** timed attempts per program (including warmups
and retries) were load-flagged by `compare-languages.py`. Retired instruction
counts from `/usr/bin/time -l` are deterministic and unaffected by background
CPU load.

## What changed in this stack

| Commit (`63d620748` base `000b7f623`) | Change |
|---|---|
| `711c73944` | Keep non-rehashing `table` insertion and `nil` removal inside native executors (`BENDER_NATIVE_TABLE_PUT_ANY`). |
| `12cb01f32` | Keep `string/slice` and in-capacity `buffer/push-byte` inside Tier-B executors (`BENDER_NATIVE_EXTRA_LEAF`). |
| `c7bc2a8af` | Support `call1`/`calli`/`len`, `:s32` (`int-array`), non-vectorizable typed nests, and `ldu`/`tcall` upvalue propagation in typed loop strips (`BENDER_NATIVE_TVEC_STRIP_EXTRA`). |
| `16144c1d8` | Follow unconditional `jmp` targets in `native-run-lengths-s1a` (`BENDER_NATIVE_JMP_RUN`) for loops ending in `call; addim; jmp -k; ret`, and lower monomorphic proven `:native-typed-array-slots` accesses outside loop strips (`BENDER_NATIVE_TVEC_STRIP_EXTRA`). |
| `63d620748` | Regenerate `src/core/linalg_native_gen.c` (`97` executors from `241` actual roots) for the updated executors. |

Track 4 deterministic `--work-profile` reductions (`--no-auto-pgo`, `BENDER_NO_PROFILE=1`):

- `k-nucleotide 400000`: interpreted dispatches `8,003,797 -> 3,347`, VM exits `4,000,107 -> 108`, `count-kmers` entries `4,000,022 -> 23`, retired instructions `31.72B -> 30.60B`.
- `fannkuch-tvec 10`: interpreted dispatches `7,257,676 -> 76`, VM exits `7,257,601 -> 1`, `count-flips` entries `10,886,400 -> 3,628,800`, retired instructions `187.67B` (`off`) / `16.11B` (Track 3 alone) `-> 13.15B`.

## Canonical Benchmarks Game (5 pairs, perf size, load-flagged)

Whole-process wall-clock medians in **seconds** from
`bench/benchmarksgame/compare-languages.py --arms bender-native,c,rust --size perf --pairs 5 --skip-quiet-check`.
Lower is better. All 12/12 attempts per program were load-flagged.

| Program | Bender native (s) | C (s) | Rust (s) | Bender / C (95% CI) | Rust / C (95% CI) |
|---|---:|---:|---:|---:|---:|
| `revcomp` | 0.133547 | 0.183736 | 0.021004 | 0.730 [0.715, 0.984] | 0.114 [0.109, 0.116] |
| `regex-redux` | 1.103822 | 1.376552 | 0.347361 | 0.803 [0.796, 0.808] | 0.253 [0.245, 0.254] |
| `spectralnorm` | 1.322154 | 1.156513 | 1.153792 | 1.140 [1.137, 1.146] | 0.991 [0.967, 1.009] |
| `mandelbrot` | 0.293958 | 0.186878 | 0.184796 | 1.573 [1.554, 1.646] | 0.989 [0.979, 1.044] |
| `binary-trees` | 0.776852 | 0.240636 | 0.292783 | 3.219 [3.033, 3.319] | 1.215 [1.185, 1.288] |
| `fannkuch` | 0.621064 | 0.184478 | 0.183385 | 3.341 [3.314, 3.454] | 1.003 [0.968, 1.038] |
| `nbody` | 0.825996 | 0.240922 | 0.236416 | 3.469 [3.260, 3.503] | 0.991 [0.950, 1.014] |
| `fasta` | 0.943787 | 0.132381 | 0.130785 | 7.126 [7.048, 7.407] | 0.986 [0.942, 1.029] |
| `k-nucleotide` | 1.699395 | 0.237186 | 0.242775 | 7.165 [7.005, 7.511] | 1.043 [0.990, 1.229] |
| **Geometric mean (n=9)** | — | — | — | **2.327** | **0.689** |

## Retired instruction counts (deterministic, `/usr/bin/time -l`)

Built with `--aot <prog>.ben --native --no-auto-pgo` and executed with
`BENDER_NO_PROFILE=1` at `67ab761df`. Inputs: `binary-trees 16`,
`fannkuch 10`, `fasta 700000`, `mandelbrot 1600`, `nbody 5000000`,
`spectralnorm 2000`, and `fasta 400000` on stdin for `k-nucleotide`,
`regex-redux`, and `revcomp`.

| Program | Bender (B) | C (B) | Rust (B) | Bender / C (instrs) | Bender RSS (MiB) |
|---|---:|---:|---:|---:|---:|
| `regex-redux` | 18.884 | 19.685 | 1.691 | 0.96x | 55.8 |
| `revcomp` | 3.009 | 2.450 | 0.169 | 1.23x | 28.8 |
| `binary-trees` | 12.401 | 5.049 | 5.408 | 2.46x | 136.4 |
| `spectralnorm` | 4.121 | 1.214 | 1.178 | 3.39x | 10.9 |
| `spectralnorm-tvec` | 5.560 | 1.214 | 1.178 | 4.58x | 11.1 |
| `mandelbrot` | 3.938 | 0.956 | 0.921 | 4.12x | 11.2 |
| `nbody` | 17.212 | 2.418 | 2.071 | 7.12x | 11.1 |
| `fannkuch` | 10.861 | 1.123 | 1.086 | 9.67x | 10.9 |
| `k-nucleotide` | 30.578 | 2.807 | 3.682 | 10.89x | 99.3 |
| `fannkuch-tvec` | 13.136 | 1.123 | 1.086 | 11.69x | 11.0 |
| `nbody-tvec` | 37.452 | 2.418 | 2.071 | 15.49x | 11.0 |
| `fasta` | 16.596 | 0.256 | 0.376 | 64.82x | 16.8 |

## Remaining hotpath gaps

- Eight of the nine canonical programs plus all three `-tvec` variants now
  execute `<= 3,350` interpreted dispatches across the whole run. Remaining
  gaps reflect NaN-boxed dispatch and type guards (`nbody`, `fannkuch`),
  generic `tv_inline_*` kind switches in unhinted `nbody-tvec` where
  module-level `double-array` bindings flow through parameters without
  `:native-typed-array-slots`, GC-managed tree objects versus arena
  allocation (`binary-trees`), and boxed open-addressed hashing
  (`k-nucleotide`).
- `fasta` (`64.82x` C instructions) is the lone interpreter hotpath: at
  `N=50000`, `--work-profile` records `11,003,499` interpreted dispatches,
  `800,604` VM exits, and `400,000` `continuation_refusals`. `select-char`
  captures `gen-random` (`environments_length = 1` without
  `BENDER_NATIVE_LIGHT_FRAME`), so `bender_native_call_enter` in
  `src/core/vm.c` refuses native continuation entry; `gen-random` mutates
  captured `seed` (`BENDER_NATIVE_CAPTURED_STATE_LEAF=0`), sending each draw
  through the VM and finishing in a `(tcall 1)` string-index tail call.

## Compiler artifact size (macOS ARM64, `63d620748`)

- `build/bender` (unstripped): `5,527,160` bytes (~5.3 MiB)
- Stripped copy of `build/bender`: `5,150,736` bytes (~4.9 MiB)
- `build/libbender.a`: `6,485,328` bytes (~6.2 MiB)
- Segments (`size build/bender`): `__TEXT` `4,456,448` bytes, `__DATA` `770,048` bytes

## Reproduce

```sh
python3 -B bench/benchmarksgame/compare-languages.py build /tmp/bg_panel --arms bender-native,c,rust
python3 -B bench/benchmarksgame/compare-languages.py measure /tmp/bg_panel --arms bender-native,c,rust --size perf --pairs 5 --skip-quiet-check
python3 -B bench/benchmarksgame/compare-languages.py report /tmp/bg_panel
```

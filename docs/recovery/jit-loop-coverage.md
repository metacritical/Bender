# ARM64 direct loop coverage

AI-authored follow-up to [the pi-sum pilot](jit-third-call.md), on
`perf/hot-loop-coverage` from `fc72fc5a4`. The switch remains
`make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1` followed by `BENDER_JIT_LOOPS=1`.

## Source census

The AI-run census used the built-in PGO collector with the JIT off, disassembled
each retained definition, and joined sampled taken edges to negative branch
offsets. It checked exact stdout against an ordinary `--no-jit` launch, then
repeated the input with the loop JIT and verified the output again. Ranking is
sampled edge count times backward span. It overcounts nested work and can
undersample edges when a repeated event pattern aligns with the sample period;
these are candidates for inspection, not exclusive timings or type evidence.

| Unchanged source | Newly entered path | Native iterations in the census |
|---|---|---:|
| Micro `mandel` | Scalar loop with early exit | 85,465 |
| Game `mandel-iter`, size 200 | Scalar loop with early exit | 912,331 |
| Micro explicit `matmul!` | In-range array initialization | 5,975,745 |
| Extended `nsieve`, check size 4 | Strided byte-buffer overwrite | 706,212 |
| Micro `pisum` | Existing counted reduction, coexists with the new plans | 29,996,745 |

All 22 inputs matched: the micro suite, eleven extended check workloads,
idiomatic N-body, and nine Benchmarks Game check workloads. JIT counts are
whole-run counters by lowering; PGO edges include the function and original PC.
The census observed 359 taken backedge rows across the inputs.

## Remaining hot loops

| Workloads | Original bytecode evidence | Missing lowering |
|---|---|---|
| Micro matrix loops | `matmul!` PC 32→20 and `gram!` PC 21→10 | Guarded indexed calls; numeric reads and writes with the original call and collection checks |
| Extended / Game spectral norm | `Au` and `Atu` PC 15→6 | Verified identity for `A`, then numeric array loads and ordered accumulation |
| Extended / Game N-body | `advance` PC 64→7 | Aliased boxed arrays, calls, and stores across a longer region |
| Idiomatic N-body | Boot `assoc` PC 25→13; previous 50K-step run identifies `reduce` plus closures | Traversal and closure call targets; preserve effects and original resume points |
| Extended / Game fannkuch | `count-flips` PC 22→14 | Two changing indices and ordered indexed swaps |
| Extended LRU | `main` PC 43→24 | Guarded LCG and LRU call targets, remainder, and mutable table/list operations |
| Extended SHA-256 / OpenSimplex | `process-block` PC 142→80; `pass-total` PC 19→10 | Bitwise and rotate work with calls; guarded noise calls |
| Tree, coroutine, and JSON benchmarks | `main` PC 46→38 (binary trees), `check` PC 12→1 (Merkle), `main` PC 21→11 (coro sieve), `skip-ws` PC 11→1 (JSON) | Allocation/calls, fiber resume, and string or buffer reads |
| Game FASTA, reverse complement, k-nucleotide, regex-redux | `emit-repeat` PC 19→10, `emit-reverse-complement` PC 21→3, `count-specific` PC 16→6, `count-patterns` PC 17→2 | Calls, table and iterator state, buffer I/O, regex matching |

The primary matrix-multiply micro uses `linalg`, not the explicit `matmul!`
loop. The new fill coverage makes no claim about the active linalg kernel.

## Local cost screen

AI-run, nine rotated blocks on an Apple M2 Pro. These are busy-host diagnostics.
The instruction and RSS columns are medians of paired candidate/pilot changes.
Process counters include startup and the harness's validation and warm-up.

| Workload | Timing scope | Loop off, ms | Pi-sum pilot, ms | Candidate, ms | Retired instructions vs pilot | Peak RSS vs pilot |
|---|---|---:|---:|---:|---:|---:|
| Micro Mandelbrot | Warm grid | 0.362 | 0.373 | 0.096 | −45.38% | 0.00% |
| Explicit 32×32 `matmul!` | Warm call | 1.045 | 1.177 | 1.128 | −3.36% | −0.61% |
| Game Mandelbrot, size 1000 | Whole process | 610 | 650 | 200 | −71.43% | −0.69% |
| Extended nsieve, size 7 | Whole process | 90 | 120 | 50 | −56.69% | −1.05% |

Before the opcode filter, repeated refusals at `matmul!`'s indexed inner
loop added 34.24% process instructions relative to the pilot. Rejecting
unsupported words before the cache lookup removed that regression. The
warm matrix call is still 7.95% slower than the loop-off arm in this screen:
the short fill is covered, but the much busier indexed inner loop continues
through VM dispatch and pays the opt-in backedge checks. Warm timings and
whole-process instruction totals use different denominators.

Separate reporting runs measured encoding and executable-page publication at
0.035 ms for the Game Mandelbrot plan, 0.007 ms for the nsieve plan, and
0.042 ms total for the three plans used by the micro suite.

## Reproduce

```sh
make -j6 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 \
  test-direct-jit test-direct-jit-loop test-direct-jit-counted test-direct-jit-regions </dev/null
python3 -B bench/micro/desktop-jit/loop-census.py \
  --out build/fresh-loop-census </dev/null
```

The census writes the original PCs, sampled edge counts and loop opcodes as TSV
plus a JSON summary. The source checks include exact Mandelbrot PBM bytes and
nsieve reference output, and confirms a breakpoint at the original Mandelbrot
escape jump after warming the cache. The AI-authored C oracle checks the whole frame,
including slots inherited from a prior iteration, forced quantum expiry and
interrupts, magnitude and growth refusal, and changed-code recompilation.

For the before/after measurement, build `fc72fc5a4` from a clean `git archive`
using the same Make options. Pass its launcher to the test runner:

```sh
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit-regions \
  ARGS='--pairs 9 --out build/fresh-region-pairs --base /path/to/fc72fc5a4/build/bender' </dev/null
```

The three arms are the current binary with the loop opt-in off, the previous
pilot with it enabled, and the current binary with it enabled. The runner
rotates the order, checks outputs, and records warm milliseconds separately
from whole-process time, retired instructions, and peak RSS. Warm samples are
milliseconds per call, averaged over eight calls inside each sample.

The raw census, nine-block receipts and verified implementation bundle are
retained in `~/Bender-Recovery/2026-12-17/hot-loop-wave2-f1faff3a1/`.

The standard `make TEST_JOBS=6 test` run with the loop opt-in passed.
The first run with `BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
BENDER_GC_VERIFY_OLD_HOLDERS=1` reached its 1,400-second limit during
`test-gc-gen-barrier`; 251 of the 252 script suites reported passes before
the cutoff. The ordinary run also passed the PID-directory suite, which
had not reported a result in the timed-out verified run.

## Independent review and corrections

The independent AI review held integration over three defects in the build
measured above. The counted emitter reused `D16` as scratch even when it
held a frame slot. Native overwrites also failed to publish `PUT`'s saved PC,
and their bound permitted the one index just above the VM's exclusive limit.
`ef017bec6` uses dedicated scratch register `D24`, restores the original
saved `PUT` PC after a successful fill, and refuses that index range before
borrowing data.

The follow-up review closed all three findings. The corrected build passed
the focused JIT suite, including the wider reduction, the original error PC
and the exclusive index refusal. The timings above are retained as pilot
history; the CPU language comparison uses the corrected build.

The corrected branch passed both full suites (252 script suites in each),
including `BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
BENDER_GC_VERIFY_OLD_HOLDERS=1`, plus 542 golden cases against `916268404`,
installed native AOT, and both PGO checks. All 504 Benchmarks Game launches
in the new [competitive comparison](../../bench/results/hot-loop-ef017bec6/README.md)
matched the output oracle, including warmups and load-flagged retries.

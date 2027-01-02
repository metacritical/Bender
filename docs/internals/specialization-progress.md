# Whole-program specialization: plan and progress

User-directed priorities, AI-authored implementation log by OpenAI GPT-6.3 Astra.
Base: `5b392edbd` on `perf/aot-backend`. Check items only after verification.
This tracks compiler work alongside the [frontend roadmap](wpo-future-expansions.md).
[Production defaults](wpo-build-profiles.md#testing-byte-and-string-specialization)
include guarded byte paths, temporary keys and [captured numeric calls](#guarded-closure-calls-and-integer-storage).
On macOS ARM64, production also requests ordered row pairs, retained
integer arrays and the two startup optimizations below.
The PEG and long-string hash changes also run in ordinary interpreter builds. See the [production measurements, controls and open gaps](application-measurements-15a83767d.md).

## Combined application check

On native ARM64 Linux or macOS with Python 3 and Clang, run the following
from a clean checkout. The macOS test needs `otool`, a linker supporting
delayed framework initialization and an ordinary non-ANE runtime.

```sh
make clean
make -j6 CC=clang NATIVE_EXECUTORS=1 build/bender build/libbender.a build/libbender-vm.a build/bender.h
build/bender -v
make CC=clang NATIVE_EXECUTORS=1 test-wpo-combined
```

On macOS ARM64 the [integration check](../../test/wpo-combined.py) runs
`--production --no-pgo --no-jit --no-incremental` without any environment
overrides for the C and direct selectors. Linux ARM64 requests the same
passes explicitly. Each name below takes the `BENDER_WPO_` prefix:

* `FOLD_DIFFERENCES`, `FOLD_ROWS`: exact polynomial divisors and independent ordered rows.
* `I32_EXACT`, `I32_ENTRY`, `I32_FORWARD`, `I32_RETAIN`, `I32_BOUNDS`:
  checked integer writes, caller reuse and index propagation.
* `I32_PACKED_BANKS`, `I32_ROTATION_TRACES`, `I32_LOOKAHEAD`:
  packed storage, composed rotations and independent writer pairs.
* `CLOSED_IMAGE`, `DELAY_FRAMEWORKS`: independent startup choices. Both
  require `--no-jit`. Framework deferral is specific to macOS ARM64.

Set a switch to `0` to disable it. The control sets all twelve to `0`
while keeping the other production passes; a separate `--no-wpo` build
must override even explicit requests. The test checks emitted code and
compares standard output with the VM under ordinary execution, timeslicing
with native refill disabled, forced deoptimization and heap/GC verification.
`BENDER_TIMESLICE=1` enables scheduling; the poll budget is set at compile
time. The ABI test checks the private enclosing loop's unroll directive
separately from fixed-count packed writers. The help inventory includes
link options read by the boot driver. The combined test covers both
backend selectors and `--no-wpo`. Selecting `direct` permits C and VM
fallback; this test makes no claim about machine-code entry. Grouped
dependent reversals and adjacent products remain disabled. The test
records no timings. AI-authored by OpenAI GPT-6.3 Astra.

## Experimental unsigned helper loops

`BENDER_WPO_HELPER_U32=1` enables [bounded integer loops](../../tools/native-helper-u32.ben)
in call-free native helpers on ARM64 Clang with 64-bit NaN boxing. The
pass is off by default. It accepts a positive constant increment and
one common exit, including early exits. The induction proof starts with
only parameters and the counter at the header and again at the exit.
It checks every arithmetic result, positive remainder divisor and
terminal increment. Bounds can come from comparisons of the counter
or its square in either operand position. There are two trials:

| Maximum input | Counter ceiling | Example |
|---:|---:|---|
| 2,147,483,647 | 65,535 | `i * i <= n` with a square on exit |
| 4,194,176 | 4,194,303 | `i < n` with an early remainder test |

The original call gate checks identity, stack and observers. The wrapper
requires FPCR zero, exact nonnegative integer arguments (excluding negative
zero), a live suspension flag and room for the largest possible debit.
Each taken backedge reads that flag. A completed loop charges
`(final - initial) / step` backedges in addition to the caller's poll.
An interrupt leaves both output and debit unchanged for VM recovery.
Guard failures use the scalar helper. Checked machine runs, telemetry,
retirement observers, commit probes and `--no-wpo` exclude this path.
Define `BENDER_HELPER_U32_SCALAR` when compiling the generated C to
isolate the original helper.

After the clean build above, with Python 3 and Clang's ASan/UBSan:

```sh
build/bender --no-jit test/suite-wpo-helper-u32.ben
make CC=clang NATIVE_EXECUTORS=1 test-wpo-helper-u32 test-native-helper test-native-int-ops
```

The [linked test](../../test/wpo-helper-u32.py) compares VM bits, poll
charges, injected interruptions, sticky flags and scalar misses. It
also checks suspended caller slots, GC and resume. The implementation
and tests are AI-authored by OpenAI GPT-6.3 Astra.

## Experimental buffer strides and byte searches

`BENDER_WPO_BYTE_STRIDES=1` requests two independent transformations
in the [byte-strip emitter](../../tools/native-loop-strip-strides.ben).
Both are off by default and require little-endian ARM64 Clang with NEON.
The first handles loops of the form `while j < n: buf[j] = literal;
j += step`. The step must be a positive integer. The second tests
16 consecutive bytes at a time, skipping only visits that miss a literal
equality and proceed straight to the unit increment. Each match runs
the original arm. No bytes survive in a cache across mutations.

The receiver must be an invariant, internally backed buffer. The bound
must fit its live length. Bit tests accept exact nonnegative signed
32-bit keys, including either zero. The normal strip checks the floating
point mode and stack. Each batched visit pays one backedge poll plus
one for a `call1` read (`get` and `in` pay only the backedge). Batches
fit the existing reservation and leave a scalar visit to restore scratch
slots before any interruption or exit. Unsupported shapes, failed guards,
telemetry, retirement observers and commit probes keep scalar execution.
`BENDER_BYTE_STRIDES_NO_FILL`, `BENDER_BYTE_STRIDES_NO_SCAN` and
`BENDER_BYTE_STRIDES_SCALAR` are compile-time controls for generated C.

After the clean native build above, use Python 3 and Clang with ASan/UBSan:

```sh
build/bender --no-jit test/suite-wpo-byte-strides.ben
make CC=clang NATIVE_EXECUTORS=1 test-wpo-byte-strides test-wpo-byte-path
```

The [linked check](../../test/wpo-byte-strides.py) uses separately
emitted scalar functions as the reference at individual poll budgets.
It compares exit PCs, remaining polls, frame bits, FPSR and buffer
contents, then checks suspended frames, collection and resume against
the VM. AI-authored by OpenAI GPT-6.3 Astra.

## Debugger-visible numeric and boolean joins

In an ordinary scalar loop nest, an inner comparison can reuse the
slot that held an outer numeric literal. No subsequent instruction need
read that slot before overwriting it, but a suspended fiber exposes it
to `debug/stack`. The unboxed strip now preserves the last value on
either arm, seeding from the original frame for zero trips. The linked
`make CC=clang NATIVE_EXECUTORS=1 test-wpo-byte-path` check on ARM64
includes the two types, zero visits, arrays and buffers, suspension,
collection and resume. AI-authored by OpenAI GPT-6.3 Astra.

## Experimental integer children of recursive calls

`BENDER_WPO_RECURSIVE_I32=1` asks the ARM64 Clang C emitter to run pure
numeric subtrees with checked signed integers. This requires the usual
resumable native recursive executor, `BENDER_WPO_RECURSIVE=1`, and default
FP mode. It is off by default. The [planner](../../tools/native-recursive-i32.ben)
accepts 1–4 parameters, 2–4 self-calls, at most 40 instructions and at
most 12 slots. One branch returns a parameter. The other uses only
integer literals, moves, addition, subtraction and self-calls, ending
with a return or a jump back to the comparison. A child known to take
the first branch returns its argument directly after its incoming poll.
There is no result cache.

The real root polls and commits the call PC first. Integer-bit tests
admit exact arguments of magnitude below 2³¹, excluding negative zero.
Every nested call and tail jump still reads the interrupt flag. A trial
reserves the exact fixed poll charge of each taken recursive arm, uses
at most 64 frames within the ordinary capacity and maxstack limits, and
must leave a positive balance from at most 2²² polls. It only commits
the result and debit together. Overflow, insufficient room or a pending
interrupt discards the trial. The existing executor then starts the
child with its original arguments and count, so the incoming call is
charged once. Observers and telemetry keep the original implementation.

After the clean build above, on native ARM64 with Clang, ASan/UBSan and
Python 3, run `build/bender --no-jit test/suite-wpo-recursive-i32.ben`
and `make CC=clang NATIVE_EXECUTORS=1 test-wpo-recursive-i32`. The
[linked check](../../test/wpo-recursive-i32.py) compares emitted
instructions, parked PCs and slots after GC, overflow, signed zero,
resume and cancellation with the VM. Its C probe compares the number
of polls and injects refusals at individual poll positions. AI-authored
by OpenAI GPT-6.3 Astra.

## Private array return and floating-point guards

A result that the caller discards can still be visible through `debug/stack`.
Private array calls now require a single return of an unchanged parameter
holding a captured array. The caller saves that handle after a successful
call and publishes the last write on each exit, including paths that skip
the call. A computed return takes the ordinary path. Private array entry
also declines NaN elements before copying any results back: swapping two
operands can change which NaN payload survives an addition or multiplication.
Run `build/bender --no-jit test/suite-wpo-call-abi.ben` from the clean build
above for the planner and suspended-frame checks.

## Experimental private array pairs

`BENDER_WPO_ARRAY_PAIRS=1` requests two-lane arithmetic in the generated
C private array helper on ARM64 Clang. It requires `BENDER_WPO_CALL_ABI=1`.
The [proof](../../tools/native-array-pairs.ben) enumerates an initial
two-level nest with literal bounds up to eight, an inner start at a
positive offset from the outer index and 2–16 visits in even pairs. It
limits expansion to 1,024 weighted instruction positions. A read of a
writable array must feed a single addition or subtraction stored back to
the same cell. The other operands come from read-only arrays or numeric
parameters. A shared endpoint keeps both updates in scalar source order.
The call must be the only site in its strip, with captured arguments and
finite scalar inputs. The optional following loop defines its own
temporaries and uses only counted control flow, array accesses and basic
arithmetic. With FPCR zero, any newly invalid operation in the private
copy produces the default NaN.

The normal entry checks, entire-call poll reservation and scalar suffix
remain in place. The paired portion debits every original array read, math
call and loop latch. The scalar control is `BENDER_WPO_ARRAY_PAIRS=0`;
telemetry, retirement observers and unsupported hosts also retain the
scalar implementation. The option is off by default.

On native macOS or Linux ARM64 with Clang, ASan/UBSan and Python 3, use
the clean build above, then run `build/bender --no-jit test/suite-wpo-array-pairs.ben`
and `make CC=clang NATIVE_EXECUTORS=1 test-wpo-array-pairs`. The
[linked check](../../test/wpo-array-pairs.py) compares array contents,
poll counts, floating-point status, VM output, alias and NaN refusal,
and suspended slots after GC. AI-authored by OpenAI GPT-6.3 Astra.

## Measurement checkpoint: a319892a9

The clean Apple M2 Pro build passed 189,345 checks in 504 reports with
zero skips (527 suite logs and 48 examples). To reproduce, use the
[native build and regression commands](#poll-bounded-loop-optimizations-after-cac965a0c)
and `make CC=clang NATIVE_EXECUTORS=1 test-wpo-retain-i32 test-io-batches
test-install-aot`. The linked reversal test compared 344,115 cases in
each mode. It took the packed path 1,816 times and zero times with the
scalar control. The retained caller and smaller image registry are
opt-in. The production reverse-complement binary contains the two-byte
search and four-register `TBX` translation; both Bender builds include
the regular-file read change.

These AI-authored measurements by OpenAI GPT-6.3 Astra under Pankaj
Doharey's direction use one worker, Apple Clang 21 and Rust 1.100.1.
Each cell gives main / held-out median milliseconds for fresh processes,
including startup, I/O and exit. Each program had an isolated cache and
one main-input training run. Six accepted feedback. Both Bender builds
used `--production --backend c --shared-pgo --no-jit --no-incremental`.
The control disabled the eight compiler passes listed below. Each
configuration ran once to warm up and ten times in balanced order per
input. All 990 output checksums matched. The timings stand separately
from earlier revisions and the [historical comparisons](../benchmarks.md).

| Program | Input | Control | Bender | Rust | Clang -O2 | Clang -O3 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| FASTA | 700000 / 360001 | 131.116 / 74.032 | 67.697 / 41.951 | 103.743 / 56.746¹ | 89.664 / 49.378 | 90.205 / 49.324 |
| Binary trees | 16 / 15 | 172.961 / 92.824 | 174.813 / 93.485 | 293.792 / 129.276 | 256.281 / 113.229 | 254.161 / 112.001 |
| Mandelbrot | 1600 / 1200 | 189.923 / 114.050 | 117.424 / 73.631 | 178.423 / 103.816 | 181.525 / 105.952 | 181.785 / 106.096 |
| Reverse complement | FASTA 400000 / 240001 | 40.369 / 30.832 | 22.591 / 18.809 | 17.894 / 14.343 | 153.105 / 94.463 | 152.000 / 94.766 |
| k-nucleotide | FASTA 400000 / 240001 | 592.156 / 390.346 | 503.116 / 338.586 | 244.751 / 157.354¹ | 219.084 / 137.398¹ | 219.048 / 137.039¹ |
| regex-redux | FASTA 400000 / 240001 | 61.930 / 44.233 | 59.965 / 44.539 | 326.115 / 199.353¹ | 1451.773 / 872.141¹ | 1451.289 / 870.536¹ |
| N-body | 5000000 / 3000000 | 272.314 / 168.015 | 204.953 / 128.632 | 211.345 / 130.392 | 260.750 / 159.798 | 260.717 / 159.772 |
| Spectral norm | 5500 / 3600 | 1260.725 / 550.038 | 1212.826 / 529.708 | 1196.701 / 514.203 | 1200.991 / 521.206 | 1202.697 / 520.592 |
| Fannkuch | 10 / 9 | 404.338 / 50.322 | 405.859 / 49.810 | 193.557 / 24.631¹ | 183.241 / 24.131 | 182.934 / 24.737 |

¹ Algorithm variants excluded at both sizes. Clang `-O3` is a separate
control. Bender led on three of five comparable Rust programs and five
of seven Clang `-O2` programs at each size. Geometric mean times fell
13.44% / 7.33% against Rust and 29.52% / 22.77% against Clang `-O2`.
Against the nine Bender controls they fell 21.91% / 19.42%. The control
sets `BENDER_WPO_` followed by each of `PRIVATE_UNROLL`, `ORDERED_FOLDS`,
`PRIVATE_SQUARES`, `BYTE_SPANS`, `MOVE_CYCLES`, `STATE_FIRST_MATCH`,
`PRIVATE_PAIRS` and `SLICE_BATCH` to `0`.

**Independent comparison with alternative Rust programs.** The original
implementations ran again alongside the alternatives and Bender. All
312 launches passed, including warmups. The final column counts paired
wins against the alternatives over twelve rounds at each size. The
regex engines still differ.

| Program | Bender | Original Rust | Alternative Rust | Wins |
| --- | ---: | ---: | ---: | ---: |
| FASTA | 67.063 / 41.446 | 103.050 / 56.823 | 94.476 / 51.205 | 12 / 12 |
| k-nucleotide | 510.519 / 334.878 | 247.147 / 157.565 | 660.812 / 404.992 | 12 / 12 |
| regex-redux | 59.275 / 43.566 | 323.237 / 198.952 | 68.328 / 44.997 | 12 / 11 |
| Fannkuch | 405.319 / 49.370 | 193.326 / 23.773 | 162.329 / 21.240 | 0 / 0 |

Remaining gaps: measure startup and byte copying in reverse complement,
test exact denominator recurrences in spectral norm and reduce repeated
array conversions and scheduler checks in Fannkuch. Each change needs
independent controls and exact recovery tests before adoption.

## Measurement checkpoint: 22ec26523

The [short PEG scanner](peg-scan.md) passed 1,536 differential checks.
The clean native Clang build passed 189,139 checks across 503 reports,
526 suite logs and 48 examples, with zero skips. The integrated checkout
also passed the scanner, PEG, bulk string and string hash suites with GC
and heap verification. The implementation, tests and measurements are
AI-authored by OpenAI GPT-6.3 Astra under Pankaj Doharey's direction.

The application runs used one worker on an Apple M2 Pro. Each sample
includes process startup, input, output and exit. Medians below are in
milliseconds; lower is faster. All input and output digests were checked.
The Bender build used `--production --backend c --no-jit --shared-pgo
--no-incremental`. Six of nine applications accepted feedback. Run the
[scanner checks](peg-scan.md#verification) and the clean native build and
regression commands below before repeating a comparison.

**Five-way session.** Ten balanced rounds per input plus warmups gave
990 launches. On the five comparable Rust programs, Bender's geometric
mean was 164.372 vs 189.840 ms on the main inputs and 97.622 vs 104.512 ms
on held-out inputs. Bender led on binary trees, Mandelbrot and N-body.
Reverse complement (24.270 vs 18.959; 19.860 vs 14.212) and spectral norm
(1,211.973 vs 1,194.371; 528.019 vs 511.902) still trailed. On seven
comparable Clang `-O2` programs Bender led in five at each size. Clang
`-O3` was a separate control. The original Rust variants for the four
programs below and both Clang variants for k-nucleotide and regex-redux
are excluded from those comparisons.

**Separate Rust comparison.** The original Rust programs, alternatives
with the same work as Bender, and Bender ran in twelve balanced rounds
plus warmups (312 launches). The regex engines differ. Wins count paired
rounds against the alternative at each size.

| Program | Main / held-out input | Bender | Alternative Rust | Wins |
| --- | --- | ---: | ---: | ---: |
| FASTA | 700000 / 360001 | 68.054 / 41.918 | 93.710 / 51.893 | 12 / 12 |
| k-nucleotide | FASTA 400000 / 240001 | 508.152 / 335.012 | 659.623 / 402.359 | 12 / 12 |
| regex-redux | FASTA 400000 / 240001 | 59.682 / 42.574 | 67.916 / 45.205 | 12 / 11 |
| Fannkuch | 10 / 9 | 400.403 / 50.492 | 161.004 / 21.059 | 0 / 0 |

**Attribution.** All 18 generated native C units matched `01a688d1f`
byte for byte. Both the compiler control and production executable link
the new PEG runtime. An independent runtime experiment on a modified
`32060e491` amalgamation compared the preceding filter (68.068 / 45.703)
with the full prototype (53.037 / 37.099) and the scalar build
(91.089 / 59.114). The prototype beat the preceding filter in all twelve
rounds at both sizes. Keep these diagnostic timings separate from the
clean application sessions.

Further work: measure startup and byte processing separately, retain
exact recovery through integer array operations, and reduce loop overhead
in ordered products while preserving binary64 division and summation order.
Geometric means alone do not establish parity on every program.

## Phase 1 — P0: shared inference and representation

- [x] Locate the semantic SSA solver (`early-inter-flow.ben`, `early-inter-worklist.ben`)
  and separate it from the native ABI inference in `callgraph-inference.ben`.
- [x] Propagate nonnegative bitmask bounds across calls with merged numeric inputs.
- [x] Carry guarded signed bitwise operands and results through closed private calls in C.
- [x] Guard lexical integer constants against live closure cells and propagate them through a numeric leaf.
- [x] Stage a numeric call and indexed consumer together; test invalidation, rebinding and rollback.
- [ ] Extend interprocedural facts further; test recursion, mixed callers, unknown edges and budgets.
- [ ] Carry unboxed arguments, results and captures through more general call graphs.
- [ ] Specialize by argument types with bounded variants and a generic fallback.

## Phase 2 — P0: arrays and loops

- [x] Retain proven full integer writes when selecting shared storage.
- [x] Check byte sources and recover from a partial append loop at the original PC.
- [x] Retain signed integer storage across bounded full writes with alias guards and exact publication.
- [x] Check induction bounds for two moving endpoints and forward exact indices in retained callers.
- [ ] Infer homogeneous element types, tracking mutation and aliases.
- [ ] Extend induction and range proofs to shared backend plans; retain zero-trip behavior.
- [ ] Compare Fannkuch, spectral norm and matrix loops against VM output and optimized assembly.

## Phase 3 — P1: allocation and calls

- [x] Check fixed-width PEG scans and the long-string hash against independent results.
- [x] Borrow slice bytes on plain-table hits and publish the last slice for frame inspection.
- [x] Batch calls along a proven scalar route, preserving poll costs and the last saved call PC.
- [ ] Share constant-divisor lowering across code generators. Retain exact binary64 division.
- [ ] Extend escape and alias summaries through calls and mutable captures.
- [ ] Scalar-replace eligible tuples, records and closures; preserve identity and GC roots.
- [ ] Cost inlining using body size, loops and register pressure.
- [ ] Evaluate pure constant calls under a budget, preserving exceptions and binary64 behavior.
- [ ] Specialize hash and string operations; verify mutation and equality semantics.

## Phase 4 — P2: profitability and backend verification

- [ ] Expose safe vectorization opportunities; preserve rounding and alias constraints.
- [ ] Use profile feedback to rank proven candidates. Measure misses, code size and compile time.
- [x] Compare generated C, direct AOT and JIT separately, checking actual entry and fallback.
- [ ] Extend direct admission to profitable hot paths and verify joint JIT and WPO execution.

## Verification and log

Keep proofs shared and target lowering separate. Preserve suspension, poll positions,
deoptimization and exact VM results. Before performance changes capture bytecode
and optimized SBCL assembly. Use clean, version-checked builds, focused regressions,
full tests, then matched repeated timings with checksums. Keep raw captures private.
Record failures and regressions before considering default changes.

2027-01-01: Started Phase 1. The existing solver already propagates facts through
known fixed-arity calls and widens escaping parameters. Inspect transfer functions next.

2027-01-01: `084009a46` extends `early-facts.ben` for `band` with a proven
nonnegative integer constant on either side. Bounds describe normal returns only.
The existing finite grid rounds 255 outward to 256; no change to throw behavior.
Clean `NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1` build reported `1.0.0-084009a46`.
`BENDER_NO_PROFILE=1 build/bender test/suite-wpo-inter-flow.ben`: 143/143 passed,
including reversed graph order, two callers, forwarding, zero and negative masks.
Full `make test` passed with the same flags and `BENDER_NO_PROFILE=1`.
The GC barrier test caught the deliberately broken `NO_OVERFLOW_MAJOR` mutant
as expected. No timing or native entry claim.

2027-01-01: Recorded clean `bf45af2d5` bytecode and optimized SBCL ARM64
listings for all nine Game sources and three vector variants. Six balanced
baseline rounds checked every output. Six Bender builds accepted shared
training; the three stdin programs used static ranking. An initial profile
reuse experiment changed options and was rejected; retraining isolated
the full-writer regression with `GLOBAL_ARRAYS`. Keep one compiler
configuration across programs and separate source variants.

2027-01-01: `83dce8025` adds [explicit byte operations](string-bulk.md)
with separate workload variants. `93079528d` adds [PEG scanning](peg-scan.md)
for existing calls. The shared array selection now retains the existing
full-writer optimization only after checking both representations.
Initial shared-array suite: 215/215 after correcting the fixture to return
an ordinary array read instead of a tail call. Clean qualification pending.

2027-01-01: `137c85009` retains integer full writes in the shared planner.
`2af8b86da` carries [signed bitwise values](bitwise-inference.md) across
guarded private calls in the optional C machine path. `GLOBAL_ARRAYS=1`
also lets the strip planner consider a captured result of a local sequence
factory. A final symbol bound directly to a sequence constructor is only
a hint. Live receiver, element, index, capacity and poll guards still apply.
In the reverse-complement listing this admits PCs 3–22. The outer input
loop still has multiple latches and calls outside this strip.

2027-01-01: `64b7c8502` clean native build: bulk strings 35/35, PEG
748/748, shared arrays 215/215, bitwise 86/86 (99/99 with native entry
and again under forced deoptimization), interprocedural flow 143/143,
full writes 53/53. Six balanced rounds of baseline and current C AOT
checked 108 timed outputs. Regex-redux, reverse complement and Fannkuch
improved. K-nucleotide took 2.2% longer, binary trees 1.4% longer.
The separate variant run used three different sources. `876e357eb`
limits mask storage across callbacks and adds collection while suspended.

2027-01-01: Phase 2, guarded byte reads and partial loops. With
`BENDER_WPO_GLOBAL_ARRAYS=1 BENDER_WPO_CALL_ABI=1`, a byte append loop
with one invariant frame receiver can propagate `[0,255]` from a checked
byte source. The shadow is written only after the read poll. Aliased
source and destination buffers take the boxed path. A refused multi-latch
nest can also keep a separate append arm native, leaving the other arm
before its first instruction. The planner checks the branch, original
liveness, predecessor sets and a 128-PC limit. It never changes bytecode.
Recovery restores the cursor and live values, and resumes at the original
PC. Other calls, mutable receiver slots and nested loops on the retained
path exclude this attempt. The first fixture printed array addresses;
it now serializes the event values. Exploratory linked checks passed.
On macOS/Linux ARM64 with Clang/GCC and native executors, run
`make NATIVE_EXECUTORS=1 test-wpo-byte-path` after a matching clean build.

2027-01-01: `022c7013b` implements partial loops. `56550dbe1` exposes
independent lanes in the [long string hash](string-hash-blocks.md).
Clean native build: hash 57/57, PEG 751/751, factory 5/5. Native Game
oracles passed for reverse complement, regex-redux and k-nucleotide,
including 1,182,908 table buckets. `test-wpo-byte-path` requires a
build without `DIRECT_JIT_LOOPS=1`; the first attempt hit that build
mode check. Two partial timing attempts had stale training profiles
while compiler files changed. Neither supplies an aggregate.

2027-01-01: Phase 3, [temporary keys](slice-hit.md). `46b8a4265`
checks both call sites and the sole SSA use. The clean ordinary native
build passed the 12 planner tests, byte-path entry, build profiles,
captured state and native strip calls. The first linked slice test
reported zero commits. The light-frame permission word had not yet
been refreshed by the boxed executor. `48f48c0af` checks its live
inputs; the isolated probe now reports 47,999 updates in each direction.
The benchmark runner opts into `BENDER_WPO_SLICE_HIT=1` for every source.

Independent review prompted additional guards. Keep nested helper PC
spaces separate, reject captured arguments to frame-only byte appends
and decline ordinary receiver reads alongside private array copies.
The linked byte test now counts actual byte loads and omitted-arm
exits separately, observes the length after aliased appends, and checks
an invalid lookup element after successful appends.

2027-01-01: `420854f9d` guards mixed receiver plans and nested calls.
Array bounds elimination now requires the comparison to dominate the
access and intersects checked indices across every predecessor and
backedge. A nonnegative initializer must also dominate when the index
has no incoming range proof. Five new checks exposed the old lexical
alias tracking; `test/suite-wpo-strip-receivers.ben` now passes 17/17.

2027-01-01: `894cfae39` checks index proofs at joins. Clean native
`b7e780552` passed 12 focused suites, byte paths, table calls, build
profiles, captured state, strip calls, array writes and benchmark runner
tests. The two nine-program panels at this revision are diagnostic only:
a later review identified a debugger-visible slot mismatch. A new
linked regression reproduced it after 11 updates, when `debug/stack`
reported nil instead of the last string. The revised [slice path](slice-hit.md)
materializes the last string and elides only intermediate strings inside
a bounded run with no observable exit. The planner checks passed 21/21
and the isolated linked regression passed after the fix.

2027-01-01: `55e7642e9` restored the last slice and bounded consecutive
hits. Another review found a refusal that raised `FE_INEXACT` for a
fractional end after an invalid start. A direct runtime probe confirmed
the extra flag. The new index guard uses integer bits and the direct C
test checks five refusals with `FE_DIVBYZERO` already set. A separate
UBSan differential experiment checked 528,384 inputs. Timings before
this correction remain diagnostic.

2027-01-01: `55e7642e9` passed the 12 focused suites, linked table
and byte-path tests, and all checksums in both diagnostic panels.
`aa34055e1` addresses speculative FP status. Also aligned the two
internal native profiling declarations with their exported definitions.
Clang targeting Windows rejected the earlier declarations with
`-Werror` and accepted the corrected declarations for x86, x64 and
ARM64. This was a declaration check; MSVC CI is still needed.

2027-01-01: **`d07206b64`, macOS ARM64, Apple Clang 21.** Clean native
build and `make NATIVE_EXECUTORS=1 test` passed. The first isolated
call-ABI run lacked a parent cache directory. Creating it and rerunning
all 12 focused suites passed. The signed private-call checks passed 99/99
both with native execution and with forced deoptimization. The invalid
slice probe preserved the original FP status. The linked byte/table tests,
state, strip calls, length writes, build profiles, benchmark runner,
Make install and isolated Meson install all passed. Native Game checks
covered FASTA, reverse complement, regex-redux, k-nucleotide and Fannkuch.

The nine unchanged Game programs passed both timing panels and a second
set of input sizes without retraining. Six builds accepted shared feedback;
three stdin programs used static ranking. The two-switch experiment in
[build profiles](wpo-build-profiles.md#testing-byte-and-string-specialization)
reproduced the main improvements in reverse complement and k-nucleotide.
The full preset also improved regex-redux and Fannkuch over `bf45af2d5`.
FASTA, binary trees, Mandelbrot and N-body had slightly higher medians
in the baseline comparison. Keep the three separate source variants
out of the original-source result.

In the four-way Clang, optimized SBCL, generated C and direct-mode
comparison, all 144 timed checks and nine full-size VM checks passed.
Separate debugger runs reached 28 of 30 listed C executors per mode.
Only Mandelbrot emitted an ARM64 body. It received zero breakpoint hits;
the generated C outer loop at PC 31 ran in both modes. There is no evidence
of a direct-code speedup here. In FASTA both calls inside the random loop
still have 5,600,000 observations at input 700000. The generated executor
checks a captured divisor; the optimized SBCL loop has a constant
divisor. Investigate guarded capture propagation and call costs together.

The [instrumented replay](../../bench/bytecode-coverage/README.md)
observed 90/90 mnemonics in 50 workloads with zero dropped events.
Five matched SBCL pairs provided named witnesses for all 90. The nine
Game listings alone contained 56. Numeric frontend v1 still supports
five encodings; its suite passed 298/298 with and without `--no-jit`.
These are separate coverage measures.

The separate clean loop-JIT build passed the Stage 1 JIT checks and
`test-direct-jit-loop`. The six-mode experiment verified 360 launches
across ten workload/layout combinations. Of these, 144 lacked the
requested execution evidence and remain diagnostic, including every
joint WPO/PGO/JIT row. Reproduce on macOS ARM64 with Clang and Rosetta
from a clean checkout, using a fresh external directory:

```sh
out=$(mktemp -d "${TMPDIR:-/tmp}/bender-specialization.XXXXXXXX")
python3 -B test/wpo-stage1-clean.py --jit --out "$out/check"
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit-loop
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 bench-wpo-jit-modes ARGS="--out $out/modes"
python3 -B bench/wpo_jit_report.py "$out/modes/results.json" "$out/jit.csv"
```

2027-01-01: integrated through `a078f02a3`. The clean integrated build
passed the focused checks, both documented examples and all nine original
programs with full inputs and small forced fallback cases.

At Pankaj Doharey's direction, promote `GLOBAL_ARRAYS` and `SLICE_HIT`
to production WPO. The release profile, plain VM and JIT policy are
unchanged. `test-build-profiles` checks emitted paths, independent
opt-outs, the parent table switch, VM recovery and both backend selectors
on supported hosts. The clean `6e4f3ae9e` native build passed all 12
focused suites, build profiles, shared arrays, byte paths, both table
tests, length writes and Make installation. Keep unsupported combinations
unscored.

The preceding integration exposed three portability failures in CI.
Keep GNU recursion helpers behind the public header's compiler guard;
unsupported builds decline native recursion. Match the lane test callback
to `BenderCFunction`. Forward `QEMU_LD_PREFIX` to profile accumulation
so the ARM32 multiseed suite can start the child CPU emulator with the
same loader as the training run. These changes require verification in
the Windows, s390x and ARM32 CI jobs.

2027-01-01: The suspended-frame probe on `f913b9150` showed `nil` for
the preceding byte append's callee where the interpreter retained the
C function. The six-arm timings at that revision are diagnostic. On
append strips, keep a boxed value for each slot that can be dead at a
join. Initialize from the frame; record loads and the returned buffer
only after a successful call, in bytecode order. A skipped append leaves
the previous value alone. The frame is published on normal exits,
omitted arms, guard refusals and polling boundaries. The linked
`test-wpo-byte-path` check compares all slots at suspension with and
without a preceding append, and requires native entry in both inspectors.
Run `make NATIVE_EXECUTORS=1 test-wpo-byte-path` on ARM64.

2027-01-01: production verification at `f8c92af76` (Apple M2 Pro,
macOS ARM64, Clang). The clean native-executor build passed `make test`:
188,050 checks, zero skipped, 517 suite logs and 48 examples. Of those
suite logs, 493 report individual check counts. The linked byte-path
probe passed after `0529634ef`. The ZIP fixture now keeps its literal
entry names across host platforms. Both Make and Meson installations
passed the installed AOT checks. The separate call-profile build passed
lane ownership, and the loop-JIT build passed direct-loop and lane
teardown checks. Windows, emulated Linux and Wine still need CI results.

All 324 full-input comparisons in the six-configuration production run
matched their output checks. Across nine programs the geometric mean
of the six-run medians was 266.79 ms with static ranking and 266.86 ms
with shared feedback requested. Three stdin workloads declined training.
Keep generated C as the recommendation. The small timing difference
does not establish a general advantage for either ranking policy.

The separate loop-JIT build matched all 756 outputs (21 configurations,
nine programs, four rounds). Only 45 of 189 cells had all requested
execution evidence. Require retired native work, taken profile-guided
branches and JIT entry for the corresponding claims. No joint native/JIT
probe recorded JIT entry. The linked direct Mandelbrot body had zero
breakpoint hits. Preserve the other 144 cells for diagnosis only.

Reproduce the local production gates with a clean checkout on a native
ARM64 host. Run each command separately, preserving logs before cleaning:

```sh
export BENDER_NO_PROFILE=1
make clean
make CC=clang NATIVE_EXECUTORS=1 build/bender build/libbender.a build/libbender-vm.a build/bender.h
build/bender -v
make CC=clang NATIVE_EXECUTORS=1 test-build-profiles test-wpo-byte-path test-wpo-shared-arrays
make CC=clang NATIVE_EXECUTORS=1 test-wpo-table-hit test-wpo-table-direct test-wpo-length-write test-wpo-state
make CC=clang NATIVE_EXECUTORS=1 test-install-aot test-full-bench
make CC=clang NATIVE_EXECUTORS=1 test
```

## Guarded closure calls and integer storage

2027-01-01: AI-authored by OpenAI GPT-6.3 Astra at Pankaj Doharey's
direction. Both backend selectors can use these generated C helpers.
The ARM64 instructions below came from Clang.

| Revision | Scope and decision |
|---|---|
| `848a6c459` | Use lexical initialization to suggest integer constants. Guard the live binary64 bits before substitution. |
| `26d0face0` | Inline a zero-argument numeric closure with one staged store, checked uint32 arithmetic and optional terminal division. |
| `cda30bb28` | Combine the producer with a read-only consumer after proving control flow and reaching definitions. Restore floating-point status on refusal. |
| `ef0f326eb` | Keep an unboxed input and two destination banks across full array writes. Publish the last complete bank on exit. Opt-in. |
| `0d7af28fa` | Stage a bounded sequence of calls and byte appends. Reserve all polls before publishing the cell, buffer, frame and saved PC. Preserve ordinary calls under telemetry. |
| `2450e8368` | Enable the five capture passes in production WPO. Keep release, VM and JIT policies unchanged. Test both selectors and each opt-out. |

Each switch takes the `BENDER_WPO_` prefix. Set `STATE_U32`,
`STATE_LITERALS`, `STATE_CALL`, `STATE_CHAIN`, `STATE_REPEAT` or `STATE_CARRY` to
`0` when building the application to disable that pass. For example,
`BENDER_WPO_STATE_LITERALS=0` keeps the live operands, while
`BENDER_WPO_STATE_CALL=0` disables both nested and repeated calls.
`--no-wpo` clears the requests. See [admission and recovery](../../bench/bytecode-coverage/README.md#captured-numeric-state).

### Reproducible measurements

Run the [call and array checks](../../bench/bytecode-coverage/README.md#measuring-call-and-array-transactions)
with a clean native-executor build. These are whole-process medians
in milliseconds on an Apple M2 Pro, macOS ARM64, Clang, `2450e8368`.
Each program used three generated C builds, production WPO, one worker,
no PGO, JIT or incremental reuse. The runner captured bytecode and
optimized SBCL assembly, checked forced fallback, discarded one warmup
per build and size, then ran all six orders with output verification.

| FASTA input | `STATE_U32=0` | Single pairs (`STATE_REPEAT=0`) | Production |
|---:|---:|---:|---:|
| 700000 | 778.62 | 387.32 | 150.45 |
| 360001 | 409.24 | 205.70 | 82.25 |

Production used 80.7% and 79.9% less time than the `STATE_U32=0` builds.
LLDB stopped at `msub` and `fdiv` inside the batch helper in the
measured executable. Clang lowered the constant remainder to a multiply,
shift and subtraction. The later binary64 division still executes.
At `2450e8368` the shared-feedback build still converted the boxed
cell to uint32 on each backedge. The next section on
[carried state](#carrying-an-integer-between-calls) measures that cost.

| Fannkuch input | Production | Retained storage | Retained storage + `I32_BOUNDS` |
|---:|---:|---:|---:|
| 10 | 375.08 | 421.27 | 336.49 |
| 9 | 43.85 | 50.11 | 41.25 |

LLDB reached the retained helper in both experimental builds.
The retained build took 12.3% and 14.3% more time than production.
It enables `I32_EXACT`, `I32_ENTRY`, `I32_FORWARD` and `I32_RETAIN`.
With bounds and index propagation the combination used 10.3% and
5.9% less time, winning all six rounds at each size. Keep these
switches opt-in pending broader checks of forwarding and profitability.
The benchmark-specific permutation executor was off.

The disassembly in `c-linked.log` includes the cold exits. With
`I32_BOUNDS`, the retained writer shrank from 608 to 584 bytes and its
caller helper from 5,212 to 5,104 bytes. The inner swap loop has 13
ARM64 instructions, including the latch limit and poll accounting.
The optimized SBCL listing has 20 instructions from `L3` through the
branch at `L4`, including two element checks. These counts cover only
the inner loop. They exclude the copy and rotation loops, entry and
recovery. The caller still boxes and decodes values across the rotation.

### Verification and remaining work

Clean `2450e8368`, macOS ARM64, Apple Clang 21, `NATIVE_EXECUTORS=1`:
`make test` passed with 188,171 checks, zero skipped and 48 examples.
496 of 520 suite logs reported individual check counts. The focused
checks, build profiles, byte paths, shared arrays, table calls, length
writes and benchmark runner passed. The first separate table-hit
invocation inherited the preceding benchmark's `ARGS` and stopped at
an existing output directory. The retry with isolated arguments passed,
as did all 37 table-report checks.

`test-wpo-state` checked all 139,968 generator states, closure
rebinding, invalidation, stack limits, suspension, late failure and
replay. At input 1000 the linked probe observed 8,000 pairs in 134
batches with ordinary execution, GC verification and time slicing.
Forced fallback, disabled continuations and disabled S1B each observed
zero batches. The array probe checked 5,040 permutations, alias refusals,
poll accounting, publication and the full-barrier fallback. Run the
production gates above plus `make CC=clang NATIVE_EXECUTORS=1 test-wpo-retain-i32`
and `make CC=clang NATIVE_EXECUTORS=1 test-callgraph-golden CALLGRAPH_GOLDEN_BASE=83223b6ba`.
All 542 golden comparisons were byte-identical.

`test-wpo-closure-parity`, `test-wpo-direct` and `test-wpo-loop-parity`
passed. The production closure fixture agreed with the interpreter
under both selectors, with normal execution, GC verification, forced
fallback and each of the two call guards disabled separately.
The historical arithmetic controls reached `fmul`, `udiv` and `msub`
in the separate generator for both selectors. All 160 source-comparison
outputs matched across ten configurations and 16 input sizes.
These were correctness checks only.

In a separate eight-program replay, six builds accepted shared
feedback. Reverse complement and k-nucleotide used static ranking.
Instrumented builds retired native work in every case. Marked branches
ran in FASTA, binary trees, N-body, spectral norm and Fannkuch on the
training sizes, and in FASTA, binary trees and Fannkuch on the other
sizes. Mandelbrot had five marked sites and zero hits in both runs.
Instrumentation disables batching. The debugger checks above establish
execution in the uninstrumented binaries.

Both Make and Meson installations passed the installed AOT checks.
The installed Meson compiler produced matching normal and forced
outputs for FASTA under `--backend c` and `--backend direct`. Both
executables reached `msub` and `fdiv` in the generated C helper.
The isolated minimal runtime passed.

`762d0abfb` uses enum constants in static source maps and disables
identical function folding in the MSVC link step to preserve registry
identity. `0f40e39a0` requests `rand_s` before the MinGW headers and
preserves `QEMU_LD_PREFIX` for both PGO profile tools. GCC compiled
both saved C units on Linux ARM64 and x86-64 and cross-compiled them
for ARM32 and MinGW x86-64. The ARM32 objects omitted the two specialized
helpers as expected. MSVC still requires a Windows run.

The clean Linux ARM64 GCC build passed `test-wpo-state` and
`test-wpo-retain-i32` with `NATIVE_EXECUTORS=1`. The linked tests
observed 8,000 pairs in 134 batches and 5,040 calls in eight retained
regions. To repeat, use the clean build commands above with `CC=gcc`.

Clean cross-builds from the same Git archive passed two focused checks:

- ARM32 Linux under QEMU: 138 planner checks and all 37 multiseed
  checks, including profile divergence, cache rollback and release replay.
  Run `test/suite-aot-multiseed.ben` with `CC=arm-linux-gnueabi-gcc`
  and `SUBRUN="qemu-arm -L /usr/arm-linux-gnueabi/"` using the same
  emulator and loader prefix for the outer process.
- MinGW x86-64 under Wine: `sh test/wine-aot-smoke.sh x86_64-w64-mingw32-gcc`
  verified plain and hybrid images on both inputs. The nested emission
  and profile-merge suite passed 8/8 with `BENDER_TEST_WINE_HOST_CC=1`.
  The Windows process needs its own callable toolchain for PGO publication
  and release replay. The broader Wine test run remains open.

## Carrying an integer between calls

2027-01-01: AI-authored by OpenAI GPT-6.3 Astra at Pankaj Doharey's
direction. `e40760872` added an opt-in range proof for a single
captured uint32 recurrence. `629824da2` enabled it in production WPO.
Set `BENDER_WPO_STATE_CARRY=0` at build time to keep boxed batches.
The optimization requires `STATE_REPEAT`. Ordinary release, VM and
JIT policies did not change.

`tools/wpo/state-carry.ben` first bounds successful stores starting
from any uint32 value. It then checks that the resulting interval
maps into itself. Entry guards check live bits and the initial
interval. Operations outside the proof retain overflow and divisor
checks. The consumer sees the producer's result, which may differ
from the pending store. The batch publishes only after reserving all
polls. A late refusal restores floating-point status and discards
the staged bytes, cell and frame.

In FASTA the largest incoming residue is 139,967. Multiplying it by
3,877 and adding 29,573 gives 542,681,632, so both steps fit in uint32.
On Apple M2 Pro, Clang 21, the linked helper grew from 343 to 362
ARM64 instructions including cold exits. Its backedge returns to the
multiply-add without decoding a boxed residue. LLDB stopped at `msub`
and `fdiv` at byte offsets 584 and 592. The division remains binary64.
These are generated C results. No direct object or JIT entry is implied.

### Isolated control at `629824da2`

Use the [clean transaction build](../../bench/bytecode-coverage/README.md#measuring-call-and-array-transactions)
and run the following with a fresh external output directory:

```sh
make CC=clang NATIVE_EXECUTORS=1 bench-bytecode-transactions ARGS="--carry --out $HOME/bender-carry"
```

Whole-process medians in milliseconds, one worker, static WPO, no JIT
or PGO. Each size used a warmup and 12 paired rounds alternating order.
Every output matched the independent reference.

| FASTA input | Boxed | Production | Time reduction | Rounds faster |
|---:|---:|---:|---:|---:|
| 700000 | 146.841 | 131.341 | 10.56% | 12/12 |
| 360001 | 80.953 | 73.444 | 9.28% | 12/12 |

At `e40760872`, separate shared-feedback runs reduced the medians
from 146.770 to 131.511 ms and from 80.449 to 72.483 ms. The generated
native C for the other eight Game programs was byte-identical between
`2450e8368` and `629824da2` in the shared-feedback comparison. There is
no evidence of a general speedup across all eight.

`test-wpo-state` exercised all 139,968 initial residues in three-step
batches with and without literal substitution. Both modes completed
8,000 pairs in 134 batches at size 1000. The linked refusals covered
negative zero, fractions, signaling NaN, a zero modulus, a failed
entry bound and overflow on the second iteration. Both modes passed
on macOS ARM64 with Clang and Linux ARM64 with GCC at `e40760872`.
At `629824da2` on macOS the profile, captured-state, closure parity,
retained storage, direct, loop parity and installed AOT gates passed.

The clean macOS ARM64 build at `629824da2` passed
`make CC=clang NATIVE_EXECUTORS=1 test`: 188,207 of 188,207 reported
checks, zero skipped, 522 suite logs (498 with numeric summaries) and
48 example logs. Clean Linux ARM64 and x86-64 builds at the same revision
passed `make CC=gcc NATIVE_EXECUTORS=1 test-wpo-state` with GCC 12.2,
including both exhaustive recurrence cases. A subsequent linked regression
checks a producer that returns its old cell, with no final division.
It compares all 131 output bytes and the final cell against the VM across
multiple batches and under forced fallback.

`eea837c3b` and `f2e517da1` made the GC test children portable, bounded
their waits and checked signed Windows exit statuses. All 23 GC suites
passed on macOS ARM64 (96,482 checks), and the 15 affected suites passed
under MinGW/Wine. These checks leave open the Windows stack-switch and
nested AOT portability issues. They do not certify a full hosted run.

## Bounds in retained callers

2027-01-01: AI-authored by OpenAI GPT-6.3 Astra. The opt-in
[retained arrays](../../bench/bytecode-coverage/README.md#retained-integer-arrays)
experiment can check a whole interval before entering the loop.
`tools/wpo/retain-i32.ben` requires one incoming edge, a strict ascending
test with a stable upper bound and a single unit step. On a nonempty
interval, the initial index must be nonnegative. The limit may equal
the length for `a[i]`, but must be smaller for `a[i+1]`. The increment
fits because the current index is strictly less than an int32 limit.
If the guard fails, the completed writer publishes its bank and the VM
resumes at the comparison. All original boxed slots and polls remain.

In a preview against `629824da2` on Apple M2 Pro with Clang 21, this
removed two per-iteration overflow checks and replaced two subscript
checks with one entry check on Fannkuch's rotation loop. The linked
caller helper shrank from 1,276 to 1,246 ARM64 instructions. LLDB
confirmed entry in both retained executables. Static production WPO,
generated C, one worker, no JIT or PGO; whole-process medians in ms
after a warmup and 12 rounds at each size, using all six orders twice:

| Fannkuch input | Production | Previous bounds | With interval | Faster than previous bounds |
|---:|---:|---:|---:|---:|
| 10 | 371.139 | 336.470 | 327.706 | 12/12 |
| 9 | 42.810 | 39.651 | 38.900 | 9/12 |

Run `make CC=clang NATIVE_EXECUTORS=1 test-wpo-retain-i32` on a clean
native-executor build. The linked cases inspect the exact VM resume
PC, array contents, boxed slots and remaining poll budget on refusal
at the guard, each indexed read and each backedge. They verify growth
in the VM after the destination fills. The [transaction runner](../../bench/bytecode-coverage/README.md#measuring-call-and-array-transactions)
exercises `bounds` with the interval proof; use its earlier revision
at `629824da2` for the previous `bounds` control. This is one workload.
All five integer array switches were opt-in at that revision.

Additional linked checks exercise the source endpoint with both arrays
of length three. The guard leaves the frame at the comparison, and the
VM executes two stores before reporting the invalid read. The fixture
also interrupts at each of three reads and three backedges, verifies
the saved slots and resume flags, mutates arrays while suspended, runs
GC and checks that resumed execution observes the next unread value
without repeating an earlier store.

Next: carry proven ranges across more call boundaries, reduce boxed
rotation costs and extend bounds and constant divisor proofs to direct
AOT and JIT.
Keep direct entry, profile-guided branch execution and JIT entry
as separate checks. Continue the frontend roadmap independently.

## Cross-platform checks after `c573c3895`

The following runner changes and tests are AI-authored by OpenAI
GPT-6.3 Astra. They leave production WPO defaults unchanged.

### ARM32 Linux under QEMU

The VM now applies the existing 64-bit mixer to a zero-extended pointer
on narrow targets. The previous 16-bit rotation moved alignment zeros
into bits 16–18 for eight-byte-aligned fiber keys. At 160,000 live keys
per lane, the 524,288-bucket active-task table consequently had only
65,536 possible initial buckets. Linear probing then made insertion
and removal expensive even with plenty of empty space.

This changes process-local identity hashes and can change iteration
order for those keys on 32-bit builds. It preserves equality, the
64-bit calculation, numeric and string hashes and custom abstract
hashes. The [regression](../../test/suite-identity-hash.ben) checks
the affected bits and lookup after collection. For the full density
check allow at least 3 GB of headroom and leave `BENDER_SKIP_DENSITY`
unset. After the clean build below, run:

```sh
BENDER_NO_PROFILE=1 $SUBRUN build/bender --no-jit test/suite-identity-hash.ben
BENDER_NO_PROFILE=1 BENDER_STOP_TRACE=1 timeout 2100 $SUBRUN build/bender test/suite-lanes.ben
```

The lane test still submits 640,000 processes, requires `lanes-stop`
within 60 seconds, and checks a restart and round trip. The restart
deadline is 180 seconds under recognized ARM32 emulation and 30 seconds
natively. The hash change and regression are AI-authored by OpenAI GPT-6.3 Astra.

`start-suite` forwards the `-L` root from `SUBRUN` to nested binfmt
processes unless `QEMU_LD_PREFIX` is already set. A recognized
`qemu-arm` or `qemu-arm-static` command on ARM Linux also gives tiny
negative PGO fixtures a 60-second elapsed-time threshold. The positive
sleep test still uses 50 ms. An exported prefix by itself leaves the
native threshold in place. The call-count threshold stays unchanged.
The stock AOT linker now includes libatomic for both runtime archives.
The callgraph fixtures use `CC` for standalone and runtime-linked C.
Set it to one executable. The fixtures link libm after generated C and
add libatomic after the runtime on ARM32 Linux. `SUBRUN` supplies the
loader for the telemetry test that replaces the child environment.

With an ARM EABI GCC toolchain, target libatomic and working ARM
binfmt registration on Linux, run from a clean checkout:

```sh
export CC=arm-linux-gnueabi-gcc LD=arm-linux-gnueabi-gcc
export SUBRUN="qemu-arm -L /usr/arm-linux-gnueabi/"
make clean
make RUN="$SUBRUN" build/bender build/libbender.a build/libbender-vm.a build/bender.h
$SUBRUN build/bender -v
for suite in arm-qemu callgraph wpo-state-carry autopgo pgo-auto aot-multiseed \
             aot-pending-sidecar wpo-compile-objects pgo-cache-migration; do
  BENDER_NO_PROFILE=1 $SUBRUN build/bender --no-jit "test/suite-$suite.ben" || exit 1
done
```

This checks the stock driver and selected profile transactions. Other
suites that replace the entire child environment or run host compilers
directly still need separate cross-runner coverage.

### s390x Linux under QEMU

The s390x `binfmt` job has no `SUBRUN` argument. It now supplies
`BENDER_TEST_QEMU=s390x` to `make test`. The test helper requires
both that marker and Linux s390x to apply the same 60-second threshold
as ARM emulation to the three negative profile fixtures. Under emulation
even `(print (+ 1 2))` can cross the default 50 ms threshold. The
positive 150 ms sleep test, the call threshold and runtime defaults
are unchanged. Native unmarked runs keep the default threshold.

In the workflow's Alpine s390x container with `libucontext-dev` and
`BENDER_UCONTEXT_LIBS=-lucontext`, after the clean build and version
check, run:

```sh
for suite in arm-qemu autopgo aot-pending-sidecar pgo-auto; do
  BENDER_TEST_QEMU=s390x BENDER_NO_PROFILE=1 build/bender --no-jit "test/suite-$suite.ben" || exit 1
done
```

### Windows AOT tools

After a clean MinGW x86-64 cross-build with Wine, run
`sh test/wine-aot-smoke.sh x86_64-w64-mingw32-gcc`. The nested CLI
uses an absolute Windows executable path with `BENDER_TOOLS` unset.
The hybrid case uses an explicit override. The Linux host cross-links
both images; Wine checks their output against the interpreter. This
does not exercise Windows-hosted profile publication or MSVC linking.

The [Windows AOT options](../../tools/aot-pe.ben) select the runtime by
host ABI. The MinGW import library and MSVC static archive share a name.
On MSVC, Clang forwards SDK libraries with `-l` so `link.exe` searches
`LIB`. Bare `.lib` names failed Clang's local file check before linking.
Wine checks the MinGW suffix and staged file replacement. On a native
Windows build run `bender.exe --no-jit test/suite-aot-pe.ben` and
`bender.exe --no-jit test/suite-aot-multiseed.ben` (use `build/bender.exe`
for MinGW). The latter requires a guest compiler and checks multiple
rounds of profile replacement, failed publication and release replay.
AI-authored by OpenAI GPT-6.3 Astra.

Clang's MSVC driver adds `-defaultlib:libcmt` even when generated objects
request the dynamic CRT. With that request present, the Windows sanitizer
job at `c34a846e7` linked the static ASan thunk and reported duplicate
`calloc`, `free`, `malloc` and `realloc` symbols from the dynamic UCRT.
`-nostartfiles` removes the driver's extra defaults. The `/MD` objects
retain their `msvcrt` and `oldnames` directives. ASan inference stays on.
On a POSIX host with Python 3 and Clang targeting x86-64 MSVC, run
`make test-aot-pe-driver` (override `CLANG` to select a Clang binary).
This inspects COFF objects and both link plans without a Windows SDK.
Native Windows runs still need `build_win test` on both a normal build
and a clean `SANITIZE=1` build. AI-authored by OpenAI GPT-6.3 Astra.

The pending-sidecar fixture compares five runs against the interpreter's
exact output, allowing the Windows interpreter to emit a CRLF line ending.
The profile-environment suite runs the current interpreter as a child via
an argument vector, including a path with a space. It checks profile
isolation on normal return and `os/exit`. Both suites use the test harness
for cleanup. Run `test/suite-aot-pending-sidecar.ben`,
`test/suite-aot-profile-env.ben` and `test/suite-aot-profile-env-inherited.ben`
using the same CLI as above with a host C compiler available.
AI-authored by OpenAI GPT-6.3 Astra.

On MinGW, only the CLI link writes `build/bender.lib`. The shared runtime
owns `build/libbender.lib`. The eight allocation and sweep parity links
formerly inherited the CLI output flag; simultaneous links could fail to
open the file or replace its contents. Run `make test-mingw-import-libs`
on a POSIX host with GNU Make, a C compiler and awk. It checks the actual
dry-run commands for both imports and all nine test links, including the
arena trim test. For a MinGW build, compare `build/bender.lib` before and
after `make -j4 test-gc-alloc-fast-parity test-gc-sweep-page-cache-parity`.
AI-authored by OpenAI GPT-6.3 Astra.

### Windows child file redirection

The compiler probe at `0c552ac37` failed on Windows Server 2022 when
`os/spawn` tried to register a synchronous stderr file with the I/O
completion port. A MinGW build under Wine reproduced the failure for
each redirected file, including the input and output used in replay.
An ordinary pipe worked. On Windows the process now retains the
original file in the corresponding field. `os/proc-close` closes the
pipes it owns. The caller closes the files.

Run `build/bender --no-jit test/suite-aot-file-spawn.ben` from a clean
Make build, or `bender.exe --no-jit test/suite-aot-file-spawn.ben` from
an MSVC build. The test checks pipe output, collection, shared handles
and parent access after the child exits. Windows-hosted compiler and
linker support still requires a separate test. This change and its
tests are AI-authored by OpenAI GPT-6.3 Astra.

## Reusing exact reads across branches and loops

2027-01-01: AI-authored by OpenAI GPT-6.3 Astra. With the existing
[retained array switches](../../bench/bytecode-coverage/README.md#retained-integer-arrays),
`tools/wpo/retain-i32.ben` follows predecessors from each eligible store.
It stops at the first definition on each path. All paths must reach the
same exact array read before crossing the writer entry. This keeps the
loaded integer available even after its array cell changes. The read
still writes the boxed frame slot, and every poll and recovery PC stays
in place. The proof applies to store values only.

In an isolated preview against `e6c35f77e`, the Fannkuch rotation loop
kept the pre-loop element until the final store. LLDB confirmed entry
in both linked helpers. Calls to the integer decoder in the helper fell
from five to four; the helper shrank from 1,246 to 1,243 instructions.
Apple M2 Pro, Clang 21, static production WPO with the five integer
switches, generated C, one worker, PGO and JIT disabled. Times below
are whole-process medians in milliseconds, after a warmup for each
configuration and size. Each order ran twelve times at each size.

| Fannkuch input | Interval checks | With saved read | Time reduction | Paired wins |
|---:|---:|---:|---:|---:|
| 10 | 344.560 | 330.314 | 4.13% | 24/24 |
| 9 | 40.312 | 39.036 | 3.17% | 24/24 |

These are separate runs from the earlier interval comparison. This
single workload leaves profitability on other programs open. All five
switches were opt-in in these runs. To compare versions use the `bounds` case in
the [transaction runner](../../bench/bytecode-coverage/README.md#measuring-call-and-array-transactions)
on each revision. The earlier control is `e6c35f77e`.

Run `make CC=clang NATIVE_EXECUTORS=1 test-wpo-retain-i32` on a clean
native-executor build. The source and destination cases both overwrite
the loaded cell, branch, and reuse the original value in two stores.
They check uninterrupted execution, forced fallback, a real interrupt
at the second read, edits while suspended, GC and VM resumption.

## Following private calls into generated loops

2027-01-01. The [application comparison](../benchmarks.md) measures
`163384f66`. The following experiments start from the same production
code generation and keep the original bytecode. Implementation and
checks AI-authored by OpenAI GPT-6.3 Astra under Pankaj Doharey's direction.

* `BENDER_WPO_STATE_COUNTERS=1` checks unit increments on the unique
  returning path of a staged call. Each counter must have one writer.
  A comparison reads an invariant frame slot or a capture loaded on
  that path. A batch can append 64 bytes but stops before incrementing
  after the last byte, so an initial value through `UINT32_MAX - 63`
  is safe. A bit check rejects negative zero and fractional values.
  On success the caller receives the exact live counters, even when a
  line boundary interrupts the path between two increments.
* `BENDER_WPO_STATE_INPUT=1` validates up to 32 numeric elements once
  per batch. The disjoint storage checks and absence of callbacks or
  safepoints keep these elements stable. A bad element declines the
  batch even if it would be skipped. The single-call fallback and
  larger arrays still check individual reads.
* `BENDER_WPO_PRIVATE_COUNTDOWN=1` reconstructs the return value and
  poll count from one integer for a zero-based, unit-step loop. The
  counter must have no other uses. Captured limits must be integral
  and in `[0,256]`; fractional values take the original call path.
  `BENDER_WPO_PRIVATE_DOUBLE=1` also permits `x + x` for a private
  numeric product with an immediately preceding `ldi` of positive two
  and no other incoming edge. The operand is evaluated once.
* `BENDER_WPO_FOLD_SPINE=1` iterates down the right child in a unit
  tree fold. Left recursion, the remaining-depth check on each edge,
  the limit of 48 levels and the `3 * nodes - 2` poll charge stay in
  place. A malformed child discards the accumulated prefix. Weighted
  folds retain both recursive calls.

The fold matcher now checks intervening writes to the receiver, self,
and child values. An exhausted VM stack rejects a unit fold before
integer division can truncate a negative allowance to zero.

On a native-executor host run `make clean`, `make CC=clang NATIVE_EXECUTORS=1 all`,
`make CC=clang NATIVE_EXECUTORS=1 test-wpo-private-loop`,
`make CC=clang NATIVE_EXECUTORS=1 test-wpo-state` and
`BENDER_NO_PROFILE=1 build/bender --no-jit test/suite-wpo-call-abi.ben`.
To inspect the emitted code, set one switch before `build/bender build
bench/benchmarksgame/mandelbrot.ben --production --backend c --no-jit
--no-incremental --no-pgo -o build/trial` and inspect `build/trial-native/native.c`.
Use `fasta.ben` for the staged caller and `binary-trees.ben` for folds.
Compare the same input with the switch explicitly set to `0` and `1`,
then check fallback with `BENDER_NATIVE_FORCE_DEOPT=1`.

### Controlled private-call measurements

At `e1df6449f` on an Apple M2 Pro, Apple Clang 21, one worker, each
program used an isolated cache. Train once with `--dev --shared-pgo`
on the main input with `BENDER_AUTO_PGO_MIN_CALLS=1` and
`BENDER_AUTO_PGO_MIN_MS=0`. Build each version with `--production
--backend c --shared-pgo --no-incremental --no-jit`. All ten builds
accepted feedback. With profiling and JIT disabled, each program, size
and configuration had a warmup and 16 timed fresh processes. Each
pair ran eight times in each order. Times include startup, I/O and
exit. All 320 output checksums matched. The control has all five
changes off. This session is separate from the multilingual tables.

| Program | Main / held-out input | Change | Main median ms | Held-out median ms | Paired wins, main / held-out |
|---|---|---|---:|---:|---|
| FASTA | 700000 / 360001 | Control | 128.787 | 70.683 | — |
| FASTA | 700000 / 360001 | Counters | 115.684 | 64.340 | 16 / 16 |
| FASTA | 700000 / 360001 | Input validation | 121.474 | 67.876 | 16 / 16 |
| FASTA | 700000 / 360001 | Both | 118.907 | 66.647 | 16 / 16 |
| Mandelbrot | 1600 / 1200 | Control | 173.598 | 102.176 | — |
| Mandelbrot | 1600 / 1200 | Countdown | 173.668 | 101.254 | 7 / 9 |
| Mandelbrot | 1600 / 1200 | Doubling | 166.455 | 97.883 | 14 / 15 |
| Mandelbrot | 1600 / 1200 | Both | 165.870 | 97.645 | 15 / 16 |
| Binary trees | 16 / 15 | Control | 155.101 | 82.487 | — |
| Binary trees | 16 / 15 | Right-child loop | 155.965 | 81.128 | 9 / 9 |

LLDB stopped inside the compiled helpers in all ten images on small
inputs. The FASTA counter helper eliminated both floating increments.
The combined Mandelbrot loop has five multiplies and one floating
comparison, down from six and two. The backedge uses `subs` and
`b.gt`. Doubling accounts for most of the measured gain. The preview
used `BENDER_WPO_MACHINE_DOUBLE=1`; production gives the private
helper its own switch so the machine-block pass stays independent.

Production enables `STATE_COUNTERS`, `PRIVATE_COUNTDOWN` and
`PRIVATE_DOUBLE`. Set the corresponding `BENDER_WPO_` variable to `0`
to disable one. The right-child loop had mixed results. Checking the
entire short input slowed the counter version. Both stay opt-in.
Shared-subtree traversal cost, stretch-tree retention, persistent
integer-array profitability and broader direct lowering remain open.

## Poll-bounded loop optimizations after cac965a0c

AI-authored by OpenAI GPT-6.3 Astra under Pankaj Doharey's direction.
The [compiler guide](../compiler.md) lists individual production switches.
The byte, move and ordered product passes stop with at least one complete,
guarded scalar iteration still available. This restores temporary and
live slots before any allocation, suspension or fallback. The body and
latch use the original reservation; census and telemetry builds execute
the individual operations. Private array unrolling retains each poll
increment. A countdown can keep a square only with a zero seed and a
dominating producer whose input remains unchanged through the latch.

For the C scalar strip, the only new sum recurrence is `s += i; i += 1`.
An integral seed of magnitude at most 2^52 plus at most 2^20 positive
terms bounded by 2^20 keeps every prefix below 2^53 in magnitude. The
integer numerator for each block of at most 128 terms fits in 64 bits.
Other sums retain the existing binary64 additions. Direct ARM64 can
branch on the preceding comparison's flags even when a live Boolean
must also be materialized and spilled.

On a native ARM64 host with Clang and Python 3, run sequentially:

```sh
make clean
make CC=clang NATIVE_EXECUTORS=1 -j6 build/bender build/libbender.a build/libbender-vm.a build/bender.h
build/bender -v
make CC=clang NATIVE_EXECUTORS=1 test-build-profiles test-wpo-private-loop test-wpo-byte-path test-native-scalar-strip
make CC=clang NATIVE_EXECUTORS=1 test-wpo-physical-arm64 test-wpo-aot-arm64 test-native-loop-nests test-native-strip-reach test-native-int-ranges
make CC=clang NATIVE_EXECUTORS=1 TEST_JOBS=6 test
```

`suite-wpo-loop-transfers` and `suite-wpo-call-abi` cover refused
transformations, aliases, short and heterogeneous inputs, protected
errors, bitwise results, forced fallback and quantum expiry. Independent
measurements must include startup and I/O for applications. Keep scalar
kernel timings, prototype C edits and complete application results separate.

## Exact polynomial divisors

The `BENDER_WPO_FOLD_DIFFERENCES` pass in
`tools/wpo/fold-differences.ben` analyzes decoded instructions in two-input
inlined kernels. It requires a final division of a positive constant by
a strictly positive polynomial. For every intermediate before division,
it tracks twice the coefficients of `1, j, x, j², j*x, x²`. Coefficients
must be nonnegative integers with sum at most 65,536. Products above
degree two, unsupported branches, unknown inputs and inexact coefficient
division all reject the proof. On the guarded interval `0..32767` every
scaled value, including evaluation one step ahead at 32,768, is bounded
by 2^46. All inputs have established integer shadows; negative zero
refuses the shortcut.

For scaled coefficients `a,b,c,d,e,f`, the first difference of the
divisor is `(b+d*(2*j+1)+e*x)/2`, and the second is `d`. Each entry
recomputes these from the current indices. Each product still executes
the binary64 division, multiplication and ordered addition. The ordinary
strip checks FPCR and reserves polls. A batch takes three polls per term
and leaves the same scalar tail as the four-product loop. The recurrence
changes neither the reservation size nor the checked path. The analyzer,
emitter and tests are AI-authored by OpenAI GPT-6.3 Astra.

Use the clean native ARM64 Clang build above, then run:

```sh
build/bender --no-jit test/suite-wpo-fold-differences.ben
make CC=clang NATIVE_EXECUTORS=1 test-wpo-fold-differences
BENDER_WPO_FOLD_DIFFERENCES=1 BENDER_WPO_FOLD_ROWS=0 build/bender build bench/benchmarksgame/spectralnorm.ben --production --backend c --no-pgo --no-jit --no-incremental -o build/norm
build/norm 100
```

The linked probe requires Python 3. It compares both argument orders,
floating-point bits and exception flags, every remaining budget from
0 through 384, bounds, suspended frames, GC, forced fallback, telemetry
and retirement census. The example prints `1.274219991`. Keep larger
poll-window and vector scheduling experiments separate from this proof.

### Paired products in the existing reservation

To try the ARM64 Clang version, add `BENDER_WPO_FOLD_PAIRS=1` to the
build command above. It requires `BENDER_WPO_FOLD_DIFFERENCES=1`.
`--no-wpo` disables both. A C build with `-DBENDER_FOLD_SCALAR` keeps
the scalar recurrence. The original four-term grouping, 384-poll
reservation in spectral norm and final scalar iteration are unchanged.

Let `D` be the current divisor, `delta` its first difference and `d`
its constant second difference. The two lanes begin at `D` and
`D + delta`. A stride of two advances them by `2*delta + d` and
`2*delta + 3*d`. Add `4*d` to both increments after each pair.
The last unused divisor is at most one index beyond the scalar tail.
Each lane still divides and multiplies in binary64. The two additions
execute serially in their original order. FPCR must be zero, so no trap
can expose the changed order of independent operations.

`test-wpo-fold-differences` compares the original prefix against the
scalar recurrence, paired recurrence and C scalar control. Each mode
checks 110,028 prefixes, including signed zeros, subnormals, infinities
and NaNs. It also checks for vector division and multiplication and
rejects fused operations. The AI-authored implementation and experiments
by OpenAI GPT-6.3 Astra remain opt-in.

In a separate scalar-only session at `729051fc1` on Apple M2 Pro,
the original, differences and Rust medians were 1,209.548, 1,185.701
and 1,190.550 ms at 5500, and 524.656, 515.554 and 508.124 ms at 3600.
The differences build won 17/18 and 16/18 rounds over the original,
but only 9/18 and 0/18 over Rust. All 114 fresh processes passed output
checks, including the six warmups. This comparison includes startup and
exit, uses one worker, and disables JIT and PGO. Peak one-minute load
reached 7.06. A lower main-input median alone does not establish parity.
The same revision passed 189,382 checks with zero skips across 528
suite logs and 48 examples. These results cover scalar differences only.

### Independent output rows

`tools/wpo/fold-rows.ben` places successive rows of a counted loop
in separate ARM64 vector lanes. Each lane visits columns from left to
right, with a binary64 division, multiplication and addition for every
term. Both lanes load the same input element. The existing proof of
exact polynomial divisors applies to each row independently. This
experiment and its tests are AI-authored by OpenAI GPT-6.3 Astra under
Pankaj Doharey's direction.

The outer loop must copy its row index, start the sum and column at
zero, store the result once into a bounded array and advance by one.
Both loops must use the same bound `n`. The planner checks all twelve
slot roles, the inner call and scratch layout, loop transfers, integer
facts and bounds. Entry requires two rows left, column zero,
`16 <= n <= 32768`, disjoint input and output storage over the accessed
prefixes, a prechecked numeric input and FPCR zero. Both the generated
unit and runtime must permit immediate array writes without barriers.
Telemetry, retirement census and commit probes exclude the shortcut.

The first row costs `3*n + 1` polls including its outer latch. The
second prefix costs `3*(n-1)`. Reserve `6*n` polls plus outstanding
work, including room for the two calls in the last scalar iteration.
Check the live interrupt flag after at most 64 column pairs (384
original polls), including a final check before publication. On
refusal, restore FPSR and continue with the original reservation and
untouched rows. On acceptance, finish and store the first row, charge
`6*n - 2`, and enter the last ordinary iteration of the second row.
Its two calls reconstruct the temporaries; the normal latches handle
the remaining polls and any suspension. A single row or insufficient
room still permits the ordinary ordered fold.

Use a clean native ARM64 Clang build with Python 3, then run:

```sh
build/bender --no-jit test/suite-wpo-fold-rows.ben
make CC=clang NATIVE_EXECUTORS=1 test-wpo-fold-rows
BENDER_WPO_FOLD_DIFFERENCES=1 BENDER_WPO_FOLD_ROWS=1 build/bender build bench/benchmarksgame/spectralnorm.ben --production --backend c --no-pgo --no-jit --no-incremental -o build/norm-rows
build/norm-rows 100
```

Expect `1.274219991`. The linked test compares the generated loops
with the original ordered strips, including every budget across three
rows, successive pairs, transient and persistent interrupts, overlap,
exception flags, PC, frame slots and remaining quantum. It compares
suspended application output with the interpreter, checks the assembly
for vector arithmetic without contraction, and checks commit-probe
exclusion in the preprocessed unit. `-DBENDER_FOLD_SCALAR` disables
both vector paths. `--no-wpo` disables all three passes.

**Production selection.** On macOS ARM64 `--production` now requests
exact divisor differences and independent rows. `BENDER_WPO_FOLD_ROWS=0`
keeps the scalar recurrence. `BENDER_WPO_FOLD_DIFFERENCES=0` returns
to the ordered four-product loop. Adjacent product pairing stays opt-in.
Other hosts retain explicit selection. The defaults apply to both backend
selectors where a generated C strip is eligible. Verify with
`make CC=clang NATIVE_EXECUTORS=1 test-build-profiles` after the clean
build above. The AI-authored test checks both source markers and the VM's
printed suspended slots and hexadecimal results.

**Evidence for selection.** Two independent sessions at `273098367` on
Apple M2 Pro, Apple Clang 21 and Rust 1.100.1. Each cell is main (5500) /
held-out (3600) median milliseconds, one fresh process and one worker,
including startup and exit. JIT, PGO and incremental builds were disabled.
Each session used one warmup per arm and size and balanced timed rounds.

| Session | Rounds per size | Ordered | Differences | Independent rows | Rust |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 24 | 1214.994 / 527.849 | 1198.364 / 520.489 | 628.769 / 275.765 | 1198.520 / 513.738 |
| 2 | 16 | 1168.585 / 508.545 | 1158.351 / 500.460 | 603.471 / 265.865 | 1153.468 / 491.963 |

Session 1 also measured adjacent products (1196.931 / 515.333) and both
vector passes (632.288 / 275.914). All 300 and 136 outputs matched,
respectively. Independent rows led Rust in every round at both sizes in
each session. Peak one-minute loads were 17.40 and 10.94. At 5500 and
3600 the full precision results were `0x1.46338dd804641p+0` and
`0x1.46338dd7b3a77p+0`. The linked checks covered 20,082 comparisons
per configuration, including 80 rollbacks. These AI-authored measurements
by OpenAI GPT-6.3 Astra cover the generated C implementation.

## First-match threshold searches

The AI-authored `tools/wpo/state-first-match.ben` pass verifies the
consumer of a carried integer or a terminal division. It requires an
index starting at zero, the original strict comparison, a unit step and
both indexed returns. A sentinel bit at the array length selects the
exhausted path. No sortedness assumption is needed. The normal-or-zero
guard prevents speculative comparisons on invalid values. The original
division executes once and the caller still owns rollback and publication.

A first hit at zero-based index `j` costs `3*j + 5` polls inside the
consumer. Exhausting `m` entries costs `3*m + 3`. The append and the
caller's own backedge remain separate. Run `make CC=clang
NATIVE_EXECUTORS=1 test-wpo-state` on the native build described above.
The linked test checks each hit and miss for sizes 1–17 at the exact
poll boundary and with one extra poll. The private loop probe also
checks that a literal countdown bound is formatted for the same text
buffer used by the compiler. Implementation and tests AI-authored by
OpenAI GPT-6.3 Astra under Pankaj Doharey's direction.

## Independent countdowns in a nested loop

The [pair planner](../../tools/native-loop-strip-pairs.ben) and tests are
AI-authored by OpenAI GPT-6.3 Astra. The ARM64 Clang production path can
evaluate two calls to a bounded, two-argument countdown together. Only
the count escapes. The body has one conditional break and uses literal
loads, additions, subtractions and products. At divergence the surviving
lane continues alone. This keeps a stopped lane from introducing extra
floating-point exceptions. The enclosing strip requires a zero FPCR,
disables contraction and guards the callee and any captured limit.

The argument prefix can use the next index and unchanged numeric slots.
All intervening paths must reach the unit step without fallback. A single
optional byte append requires an integer proof and available capacity.
The next header test must pass. If `reach` bounds polls from the inner
header to its latch, `2 * reach + 1` covers both bodies and the crossing.
Insufficient room takes the ordinary scalar call. The second argument
prefix runs again at its original position to restore scratch slots.
The stored result is consumed there, with each call charging one poll
plus its own completed iterations. Telemetry and retirement census builds
take the scalar path. Use `BENDER_WPO_PRIVATE_PAIRS=0` at build time to
isolate the pass.

After the clean native ARM64 Clang build above, run:

```sh
BENDER_NO_PROFILE=1 build/bender --no-jit test/suite-wpo-countdown-pairs.ben
make CC=clang NATIVE_EXECUTORS=1 test-wpo-countdown-pairs
make CC=clang NATIVE_EXECUTORS=1 test-wpo-table-direct
```

The linked Python 3 probe checks vector instructions, then instruments
the generated paired body separately. Two scalar helper calls supply
reference counts, poll debits and floating-point flags. It compares the
output and suspended caller frame with the VM for growing and preallocated
buffers, exceptional operands, invalid limits, GC, timeslicing and forced
fallback. The table probe checks the independent [slice batch](slice-hit.md)
limits, identity of the final string and the eight-hit control.

## Scanning and translating byte spans

On little-endian ARM64 with Clang, the
[byte span emitter](../../tools/native-loop-strip-bytes.ben) checks
two delimiter bytes in one pass over complete 16-byte windows. The
first nonzero nibble in the combined comparison identifies the first
delimiter. The scalar loop handles a short tail and both delimiter arms.

For a lookup, all 256 entries still have to decode as bytes. If the
entries that change their index fit within one 64-byte interval, a
four-register table translates 16 bytes at a time. Its base is at most
192, so subtracting it from any lower byte wraps to an index of at
least 64. `TBX` preserves the input at every index outside the interval.
Descending walks reverse the input lanes before translation. A final
overlapping window writes the same values to the overlap; the existing
disjointness checks exclude any alias with input or table storage.
Poll and capacity limits cover the whole run. One scalar iteration
restores all temporaries and can take the counter's equality branch.

Run `make CC=clang NATIVE_EXECUTORS=1 test-wpo-byte-path` on the clean
native build above. The probe checks both delimiter orders, every byte
value, forward and reverse translation, map changes, narrow and wide
intervals, growth, suspension, deoptimization, GC and telemetry.
`BENDER_BYTE_SCALAR` at C compilation keeps scalar spans, and
`BENDER_WPO_BYTE_SPANS=0` during generation disables spans entirely.
Implementation and probes AI-authored by OpenAI GPT-6.3 Astra.

## Small AOT image registries (opt-in)

`BENDER_WPO_IMAGE_NAMES=1` asks [the image generator](../../tools/aot-image-names.ben)
to shorten the private lookup list used to unmarshal an application.
`LB_REGISTRY` in `src/core/marsh.c` writes the symbol's full bytes after
the length. The generator keeps any name found anywhere in the image,
including false positives inside data. It also keeps nonsymbols, empty
names and names longer than 1,024 bytes. It uses the full list when
the image size times the number of names exceeds 16 MiB or the result
would be empty. The embedded bytes, alias choice, live core environment
and `-e` behavior stay unchanged. The switch is off by default.

After a clean native build, run `build/bender --no-jit
test/suite-aot-image-names.ben` and `make CC=clang NATIVE_EXECUTORS=1
test-install-aot`. The first test round-trips registry references across
length encodings. The installation probe compares both image payloads,
runs both binaries and resolves a core function absent from the shorter
list. AI-authored by OpenAI GPT-6.3 Astra.

### Closed primitive applications

`BENDER_WPO_CLOSED_IMAGE=1 build/bender build app.ben --production
--backend c --no-jit --no-pgo -o app` lets [the launcher
planner](../../tools/aot-closed.ben) check a single compiled thunk. The
application must marshal to **the original bytes** using only the listed
primitives, standard streams, argv and installer helpers. The proof
checks at most 64 KiB of image, 4,096 instructions and literal visits
combined, and 32 levels of literals. The outer frame is straight-line;
child frames cannot create further closures. Only the installer may
inspect the environment, and the argument idiom must overwrite `dyn`
before any branch can reach it. Other lookups, unknown calls through
core bindings, nested definitions or changed registry names use ordinary
startup. The compiler does not execute the application to decide.

An eligible launcher initializes the primitive registry and a small
module environment. Both it and the registry are GC roots. The normal
decoder still verifies the helper and the application, and the chunk
inherits the module environment. The executable retains the complete
core for `-e`, forced profiling and other open uses. JIT, protected,
feedback and telemetry builds keep ordinary startup. Define
`BENDER_AOT_FULL_CORE` when compiling the same generated C for a control.
The optimization is independent of `BENDER_WPO_IMAGE_NAMES`.

After `make clean`, `make CC=clang NATIVE_EXECUTORS=1` and checking
`build/bender -v`, run `make CC=clang NATIVE_EXECUTORS=1 test-aot-closed`
on a native macOS or Linux host with Python 3. The linked test checks
the embedded byte arrays, argument and error behavior, binary I/O, GC,
deoptimization, short quanta, dynamic evaluation and refusals. The
planner suite also runs under `make test`. AI-authored by OpenAI
GPT-6.3 Astra.

### Delayed device framework initialization

On macOS ARM64, `BENDER_WPO_DELAY_FRAMEWORKS=1` requests delayed
initialization of Metal, MetalPerformanceShaders, MetalPerformanceShadersGraph,
Foundation and CoreFoundation for native `--no-jit` applications. It is
independent of the primitive registry. The Objective-C runtime stays eager.
The [driver](../../tools/aot-compile-objects.ben) first links the actual
runtime archive to `/dev/null` with warnings fatal. A failed probe, an
ANE-enabled runtime, extra C inputs or custom linker flags keep the usual
link. Loading the probe after image emission keeps it from consuming
generated names. In incremental builds, changing this setting reuses cached objects and selects
a separate link result. The runtime creates bridge strings and shape
constants during GPU calls; exception handlers check the actual class
hierarchy and rethrow objects outside `NSException`.

After a clean native build and version check, run
`make CC=clang NATIVE_EXECUTORS=1 test-aot-delay-frameworks` with Python 3,
Apple Clang, `otool`, a linker supporting `-delay_framework`, and a working
Metal/MPS device. It verifies five delayed dependencies, rejected-linker
fallback, parallel linking, exception routing and GPU execution through
`-e`, including two resident training steps. This targeted test requires
the ordinary build without ANE. AI-authored by OpenAI GPT-6.3 Astra.

### Generated names and incremental builds

`gensym` advances its base-62 counter when it issues a symbol. Previously,
collecting the last symbol before the next call could cause its spelling
to be issued again, changing later local names and invalidating the launcher
object. The weak symbol cache still reclaims dead symbols and skips live
names, including user-created names. `build/bender --no-jit test/suite-symcache.ben`
checks collection between calls. The framework test above also compares
both C files across five incremental builds of a source with generated
locals and checks the eager and delayed link cache entries separately.
AI-authored by OpenAI GPT-6.3 Astra.

## Whole-file reads

After the first full 4 KiB of `(file/read f :all)`, a regular POSIX file
can use up to 256 KiB per `fread` in whole 4 KiB units. Each growth still
requests 4 KiB. An error publishes only preceding complete chunks before
raising. Pipes, unknown descriptors, Windows, Plan 9, line reads and
explicit byte counts keep their original requests. Standard input still
marks the run for profile replay. Build the runtime with
`-DBENDER_IO_SCALAR` for a fixed-size control.

After a clean build run `build/bender --no-jit test/suite-io.ben` for
binary data, prefixes, short tails and repeated EOF, then
`build/bender --no-jit test/suite-pgo-auto.ben` for input replay.
On a POSIX host with the default read policy, run
`make CC=clang NATIVE_EXECUTORS=1 test-io-batches` to check the actual
request sizes and inject read errors on regular and pipe descriptors.
Implementation and tests AI-authored by OpenAI GPT-6.3 Astra.

## Single-argument string construction

`(string x)` copies a built-in buffer, string, keyword or symbol directly
into a new immutable string and hashes that copy. It no longer needs an
intermediate growable buffer. The result owns its bytes even when the
source is an empty or externally backed buffer. Other conversions,
including an abstract with both `bytes` and `tostring` hooks, retain the
formatter and its existing scratch policy. This is a runtime change for
the core function; explicit `mkstr` bytecode is unchanged.

After a clean native build, run `build/bender --no-jit
test/suite-string-snapshot.ben` with `BENDER_SCRATCH_BUFFERS=0` and `1`
and `sh test/suite-scratch-buffers.sh` on POSIX for callback reentry,
collection, panic and suspension. Compile the runtime with
`-DBENDER_STRING_SCRATCH_ONLY` to compare the previous path. Keep
results separate from changes to file reads and registry size.
Implementation and tests AI-authored by OpenAI GPT-6.3 Astra.

## Retained caller measurements and poll accounting

2027-01-02. AI-authored by OpenAI GPT-6.3 Astra under Pankaj Doharey's
direction. Separate single-worker runs on Apple M2 Pro, Clang 21 and
Rust 1.100.1. Medians below are milliseconds for fresh processes,
including startup, I/O and exit. No PGO or JIT. All timings exclude
one warmup per size and configuration. Every launch checked its output.

At `6d512de06`, the clean native build passed 189,209 checks without
skips and 48 examples. Fannkuch used inputs 10 and 9, ten balanced rounds
each. Reverse complement used regular FASTA files of 4,066,745 and
2,440,090 bytes, sixteen balanced rounds each. The scalar/vector controls
relink the same launcher and native unit, varying only the relevant
preprocessor switch. The retained comparison uses the
[opt-in switches](../../bench/bytecode-coverage/README.md#retained-integer-arrays)
including `I32_BOUNDS`.

| Program | Build | Main | Held out |
|---|---|---:|---:|
| Fannkuch | Production | 403.029 | 46.818 |
| Fannkuch | Retained | 308.273 | 38.408 |
| Fannkuch | Retained, scalar control | 317.191 | 38.955 |
| Fannkuch | Retained, vector control | 309.242 | 38.176 |
| Fannkuch | Algorithm-aligned Rust | 161.505 | 18.476 |
| Reverse complement | Production | 18.432 | 15.588 |
| Reverse complement | Scalar control | 20.123 | 16.442 |
| Reverse complement | Vector control | 18.328 | 15.441 |
| Reverse complement | Rust | 15.076 | 10.877 |

The two optimized Bender applications lost every round to their Rust
peers. The packed writer contained one `tbx.16b` site; its scalar control
contained none. The caller still had 31 sites that could fill its poll
cache. That static count does not measure the frequency of refills.

In an independent diagnostic, generated C from the same retained unit
was relinked with the `01a688d1f` runtime. The unmodified caller took
305.830 / 36.797 ms. Local frame slots, invariant checks and a second
decoded array brought this to 283.961 / 34.305 ms. A 64-poll reservation
then gave 257.199 / 32.007 ms, improving all 16 paired rounds at both
sizes. Adding speculative integer arithmetic gave 259.151 / 32.233 ms.
Aligned Rust took 158.928 / 17.014 ms. These edits estimate costs; they
do not measure the compiler change below.

`tools/wpo/retain-batches.ben` now stages one counter array only where a
checked update exists. It preserves boxed access on decode failure and
settles the exact caller debit at each writer entry and exit. For an
ARM64 Clang host run `make clean`, `make CC=clang NATIVE_EXECUTORS=1 all`,
`build/bender -v`, `build/bender --no-jit test/suite-wpo-retain-i32.ben`
and `make CC=clang NATIVE_EXECUTORS=1 test-wpo-retain-i32`, sequentially.
The linked test checks every shift budget at lengths 30, 31, 32, 33, 64
and 127 after three caller polls. It checks all slots, resume PCs,
array contents, GC and mutation before VM replay. Broader profitability
and the remaining gap to Rust are open; production defaults are unchanged.

### Reusing a byte in a packed reversal

An independent diagnostic on the same host used 20 balanced rounds per
size and one warmup, 420 checked launches in total. The starting retained
unit took 310.552 / 39.623 ms. Borrowing the poll view once took
277.835 / 36.638 ms. A version with local slots, invariant checks, integer
mirrors, a borrowed view and short copies took 245.129 / 33.036 ms.
Changing just the high endpoint from a general register broadcast to
`dup.16b` from a vector lane gave 178.627 / 27.483 ms. Aligned Rust
took 162.536 / 20.042 ms and won every round. This diagnostic includes
edits to generated C that are absent from the compiler.

`tools/wpo/packed-reverse.ben` now follows the initial high endpoint
through moves and incoming SSA values for at most 64 edges. Each path
must end in a read of the same destination lane without crossing a store
or another reversal. Failure keeps the scalar broadcast. The original
endpoint still controls bounds, latch count, poll charge and live-out
values. Neither runtime eligibility nor the retained caller switches
change. After a clean native build, run
`build/bender --no-jit test/suite-wpo-induction-bounds.ben` and
`make CC=clang NATIVE_EXECUTORS=1 test-wpo-retain-i32` for the proof,
stale reads and linked comparisons. On ARM64 Clang, compare with
`-DBENDER_RETAIN_SCALAR_ENDPOINT` using the same launcher and runtime.
AI-authored by OpenAI GPT-6.3 Astra.

### Retained caller poll addresses

`tools/wpo/retain-batches.ben` borrows the current thread's poll view
once per retained region. The caller cannot switch threads or invoke
Bender before publication. The view copies only addresses, and the
existing inline helpers preserve volatile reads, atomic interrupt checks
and compiler barriers. The writer still checks its own transaction. A
runtime refusal exits at the initial push before a debit or a store.
Builds without inline support keep the cache helpers.

With a clean native build, run `make CC=clang NATIVE_EXECUTORS=1
test-wpo-retain-i32`. The linked tests exercise a refused view and
compare shift recovery under borrowed, cached, runtime-only and
unreserved polling. Compile the same generated C with
`-DBENDER_RETAIN_CACHED_POLLS` and/or `-DBENDER_RETAIN_NO_WINDOW`
to isolate lookup cost and reservation cost. In a development ARM64
disassembly the caller had one possible cache fill instead of 34.
The timing controls below separate the costs of successive changes.
AI-authored by OpenAI GPT-6.3 Astra.

### Packed source rotations and staged writes

`BENDER_WPO_I32_PACKED_BANKS=1` with bounded retained callers enables
[rotation analysis](../../tools/wpo/packed-banks.ben) on little-endian
ARM64 Clang. Each caller access to either array must be accounted for.
The source read in the writer must feed just the full overwrite. For a
pure copy with only an index phi, the packed writer sets the final index
to the destination length, charges one latch per cell plus one poll per
callable read, and executes the original exit comparison. Other copies
keep the loop. Reversals still check their bounds and the 128-latch cap.

The separate writer returns a vector, result and poll charge. Only after
a successful reservation can they replace the previous result. A rotation
from `L` through `H` charges `2 * (H - L)` polls in addition to the saved
read, preserves the last shifted byte and index, and leaves a false test.
The original shift runs if the range, latch budget or poll budget prevents
batching. Both arrays are materialized before VM reentry.

After a clean native build run `build/bender --no-jit
test/suite-wpo-induction-bounds.ben`, `build/bender --no-jit
test/suite-wpo-retain-i32.ben` and `make CC=clang NATIVE_EXECUTORS=1
test-wpo-retain-i32`. The linked test compares all 2,520 budgets for a
three-call example in both modes, including lengths 2 through 17, a
nonzero rotation start, out-of-byte values, suspension, mutation and
collection. The scalar control uses `-DBENDER_RETAIN_SCALAR`. A development
disassembly of the separate writer showed no stack traffic. Profitability
requires independent timings. AI-authored by OpenAI GPT-6.3 Astra.

### Dependent interval reversals (opt-in)

`BENDER_WPO_I32_REVERSE_RUNS=1` adds a [loop proof](../../tools/wpo/packed-runs.ben)
to packed banks. The test must compare a fixed destination lane with a
constant lower endpoint `L`; each iteration must reverse `[L,H]` using
that lane's value `H`, reload the same lane and otherwise update only
independent constant-stride counters. All 16 bytes, including padding,
must lie in `[L,length)`. Other inputs use the existing checked loop.

Every reversal preserves that range. At `H=L` the interval contains one
element, so the rest of a group leaves every byte unchanged. For each
real turn the writer accounts for one outer backedge, the reload, and
`floor((H-L+1)/2)` swaps with their original poll weights. The final
value of each monotone counter is checked for signed overflow. Exceeding
128 total backedges or lacking poll room discards the staged result.
The original exit comparison and transfers still run on success.

After a clean ARM64 Clang build, run `build/bender --no-jit
test/suite-wpo-packed-runs.ben` and `make CC=clang NATIVE_EXECUTORS=1
test-wpo-packed-runs`. `BENDER_RETAIN_RUN_WIDTH` in the generated C
selects groups of one through four (default two); zero disables grouping.
The replay checks byte contents, return values, exact charges, rollback,
nontermination and the 127/128/129-backedge boundaries. The switch
remains experimental. AI-authored by OpenAI GPT-6.3 Astra.

### Composed rotations in retained callers

`BENDER_WPO_I32_ROTATION_TRACES=1` lets the [path planner](../../tools/wpo/rotation-traces.ben)
combine up to three checked rotations between retained writes. It
requires `I32_PACKED_BANKS`, a guarded upper endpoint initially equal to
the lower endpoint plus one, and one proved shift interval. The planner
visits at most 384 instructions across all alternatives, follows at most
16 dynamic branches on each path and emits at most three paths.

Each path computes a permutation of the original 16 lanes. It also
tracks the final boxed values of every modified caller slot, including
the last byte read, test results, counters and signed zero on negation.
Array sizes, counter overflow, branch conditions, the 4,096-backedge
limit and the remaining 64-poll window are checked before changing any
state. A miss runs the original block. A hit applies one table lookup,
restores the index shadows and settles the exact poll debt at the next
writer. Define `BENDER_RETAIN_NO_TRACES` to disable it in generated C.

After `make clean`, `make CC=clang NATIVE_EXECUTORS=1` and checking
`build/bender -v`, run `build/bender --no-jit test/suite-wpo-retain-i32.ben`
and `make CC=clang NATIVE_EXECUTORS=1 test-wpo-retain-i32`. The linked
replay needs Python 3 and Clang's address and undefined behavior sanitizers.
On ARM64 it compares the emitted region with its control across 74,016
cases per configuration, including short budgets, backedge exhaustion,
short arrays, failed decodes and overflow. On x86-64 it checks fallback.
AI-authored by OpenAI GPT-6.3 Astra.

### Interleaved packed writers

With the rotation settings above, `BENDER_WPO_I32_LOOKAHEAD=1` lets
[the planner](../../tools/wpo/packed-lookahead.ben) issue a second
independent calculation alongside the current one on little-endian ARM64
Clang. It requires a complete copy followed by a proved sequence of
prefix reversals, an endpoint read from a fixed lane, constant-stride
integer counters with immediate seeds, and a return of one such counter.
All 16 source lanes must index the destination. A counter condition from
a rotation path predicts the next input. No program name, input constant
or call frequency participates in selection.

Each calculation stops advancing when its endpoint reaches zero. The
helper tries at most eight groups of four steps. It accounts separately
for copies, array calls, exchanges and outer latches, retaining the
128-backedge limit for each writer. It can abandon both calculations
and retry the original writer. The second output is private and lasts
only until the next invocation in this region. Reuse requires the same
callee, equality of **all** input bytes and sufficient live scheduler
budget. The ordinary caller executes between writes, so observations,
exits, published arrays and charges occur in program order. Define
`BENDER_RETAIN_NO_LOOKAHEAD` in generated C for the independent control.

Use the same clean ARM64 build and prerequisites as the rotation test:

```sh
build/bender --no-jit test/suite-wpo-packed-lookahead.ben
make CC=clang NATIVE_EXECUTORS=1 test-wpo-retain-i32
```

The linked test checks 65,536 pairs against two separate writers and
replays 74,016 caller states per configuration, including a deliberately
incorrect prediction, disabled lookahead, disabled caller windows and
address/undefined-behavior sanitizers. The probe counts matching inputs
before the final poll check. AI-authored by OpenAI GPT-6.3 Astra.

## Measurements behind the macOS ARM64 defaults

These are separate AI-authored experiments by OpenAI GPT-6.3 Astra under
Pankaj Doharey's direction. Each used one worker, a fresh process, Apple
M2 Pro, Clang 21 and Rust 1.100.1. Generated C used production WPO with
PGO, JIT and incremental builds disabled. Times include startup, I/O and
exit. Cells give main / held-out median milliseconds within one session;
all launches passed their output checks. Each configuration and input had
one excluded warmup. See [independent rows](#independent-output-rows) for
the numerical measurements.

**Fannkuch, inputs 10 / 9.** The Rust control follows the same permutation
order and copy/reversal algorithm. Both sessions used balanced orders.

| Revision | Rounds per size | Packed banks | Composed rotations | With lookahead | Aligned Rust |
|---|---:|---:|---:|---:|---:|
| `c05cb9cb3` | 28 | 174.690 / 26.218 | 130.416 / 21.443 | unavailable | 155.081 / 17.550 |
| `806a73b84` | 24 | 173.375 / 25.911 | 130.193 / 21.229 | 106.489 / 19.107 | 155.112 / 17.647 |

At `c05cb9cb3`, grouping dependent reversals gave 178.795 / 26.509
alone and 130.218 / 21.544 with rotations. Grouping stays opt-in. At
`806a73b84`, compiling the same C with lookahead disabled and enabled
gave 130.042 / 21.299 and 106.312 / 19.171. The compiler-selected pair
won 24/24 main and 2/24 held-out rounds against Rust. A separate probe
at 10 matched 1,813,012 of 1,814,400 predictions. The paired helper
contained eight `tbx.16b` instructions. The two sessions verified 406
and 300 launches, respectively.

**Reverse complement, `ca5a88c1b`.** Regular inputs contained 4,066,745
and 2,440,090 bytes. All four Bender builds had identical application
bytes, native C and registry-name sets. Over 60 balanced rounds per size
(610 launches including warmups), full startup took 16.922 / 14.294,
framework deferral alone 15.830 / 13.267, primitive startup alone
12.807 / 9.928 and both 11.739 / 9.109. Rust took 13.931 / 9.904.
Both changes together led Rust in 60/60 and 57/60 rounds. These tests
used the individual switches at the listed revisions. A full production
comparison needs its own measurements.

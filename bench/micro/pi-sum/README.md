# First Julia parity target: `iteration_pi_sum`

AI-authored experiment and compiler change under user direction. The comparison
uses the vendored JuliaLang microbenchmarks, separate from Benchmarks Game.

## Four-runtime suite inventory

All four vendored entry points completed, in the order Julia, SBCL, Node and
Bender VM. Each cell below is **one launch's reported minimum**, milliseconds
per vendored invocation. Sizes and mathematical tasks match; implementations
and timing loops do not always match. For example, Julia and Bender call BLAS
for the large multiply, SBCL and JS use different explicit loops; the RNGs,
matrix-statistics kernels, Mandelbrot result collection and output buffering
also differ. These numbers describe the programs shipped here. They do not
establish comparative compiler performance on the other seven workloads.

| Workload | Julia | SBCL | Node | Bender VM |
|---|---:|---:|---:|---:|
| Recursive Fibonacci(20) | 0.024 | 0.043 | 0.045 | 0.512 |
| Parse 1,000 integers | 0.042 | 0.087 | 0.218 | 0.204 |
| Mandelbrot grid | 0.040 | 0.048 | 0.116 | 0.502 |
| Quicksort 5,000 | 0.260 | 0.329 | 0.387 | 2.078 |
| Pi sum | 4.288 | 4.284 | 4.517 | 75.068 |
| Matrix statistics | 3.057 | 136.815 | 31.532 | 834.863 |
| Matrix multiply | 39.746 | 6,243.185 | 1,099.497 | 97.770 |
| Print 100,000 lines | 5.900 | 6.366 | 4.055 | 21.948 |

Whole **suite process** walls were 2.270, 38.825, 8.325 and 6.255 seconds,
respectively. The ports do different numbers of invocations. Commands, exit
codes and stdout are in [vendored.json](results-2026-12-01/vendored.json).

## Matched pi-sum panel

Apple M2 Pro, arm64, macOS 26.6.2; Julia 1.13.4, SBCL 2.6.11, Node
26.14.0, Bender 1.43.0-dev (executor-enabled build), Apple Clang 21.
Fourteen sequential, order-balanced blocks, seven fresh processes per block,
one excluded warm-up and seven timed invocations per process. For every
invocation, all four languages start from zero 500 times, square the integers
1 through 10,000, divide in binary64 and add left to right. JS has the same
outer-pass result store. All **686 timed results** matched `1.6448340718480652`
at round-trip precision. The Julia driver calls the separately compiled kernel:
an initial inline driver added a loop-carried register move and measured
7.26 ms, versus 4.29 ms for the vendored program. That driver was superseded
before this panel.

| Arm | Warm kernel, ms | Whole process, ms |
|---|---:|---:|
| Julia | 4.326 | 473.0 |
| SBCL | 4.364 | 59.0 |
| Node | 4.428 | 98.5 |
| Bender VM | 73.995 | 599.2 |
| Bender native AOT, scalar strips off | 117.710 | 949.4 |
| Bender native AOT, checkpoint strips | 9.791 | 85.3 |
| Bender native AOT, candidate strips | **9.308** | **80.9** |

Kernel = median of the 14 within-process medians. Process = median launch to
exit, including the warm-up, all seven measured calls, output and any runtime
startup/JIT; it excludes offline AOT build time. See the [raw panel](results-2026-12-01/panel.json)
for all samples, ordering, artifact hashes and load. Host load ranged from
4.11 to 5.58; this is diagnostic, not a quiet-host parity qualification.
Candidate/checkpoint paired geometric kernel ratio **0.962** (exploratory
95% log-*t* interval 0.941–0.984, faster in 13/14 blocks); candidate/Julia
**2.172** (2.113–2.232). The first workload remains open.

## What the compiler and runtime do

1. **Julia and SBCL** compile the inner loop to native multiply, integer-to-double
   conversion, divide and ordered add. Julia's native listing retains both loops;
   its sampler placed 1,732 of 1,738 snapshots on the inner expression.
   SBCL attributed 1,129 of 1,131 samples to `PISUM`. V8 reported 890 direct
   `pisum` hits and 906 in its caller `main`; that profile does not resolve all
   optimized/inlined arithmetic by source function.
2. **Bender VM** executes the loop as bytecode on a fiber. `tools/loop-executor.ben`
   can emit a C executor for a bytecode region; `src/core/native_registry.c`
   validates it before the VM dispatches to it. In the ordinary native arm
   the generated divide exits to the VM on every term. AOT by itself makes
   this kernel slower than the VM. In the opt-in arm, `tools/native-scalar-strip.ben`
   proves the counter/product range and retains the sum in a floating-point
   register for up to 128 iterations. Its ARM64 inner loop also contains
   `mul`, `scvtf`, `fdiv`, `fadd`.
3. **The candidate fixes the last iteration in a scheduling slice.** The
   checkpoint stopped its fast loop one backedge before the interrupt and
   returned to generic code, including a VM divide. The candidate computes
   the last term natively, publishes the original frame slots, and runs the
   normal interrupt check at the original latch. The focused replay compares
   slot bits, PC, remaining budget and signal with the interpreter; it also
   checks for unexpected VM divide exits and injects an asynchronous suspend
   just before the terminal poll. Compiling this test against the checkpoint
   emitter fails specifically at the divide-exit assertion. With strips off,
   the callgraph golden comparison was byte-identical in all 492 cases.
4. **The remaining gap involves scheduling.** `src/core/vm.c` checks credits
   at backedges, and `src/core/ev.c` requeues and resumes the fiber. Across one
   kernel the checkpoint and candidate each recorded **25,128 task runs**,
   and respectively 19 and 18 event polls. The candidate's macOS wall-stack
   sample found 1,094 of 1,789 snapshots at `kevent` and 303 in the executor.
   A zero-timeout call at the fairness tick is not a sleep; this sampling
   fraction does not measure the syscall's share of CPU time.

**Two checks on that attribution:** In six order-balanced blocks, the same
candidate took 9.558 ms with the scheduler enabled and 4.929 ms with
`BENDER_TIMESLICE=0`. This diagnostic changes fairness; it is not a parity
result. Instrumenting `kevent` with the scheduler enabled gave 9.751 ms.
The median was **1.227 ms inside all kevents combined across the entire
eight-call process**. Even attributing that total to the kernels gives about
0.15 ms per call. Removing event polls would not recover the 4.6 ms gap.
See [scheduler.json](results-2026-12-01/scheduler.json) and the
[raw profiler output and ARM64 listings](results-2026-12-01/profiles.zip).

**Next change on this same kernel:** `bender_expire_timeouts` read the clock
on every trip from the run queue even if the lane's timer queue was empty.
The AI-authored runtime change returns immediately in that case; it preserves
quantum checks, event polling and timer processing when a timer is present.
A separate scratch image changed only a read-once flag between paired launches.
Across [16 alternating pairs](results-2026-12-01/empty-timer.json), skipping
the empty-queue clock read reduced the paired geometric time ratio to **0.969**
(0.955–0.983), faster in 14/16 pairs. The flag is confined to that experiment.

The [rebuilt-runtime follow-up](results-2026-12-01/runtime-panel.json) used
the same generated C, default scheduling, six balanced three-arm blocks and
126 exact timed results. Warm medians were **8.946 ms** after the timer change,
**9.262 ms** before it and **4.329 ms** for Julia. Whole-process medians for
the same eight calls were 78.57, 80.86 and 436.98 ms respectively. The new
runtime was faster than the previous image in five blocks; in the first it
took 23% longer. Including every block gives a paired geometric ratio of
**1.001** (exploratory 95% interval 0.899–1.115): the rebuilt-image comparison
alone does not establish the small timer speedup seen in the same-binary
switch experiment. Bender/Julia was **2.129** (1.919–2.362).
The rebuilt runtime passed `make NATIVE_EXECUTORS=1 test-native-scalar-strip test`,
including the event-loop, interrupt, quantum and scheduler-fairness suites.

**What the scheduler turns cost.** An AI-authored [scratch-runtime probe](turn-profile.py)
bracketed two disjoint intervals: (1) from the interrupted `bender_continue_signal`
return to the next call for the same fiber (queue/event-loop work); (2) the exact
structural comparison on a native revalidation cache miss. Eight alternating
on/off pairs used one normal-scheduling executable and kept all 112 timed
values exact. Every instrumented eight-kernel process recorded **201,025**
same-fiber intervals and **201,025** exact compares. Median totals were
**9.34 ms** between resumes and **5.30 ms** in compares. Dividing the process
totals by eight gives about **1.17 ms** and **0.66 ms** per kernel, including
clock overhead (an empty clock pair was 5 ns vs the measured ~46 and ~26 ns
per interval). Kernel medians were 9.34 ms probe off and 9.58 ms probe on.
These are elapsed intervals, not OS thread switches or savings available by
dropping validation. They exclude the VM's resume setup and interrupt unwind.
Neither interval alone accounts for the gap. Next, bracket VM entry/unwind
and strip re-entry with unchanged polls; keep testing timer and peer service.
[Raw matched probe pairs and hashes](results-2026-12-01/turns.json).

### Inside a scheduled pi-sum turn

On the `959e29eee` runtime, the AI-authored [phase probe](resume-phases.h)
sampled every 29th same-fiber turn with normal scheduling. It clocks the
scheduler's call into `bender_continue_signal`, `run_vm` entry and return,
and the emitted pi-sum executor at entry, strip guards, loop body,
publication and exit. Only turns that executed a strip and actually
interrupted count. Each instrumented process saw 201,025 same-fiber resumes,
6,931 sampled interrupts and 13,956 strips in those samples.

| Phase inside `bender_continue_signal` | Median ns per sampled turn |
|---|---:|
| Resume to `run_vm` entry (includes switching onto the fiber's stack) | 47.7 |
| VM entry to pi-sum executor (includes descriptor revalidation) | 46.3 |
| Executor entry to first strip header | 9.8 |
| Strip guards and setup, summed across strips | 23.0 |
| Counted arithmetic loops, summed across strips | 176.0 |
| Publish slots, charge polls and reach next header/exit | 18.1 |
| Executor exit back through VM | 8.7 |
| Return from `run_vm` to scheduler | 11.3 |

Eight alternating instrumented/uninstrumented pairs, all 112 timed values
exact. These are elapsed intervals in an instrumented executable: marks and
compiler layout affect the result (9.10 ms on vs 9.34 ms off). Queue time
between calls is excluded; the exact-comparison time from the previous probe
is **inside** VM dispatch, not additional. The arithmetic field includes the
original ordered divisions/additions. [Measurements and build
hashes](results-2026-12-02/resume-phases.json).

### Native re-entry: reuse only the immutable opcode check

**Result:** the AI-authored runtime change reduced matched native AOT pi sum
from **9.612 to 9.214 ms** (six of six paired blocks faster). Julia took
**4.520 ms** in the same blocks; the paired Bender/Julia ratio is **2.032**
(exploratory 95% interval 2.002–2.062). Normal 200-credit scheduling, opt-in
scalar strips, identical generated image and executor C. No parity claim.

`src/core/native_registry.c` still compares every live bytecode word, scalar
shape and primitive constant at the first native entry in each epoch. Once
these match, rescanning the **immutable installed descriptor's** opcode list
proves nothing new if the environment count is also unchanged. One
thread-local `(descriptor, environment count)` pair records the last such
scan. Captured **writes** still replay their live environment and symbol-map
checks; prospective descriptor matches never consult or populate the cache.
The cache holds no GC pointers and does not change the executor ABI.

- **Is the scan saving real?** Sixteen alternating pairs of fresh launches
  of a *single binary* differed only by a scratch switch enabling reuse. All
  224 timed values matched. Reuse won **16/16**, paired geometric time ratio
  **0.970** (0.962–0.977). In a separate instrumented build there were still
  201,025 revalidations per eight-call process, taking **3.05 ms** vs **5.30
  ms** in the earlier direct probe; both include clock overhead.
- **Does it survive a normal relink?** The matched three-arm panel above
  checked 126 timed answers; candidate/previous **0.959** (0.940–0.978).
  Whole-process medians, eight calls plus startup: 82.5 ms candidate, 85.2
  ms previous, 578.7 ms Julia. One 585.8 ms candidate launch is included;
  the wall comparison is much noisier than kernel time.
- **Why the miss path is out of line.** In the first implementation matrix
  multiply regressed **5.9%** (eight of eight slower). An on/off switch in
  a single switched image did not reproduce the slowdown. [ARM64 disassembly](results-2026-12-02/trampoline-dispatch.json) showed Clang
  inlined revalidation into the native trampoline and resolved the new TLS
  address on **every native entry**: three TLS lookups before dispatch,
  compared to two before the change. Matrix multiply's input fill alone has
  millions of entries. Keeping the miss path out of line restores two lookups
  and the final matrix comparison is **+0.04%** (−0.97 to +1.07%).

**Full-suite check:** eight alternating previous/candidate pairs on the same
eight Bender workloads, kernel times below in ms (median of the vendored
five-warm-call minima). Change is the geometric mean of within-block time
ratios, not the ratio of the two column medians. Intervals are exploratory
log-*t*, not corrected for eight comparisons. One-minute load 6.25–8.73.

| Workload | Previous | Candidate | Paired time change (95% interval) |
|---|---:|---:|---:|
| Fibonacci | 0.563 | 0.562 | −0.6% [−2.4, +1.3] |
| Parse integers | 0.196 | 0.192 | −2.3% [−5.7, +1.2] |
| Mandelbrot | 0.199 | 0.198 | +0.1% [−1.8, +2.1] |
| Quicksort | 2.388 | 2.364 | −1.0% [−2.2, +0.1] |
| Pi sum | 9.310 | 9.025 | −2.8% [−4.0, −1.6] |
| Matrix statistics | 485.866 | 477.464 | −1.6% [−2.6, −0.5] |
| Matrix multiply | 171.784 | 171.897 | +0.04% [−1.0, +1.1] |
| Print to file | 23.235 | 22.911 | +2.1% [−3.1, +7.6] |

Both images exactly matched all eight previously recorded Bender values and
all 1,177,795 print bytes. The separate [peer check](peer.ben) observed the
first outer-pass store from another runnable fiber and serviced its one-tick
timer **before pi sum finished in 8/8 calls**. This verifies progress, not
a tail-latency guarantee (scheduler deadlines have millisecond granularity).
The two focused tests reject a parked breakpoint, changed environment count,
and changed capture mapping. A scratch mutant that omitted the count key and
cached captured writes failed both negative tests at the expected assertions.
The retained runtime passed `make NATIVE_EXECUTORS=1 test`, captured-state,
registry matching/hint/concurrency and scalar-strip replay, and
`test/suite-native-executor.sh`, including live constant mutation between
resumes. The interpreter replay compared parked PCs, slot bits and budgets.

[Final panel, checks and hashes](results-2026-12-02/opcode-out-of-line.json)
· [Initial panel including regression](results-2026-12-02/opcode-inline.json)
· [Initial binary's switched suite](results-2026-12-02/opcode-inline-switch-suite.json)
· [Final compare probe](results-2026-12-02/opcode-turns.json)
· [Peer service](results-2026-12-02/peer.json).

### Where the handoff time goes

On `81123a4f5` an AI-authored [handoff probe](handoff-profile.h) clocked just
one interval every 29th scheduler interrupt, rotating through the intervals
below. It kept a sample only when the same fiber resumed and interrupted
again, and the two selected boundaries occurred once and in order. All eight
instrumented launches had 201,025 interrupts and 6,931 sampled pairs of
clock reads; all 112 timed answers across on/off launches were exact.

| Boundaries | ns per sample |
|---|---:|
| Interrupt return to task requeued | 13.2 |
| Task requeued to next `bender_loop1` entry | 8.8 |
| `bender_loop1` entry to scheduler calling resume | 37.1 |
| Resume entry to switch onto fiber stack | 21.6 |
| Switch onto fiber stack to trampoline's `bender_try` setup | 25.3 |
| `bender_try` setup to call into `run_vm` | 8.3 |
| `run_vm` return to switch back (restore and publish) | 9.1 |
| Switch back to caller stack | 25.4 |
| Caller regained stack to return to scheduler | 7.5 |

The entries are medians of eight per-process means. The switch intervals
include instructions around the ARM64 register save/restore and stack
pointer exchange; they are not OS context switches. An adjacent pair of
clock reads itself took **5.3 ns**. Do not add these instrumented intervals
to the earlier measurements or treat them as directly removable. Warm
kernel medians were 9.666 ms sampling on and 9.612 ms sampling off in
the same binary. [Raw samples, counts, and hashes](results-2026-12-02/handoff.json).

**Follow-up: grouping the scheduler's thread-local fields was not retained.**
Clang resolved five separate thread-local addresses on the runnable-task
path: the fairness tick and last-poll time, plus the run-next fiber, ID and
streak. The [scratch change](results-2026-12-02/scheduler-layout.diff) put
them in one struct; the same dispatch path resolved a single address.
Nothing about the queue order, timer service or quantum was changed.

| Measurement | Previous | Grouped TLS | Paired time ratio (exploratory 95% interval) |
|---|---:|---:|---:|
| Matched pi-sum warm kernel, 16 pairs | 9.184 ms | 9.024 ms | 0.938 (0.859–1.024) |
| Full-suite pi-sum kernel, 8 pairs | 9.196 ms | 9.066 ms | 0.983 (0.961–1.006) |
| Full-suite matrix multiply, 8 pairs | 174.991 ms | 179.859 ms | 1.018 (1.003–1.033) |

Pi sum favored the candidate in 14/16 and 6/8 pairs respectively, but
neither interval excludes no change; the standalone result includes a
17.833 ms previous-image block. All 224 matched answers, eight suite
values and 1,177,795 print bytes checked. Median standalone process walls
were 81.7 vs 79.4 ms; full-suite walls were 4.444 vs 4.447 s. The possible
pi-sum gain and matrix slowdown do not justify a scheduler layout change.
[All eight workload timings, file hashes, compile flags and symbol names](results-2026-12-02/scheduler-layout.json).
To reconstruct the measured candidate without changing a checkout, build
the amalgamation at `81123a4f5` and run `patch -o "$RUN/runtime.c"
build/c/bender.c < bench/micro/pi-sum/results-2026-12-02/scheduler-layout.diff`.

### Does Bender's native AOT PGO help pi sum?

On the retained runtime, `--aot --native --pgo train` collected a 23-row
profile in a fresh cache and passed its replay check. Training executed one
complete `pisum` and printed its exact return value instead of a duration.
The untrained image was built from the same program with `--no-auto-pgo`.
Both used scalar strips. **The complete emitted `native.c` files were
byte-identical.** The profile did not select a faster executor for this loop.

| Arm | Warm kernel, ms | Whole eight-call process, ms |
|---|---:|---:|
| Julia | 4.573 | 505.5 |
| Bender native AOT, untrained | 9.171 | 80.5 |
| Bender native AOT, `--pgo train` | 9.188 | 80.8 |

Six position-balanced blocks, all 126 timed results exact. Paired trained /
untrained warm time ratio **1.0005** (exploratory 95% interval 0.988–1.013).
Single offline build observations were 0.713 s untrained and 0.972 s with
training and replay, excluded from the process timings. This is Bender's
profile-guided native emitter; the [Clang-PGO interpreter](../vm-pgo/README.md)
is a different experiment. [Panel, build commands and hashes](results-2026-12-02/native-pgo.json).

### Carry values between consecutive scalar strips

The AI-authored emitter now keeps numeric locals and a borrowed poll view
between consecutive strips inside one native invocation. Every strip still
publishes the original frame slots and checks live suspension/quantum state
before reserving up to 128 backedges. The limit of 200 credits per scheduled
turn and the order of all floating-point operations are unchanged.

| Matched arm | Warm kernel, ms | Whole eight-call process, ms |
|---|---:|---:|
| Julia | 4.586 | 487.5 |
| SBCL | 4.588 | 65.5 |
| Node | 4.654 | 107.2 |
| Bender native AOT, previous strips | 9.218 | 80.8 |
| Bender native AOT, carried strips | **8.819** | **77.5** |

Ten position-balanced blocks; all **350 timed results** were exactly
`1.6448340718480652`. Bender improved in 9/10 blocks: paired candidate /
previous time **0.965** (exploratory 95% interval 0.941–0.990). Candidate /
Julia was **1.934** (1.901–1.967). One-minute load 11.35–12.51: diagnostic
evidence, not a parity qualification. Both Bender executors were linked
against the same serialized program and runtime archive.

In a separate eight-pair full-suite panel, pi sum improved **9.152 → 8.719
ms** (8/8 faster; paired ratio 0.962, interval 0.945–0.978). Only pi sum's
executor contained a changed strip. All seven other workload intervals
included no change, including quicksort (1.011, 0.997–1.026). Whole-suite
process medians were 4.469 s previous and 4.385 s candidate. Both matched
the eight reference values and all 1,177,795 print bytes. Scratch screens
of polling alone and carrying locals alone were inconclusive; the result
above is for the combined emitter.

The interpreter replay checked original PCs, slot bits, and remaining
credits, including an external suspension after the first 128 of 200
credits. A rejected or incomplete poll view used the generic path; a
reduction crossing the sum's admission bound did likewise after one full
strip. In separate unscored images all 23 per-PC native retirement counts
matched the previous version (319,823,029 total), and a same-lane peer and
timer both ran before every pi call finished. The full executor-enabled
`make test` passed; all 492 emitter-off golden cases were byte-identical.

[Matched and eight-workload panels, screen data and hashes](results-2026-12-02/scalar-strip-carry.json)
· [Per-PC counts](results-2026-12-02/scalar-strip-carry-retire.json)
· [Peer service](results-2026-12-02/scalar-strip-carry-peer.json).
To reproduce, generate `previous` and `suite-previous` with the
`d188bfc7d` tools, then `candidate` and `suite-candidate` with the new tools.
Use `--aot --native --no-auto-pgo`, `BENDER_NATIVE_EXECUTORS=1` and
`BENDER_NATIVE_SCALAR_STRIPS=1`, the `run.py` matched inputs for the first
pair, and `../upstream/bender/perf.ben` for the suite pair. In that scratch
directory retain each image's `.c` and `-native/native.c`, plus the matched
`pi.jl`, `pi.lisp` and `pi.js`. Run `python3 -I bench/micro/pi-sum/strip-panel.py
"$RUN"` from the repo root. The runner relinks each pair against one image
and refuses to overwrite an existing panel.

### ARM64 paired-division screen

On the retained `a7dc56425` scalar-strip emitter, the AI-authored
[scratch screen](paired-divide-screen.py) tested two changes inside the
already reserved strip: unroll four scalar iterations, or compute two
binary64 quotients together and add the terms left to right. Disassembly
confirmed `fdiv.2d` in the paired loop and a scalar divide for its tail.
The runtime, serialized image, quantum, and strip boundaries were identical.

| Arm | Warm kernel median | Whole eight-call process | Paired kernel time / previous (95% exploratory interval) |
|---|---:|---:|---:|
| Retained scalar loop | 8.919 ms | 79.1 ms | 1 |
| Four-way unroll | 8.886 ms | 79.3 ms | 0.994 (0.986–1.002) |
| Two-lane divide, ordered addition | 8.921 ms | 79.6 ms | 1.002 (0.994–1.010) |

All 252 timed results matched across 12 order-balanced blocks. Neither
alternative established a speedup, so neither was integrated. This was a
Bender-only screening comparison, not a new Julia parity measurement.
[Raw blocks and disassembly evidence](results-2026-12-02/paired-divide.json).
Reproduce with `python3 -I bench/micro/pi-sum/paired-divide-screen.py
"$PREPARED/candidate" "$NEW_SCRATCH"` on the measured ARM64 configuration.

### Cost of executor counters

The AI-authored [counter screen](counter-screen.py) grouped the pi-sum
executor's six independent thread-local counters into one struct. In
separate readout builds both layouts recorded exactly 201,033 native
entries, 40,205,025 edges, 320,245,081 operations, eight exits to the VM,
and zero fallbacks and continuations. Grouping reduced static indirect
call sites in the ARM64 executor from 29 to one; those sites are spread
across different branches and do not represent 29 calls per entry.

Across 16 alternating pairs, warm medians were 8.268 ms previous and
8.244 ms grouped; process medians were 73.4 and 72.4 ms. Grouping won
8/16 pairs (paired kernel time ratio 0.982, exploratory 95% interval
0.955–1.009). It was not retained. Separately, compiling the same
executor with `-DBENDER_NATIVE_TELEMETRY=0` gave 8.228 ms vs 8.421 ms
with counters (ratio 0.981, interval 0.971–0.991). Turning off observability
is an unscored diagnostic, not a counters-preserving optimization.
All 448 timed answers across the two experiments were exact.
[Raw pairs, build commands and counts](results-2026-12-02/executor-counters.json).

### Uncontested scheduler handoff

The follow-up [quiet renewal experiment](quiet-renewal.md) reduced physical
scheduler returns from ~25,128 to ~415 per pi call, with identical logical
quantum traces. It also counted the VM re-entries that still remain.

The [scheduler driver experiment](scheduler-driver.md) compares returning
to the outer driver after every quantum with reusing its C stack frame for
complete, ordinary scheduling turns. It includes matched Julia timings,
all eight Bender workloads, direct host single-step checks, and a byte
comparison of every parked pi frame.

## Reproduce

Requires the toolchains above and `make NATIVE_EXECUTORS=1`. From the repo
root, choose a fresh `$RUN`. For the historical checkpoint/candidate A/B,
point `--reference-tools` to `tools` extracted from `adaf7bb82`, with its
sibling `src` and `build` linked to the same source and runtime as the candidate:

```sh
mkdir -p "$RUN/reference"
git archive adaf7bb82 tools | tar -x -C "$RUN/reference"
ln -s "$PWD/build" "$RUN/reference/build"
ln -s "$PWD/src" "$RUN/reference/src"
python3 -I bench/micro/pi-sum/run.py prepare "$RUN/pi" --reference-tools "$RUN/reference/tools"
python3 -I bench/micro/pi-sum/run.py panel "$RUN/pi"
python3 -I bench/micro/pi-sum/run.py profile "$RUN/pi"
python3 -I bench/micro/pi-sum/run.py scheduler "$RUN/pi"
python3 -I bench/micro/pi-sum/turn-profile.py "$RUN/turns"
python3 -I bench/micro/pi-sum/turn-profile.py "$RUN/phases" --phases
python3 -I bench/micro/pi-sum/turn-profile.py "$RUN/handoff" --handoff
python3 -I bench/micro/pi-sum/run.py peer "$RUN/peer"
python3 -I bench/micro/pi-sum/run.py native-pgo "$RUN/native-pgo"
```

`prepare` without the historical `--reference-tools` compares the current VM,
ordinary native image and current opt-in strips to the three other runtimes.
`profile` runs **separate warmed processes** using Julia Profile, SBCL sprof,
V8 Inspector and macOS `sample`. `scheduler` is a separate macOS diagnostic.
All scored Bender processes use a 200-credit quantum with timeslicing enabled.
For the two-stage runtime comparison, first prepare with the runtime from
`8d165632a` (before the timer change). After rebuilding the runtime with the
change, `run.py runtime-panel "$RUN/pi"` relinks the saved candidate image and
executor C against the new library and compares it to the untouched image
and Julia. Re-running `prepare` on the latest tree measures both compiler
variants with the latest runtime.

For the opcode-reuse comparison, prepare the matched `strips` image with
`run.py prepare` (no `--reference-tools`) and the full-suite `native-strips`
image with [`../aot/run.py`](../aot/run.py) on the prior `959e29eee` runtime.
Keep each executable and its adjacent generated C. With the candidate
executor-enabled archive built, run:

```sh
python3 -I bench/micro/pi-sum/reentry-panel.py "$RUN/reentry" "$OLD_PI/strips" "$OLD_SUITE/native-strips"
```

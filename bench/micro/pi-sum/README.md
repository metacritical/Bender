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

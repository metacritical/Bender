# Reuse the scheduler's C stack frame

AI-authored native AOT experiment on the retained `a7dc56425` scalar strips,
under user direction. The Julia comparison is warm kernel time; the builds
and exact-output service checks run outside the timing panels.

## What changes on a turn

Normally `bender_loop` calls `bender_loop1`, checks liveness, and calls it
again. After a quantum interrupt the scheduler had already unwound the VM,
published the fiber's state, and queued it at the tail. The prototype
restarts the scheduler's C function at its entry after its poll epilogue
when the queue was empty just before that requeue. It does **not** skip the
queue or either fiber-stack switch. The next turn still expires timers,
drains the inbox, checks quiescence and fairness, pops the actual selected
task, grants the normal budget, and revalidates native execution. If a peer
arrives, the queue decides who runs; the interrupted fiber has no special
right to the next turn. No register state is borrowed across the scheduler
call. The `bender_loop1` entry used by embedding hosts still runs a single
ordinary turn.

Each implementation used the same generated image C, native executor C,
poll credit count (200) and compiler flags in its before/after pair. The
screen alternated all six orders of three arms twice: an unmodified
runtime, the experimental binary falling back to the driver after each
turn, and that **same binary** restarting internally. The follow-up
compared the unmodified runtime, enabled build and Julia over six
position-balanced blocks, then checked all eight Bender workloads in eight
alternating pairs. Ratios and exploratory 95% log-*t* intervals use
within-block times, not a ratio of medians. No comparisons are pooled
across rebuilds.

## First two implementations

| Driver | Previous pi, ms | Candidate pi, ms | Julia pi, ms | Paired candidate/previous | Full-suite printing, candidate/previous |
|---|---:|---:|---:|---:|---:|
| General run-to-completion driver | 8.304 | 7.881 | 4.383 | 0.950 [0.936, 0.964] | 1.021 [1.006, 1.036] |
| Top-level driver, at most eight extra turns | 8.386 | 7.970 | 4.372 | 0.950 [0.923, 0.977] | 1.017 [1.007, 1.029] |

The second version only admits lane zero with no current fiber or nested VM
stack in `bender_loop_fiber`. A restart requires runnable work at the end
of the poll epilogue (so the outer liveness check would continue). Every
ninth uncontested turn returns to the outer driver regardless. Worker and
host entry points keep their ordinary turn boundaries.

In separate counter builds, 201,025 general or 178,689 bounded restarts
were observed per eight-call process; zero when the switch was off.
Restarting won **12/12 same-binary pi pairs** in each version. The bounded
driver also improved full-suite pi sum in **8/8** blocks, but its rebuilt
printing kernel was slower in **8/8**. A separate bounded **same-binary**
suite panel found printing 22.025 ms off vs 22.063 ms on (ratio 1.005,
0.985–1.026), while pi improved 8.249 → 7.769 ms (0.938, 0.922–0.953).
Thus the print regression in the rebuilt executable did not reproduce by
toggling the scheduling decision itself. This does not prove its cause.

The bounded Bender process, including startup, warm-up and seven measured
calls, took 72.6 ms vs 74.6 ms previous and 444.4 ms Julia. Both Bender
images matched all eight return values and 1,177,795 print bytes.

## Checking what a host or peer can observe

* The [embedding check](scheduler-host-check.c) calls public `bender_loop1`
  once at a time and compares all slots, the original PC and remaining
  budget to direct interpreter replay at each of eight quantum yields. It
  collects while the task is queued and checks both direct host interrupt/
  acknowledge/resume and an interrupt posted inside a driven computation.
* The [trace](scheduler-turn-trace.h) records the scheduler ID, original PC,
  frame and stack bounds, remaining credits and ten typed slot values at
  every interrupted pi frame. Number bits are preserved, and the result
  array is compared by contents. The bounded on/off streams were
  **40,205,176 bytes, byte-identical**: 201,003 interrupts at PC 14 and 22
  at PC 18, all with zero remaining credits. The trace is separate from
  timed builds and does not compare process-local pointer addresses.
* The runnable peer and its timer completed during pi in all eight calls.
  The experimental interpreter passed the quantum (16), external interrupt
  (15), scheduler fairness (4), and run-next fairness (24) assertions,
  including cross-lane messages while siblings run.

[General screen and suite](results-2026-12-02/turn-driver.json) ·
[Bounded screen and suite](results-2026-12-02/turn-bounded.json) ·
[Bounded same-binary suite](results-2026-12-02/turn-bounded-switch-suite.json) ·
[Bounded correctness receipt](results-2026-12-02/turn-bounded-checks.json).

## Code placement control

Rather than selecting the best timing block, a third build kept the ordinary
`bender_loop1` implementation and compiled a second copy of its body for
the bounded root driver in a separate Mach-O section. The scratch generator
derives the two copies from the same scheduler source. The first isolated
build improved matched pi **8.281 → 7.960 ms**. Paired printing time was
1.009 [0.988, 1.030] relative to its unmodified runtime. However, Apple's
linker warned that the new section containing unwindable functions lacked
the `pure_instructions` attribute. That build is retained as an
[intermediate layout diagnostic](results-2026-12-02/turn-isolated.json),
not a deliverable. The `--isolated` command marks the section explicitly
as `regular,pure_instructions`.

**Final decision: retain the prototype and measurements, not a production
scheduler change.** The corrected build linked without the section warning.
Matched warm pi was **7.854 ms** vs **8.227 ms** previous and **4.354 ms**
Julia. It won 6/6 paired blocks (candidate/previous 0.956, 0.945–0.967;
candidate/Julia 1.802, 1.783–1.822). Whole eight-call process medians
were 70.9, 71.9 and 426.7 ms respectively. The new section occupied 3,804
bytes; full-suite one-minute load was 2.74–4.09.

| Kernel, eight paired suite blocks | Previous ms | Final prototype ms | Paired time ratio (95% exploratory interval) |
|---|---:|---:|---:|
| Fibonacci | 0.534 | 0.527 | 0.993 [0.980, 1.006] |
| Parse integers | 0.183 | 0.191 | **1.043 [1.024, 1.062]** |
| Mandelbrot | 0.192 | 0.190 | 0.990 [0.964, 1.017] |
| Quicksort | 2.310 | 2.297 | 0.995 [0.983, 1.007] |
| Pi sum | 8.116 | 7.850 | 0.967 [0.958, 0.976] |
| Matrix statistics | 459.664 | 453.332 | 0.985 [0.977, 0.994] |
| Matrix multiply | 164.898 | 163.965 | 1.000 [0.986, 1.015] |
| Print to file | 21.876 | 22.359 | **1.021 [1.005, 1.038]** |

The full-suite process improved 4.034 → 3.968 s, but both regressions
appeared in **8/8** pairs. Neither cut in scope nor section placement gave
a reliable no-regression runtime. The first isolated run's inconclusive
print interval is not a reason to select it. The final build passed the
same host, interrupt, timer, and cross-lane checks, reproduced the same
40,205,176-byte park trace, and matched all eight suite reference values
and print bytes. [Final raw panels, code-section flags, hashes and
correctness checks](results-2026-12-02/turn-code-section.json).

### Does switching on frame reuse itself slow parsing or printing?

**No slowdown was resolved for either kernel in the final executable.**
The [eight alternating on/off pairs](results-2026-12-02/turn-code-section-switch-suite.json)
used the same SHA-256-verified suite image as the rebuilt comparison above,
normal 200-credit scheduling, and all eight workloads. One-minute load was
2.52–3.60. Intervals are exploratory and unadjusted for multiple comparisons.

| Kernel | Reuse off, ms | Reuse on, ms | Paired on/off (95% interval) |
|---|---:|---:|---:|
| Parse integers | 0.1855 | 0.1810 | 0.975 [0.954, 0.996] |
| Print to file | 21.964 | 22.053 | 1.003 [0.989, 1.017] |
| Pi sum | 8.108 | 7.877 | 0.969 [0.950, 0.988] |

Median whole-suite process times were 4.002 s off and 3.975 s on (ratio
0.995, interval 0.989–1.0005). These toggles compare behavior within the
experimental binary; they do not establish what happens when replacing the
existing executable with a rebuilt one.

An [unscored counter witness](results-2026-12-02/turn-code-section-attribution.json)
measured the intervals between suite reports, including warm-up, five timed
invocations and harness/GC work. All eight requeue counts matched between
modes, as did all reference values and 1,177,795 print bytes. Parsing
reused the driver **134 times across six calls**, printing **8,041**, and
pi sum **134,017**. This makes it implausible that parsing's multi-percent
change is simply the per-turn saving observed in pi sum.

The same receipt records linked addresses: `bender_buffer_format`,
`bender_scan_number_base` and the emitted printing executor all moved by
160 bytes relative to the previous image, changing their offset modulo 64
by 32. `run_vm` did not move. These observations establish code placement
changed, **not** that a particular alignment caused a slowdown.

The [three-arm comparison](results-2026-12-02/turn-code-section-three-arm.json)
then ran the previous executable, rebuilt-off, and rebuilt-on in all six
orders. Printing was **21.909 / 22.357 / 22.365 ms**. Rebuilding with reuse
still off cost **2.14%** [1.14%, 3.15%]; enabling reuse in that executable
changed time by **+0.10%** [−1.37%, +1.59%]. For parsing, none of those
contrasts resolved a slowdown. Pi sum was **8.229 / 8.101 / 7.800 ms**;
the enabled/off ratio was **0.960** [0.949, 0.972]. The previous-to-enabled
printing penalty is reproducible without doing any frame reuse. The
original parsing penalty was not reproducible in this panel.

Two extra Mach-O section records (`__sched_trial` for code and
`__init_offsets` for the switch constructor) added 160 bytes to the
header's load commands; `__text` started 160 bytes later. This gives a
specific build change to test rather than guessing at an alignment.

### Keep the existing Mach-O sections

The `--same-sections` control moves the switch read to root-driver entry
and appends the bounded driver functions to the existing `__text_hot`
section instead of creating `__sched_trial`. It retains the same requeue,
poll epilogue, restart limit and public single-turn path. Placement is
checked on the **linked suite executables**: `scheduler-turn-layout.py`
reports section addresses and SHA-256 of selected symbol spans, which
can include trailing padding and relocated instructions. Matching the
start of `__text` alone does not prove that a function is byte-identical.

**Result: keep this version as the opt-in candidate for integration.** It
preserved the previous executable's section set and `__text` start (file
offset 1,992). The printing executor, buffer formatter and number scanner
also regained their previous start addresses; their linked bytes still
differ, and `cfun_string_format` starts 20 bytes earlier. This build tests
both placement and switch initialization, not a single instruction address.

| Comparison | Previous | Candidate | Paired time ratio (exploratory 95% interval) |
|---|---:|---:|---:|
| Matched pi, 6 blocks | 8.230 ms | **7.948 ms** | 0.965 [0.950, 0.980] |
| Suite pi, 8 blocks | 8.260 ms | **7.897 ms** | 0.963 [0.943, 0.984] |
| Suite parsing | 0.1855 ms | 0.1875 ms | 1.005 [0.978, 1.032] |
| Suite printing | 22.124 ms | 22.016 ms | 0.991 [0.980, 1.002] |
| Whole suite process | 4.041 s | 4.005 s | 0.990 [0.981, 0.998] |

Matched Julia took **4.407 ms**: candidate/Julia **1.808** [1.775, 1.843].
Whole eight-call process walls were 72.9 ms previous, 72.2 ms candidate,
443.5 ms Julia. No workload showed a resolved slowdown in this panel; this
does not rule out smaller regressions. Suite one-minute load: 3.23–4.60.
The same-binary pi screen favored reuse in 12/12 blocks. Both suite arms
matched all eight values and 1,177,795 print bytes, and the quantum,
interrupt, fairness, queued-GC, peer and host checks passed. The parked-state
stream was byte-identical to the earlier 201,025-interrupt trace.
[Full panels, executable layout and correctness checks](results-2026-12-02/turn-same-sections.json).

The earlier rejection applies to the new-section builds. This existing-section
version is a scratch ARM64 macOS prototype; the production driver and its
defaults were unchanged at that stage.

### Integrated opt-in

The AI-authored implementation uses `src/core/ev_turn_body.inc` for both
the ordinary public turn and the bounded driver. The ordinary expansion
preserves the previous C body byte for byte after removing the
specialization-only preprocessor blocks. `ev_root_driver.inc` places the
extra functions after the existing core in the amalgamation. Build with
`make NATIVE_EXECUTORS=1 ROOT_TURN_REUSE=1`; set `BENDER_ROOT_TURN_REUSE=1`
when running an AOT executable linked against that runtime. Exactly `1`
selects the feature. Without the build option the private driver is absent;
without the runtime setting an enabled build takes the ordinary path. The
Meson build option is `-Droot_turn_reuse=true`.

Against the actual Make archives, full-suite pi sum fell from **8.316 to
8.067 ms** (8/8 blocks, paired ratio 0.966, exploratory 95% interval
0.957–0.975). In the standalone three-arm panel it fell **8.383 → 8.153
ms**; Julia was **4.377 ms**. The standalone incremental interval included
no change (0.980, 0.952–1.008). Whole eight-call process medians were
75.5, 74.2 and 456.2 ms respectively. Neither printing nor parsing had a
resolved regression in the eight-workload panel. Both images produced all
eight reference values and exact print bytes. A separate count build recorded
0 restarts with the option unset or `0`, and 178,689 with `1`. On/off park
traces were byte-identical to the previously checked 40,205,176-byte
reference, and direct host, queued-GC, interrupt/ack and peer checks passed.
[Integrated timing, linkage, checks and hashes](results-2026-12-02/integrated-driver.json).

For the archive comparison, save the previous revision's
`build/libbender.a` from `make NATIVE_EXECUTORS=1`, then save the integrated
archive from `make NATIVE_EXECUTORS=1 ROOT_TURN_REUSE=1` separately. With
the same generated pi and suite sources as below, run:

```sh
python3 -I bench/micro/pi-sum/integrated-driver-panel.py \
  "$NEW_OUT" "$PI" "$SUITE" "$OLD_ARCHIVE" "$OPT_IN_ARCHIVE"
```

## Reproduce

For the historical scratch transformer commands below, use the
pre-integration `69672fed8` runtime amalgamation (the integrated tree
already contains the second turn body). On the measured ARM64 macOS setup,
use the executor-enabled build, retained
matched `candidate` and `suite-candidate` from the scalar-strip panel
(including adjacent generated C and `pi.jl`), and a `peer` image from
`run.py peer`. Use a new private destination for each screen:

```sh
python3 -I bench/micro/pi-sum/scheduler-turn-screen.py "$PI" "$OUT" --bounded
python3 -I bench/micro/pi-sum/scheduler-turn-screen.py "$PI" "$OUT" --followup-suite "$SUITE"
python3 -I bench/micro/pi-sum/scheduler-turn-screen.py "$PI" "$OUT" --switch-suite
python3 -I bench/micro/pi-sum/scheduler-turn-check.py "$PI" "$PEER" "$OUT"
```

On a completed `--isolated` build, `scheduler-turn-attribution.py "$OUT"`
builds and runs the separate counter witness; `scheduler-turn-screen.py
"$PI" "$OUT" --three-arm` balances previous, experimental-off, and
experimental-on within the same six full-suite blocks.

Omit `--bounded` to reproduce the first screen. `PI_FUSE_TURN` is a private
switch in scratch-built binaries only. Use `--isolated` in place of
`--bounded` for the isolated code-section build. Its `switch.o` can also
be linked into a separate experimental AOT executable using the existing
image and executor C, as the `links` records show. Compilation is offline;
the resulting executable does not launch a compiler.

For the no-new-section control use `--same-sections` in place of
`--isolated`, then run the same follow-up suite and correctness commands.
`python3 -I bench/micro/pi-sum/scheduler-turn-layout.py "$OUT/followup"`
prints the binary layout comparison without launching either image.

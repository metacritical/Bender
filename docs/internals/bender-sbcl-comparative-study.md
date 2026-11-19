# Bender–SBCL comparative study: six code shapes and native coverage

**AI-authored study, source, instrumentation and analysis; user-directed.**
Baseline/current code7645d666 on one ARM64 macOS host; SBCL2.6.10. This report
expands the earlier single weighted microbenchmark. It does not rerun frozen
S5 or claim a global language ranking. No runtime optimization was added to
improve results during the study.

## Answers to the user's questions

1. **Yes: six matched code shapes were compiled and measured**, including
   source `for`, nested loops, branches, division, helper calls, and a
   Benchmarksgame-order Mandelbrot grid. This is a controlled kernel study,
   **not timing all original Benchmarksgame applications end to end**.
2. Actual bytecode words, raw native machine bytes, address ranges, generated
   code, instruction counts and disassemblies are retained. Compilers do not
   produce identical bytes: 'byte-to-byte' here means auditable exact bytes
   and sizes, not binary equality between different languages/ABIs.
3. SBCL was faster in **all six paired cases**. Ordinary Bender frame executors
   still pay repeated guards/frame-slot operations. Calls also cross VM call
   boundaries even when callee bodies execute natively.
4. **New implementations are not new coverage:** four guarded arithmetic
   bytecodes and one exact weighted-loop resident specialization were added.
   The normal-generation census found **zero additional Tier-A kernels,
   zero additional frame executors, and zero generated resident weighted
   regions in these tested sources**. The six study functions are benchmark
   subjects, not six newly implemented optimizations.
5. A source-metadata mismatch explains the resident coverage gap on this host.
   The earlier1.864× explicit-descriptor result remains valid, but **normal
   source-AOT resident deployment was not demonstrated**; see correction below.

## Fixed workloads and comparability

All six public functions take double-valued n and scale and return a number.
Bender `for` lowers to its numeric loop; SBCL induction variables are explicitly
DOUBLE-FLOAT, not an integer shortcut. Scale=.25 throughout. No FMA is present
in any of the eight definitions (six kernels/two helpers).

| Case | n | Calls | Work unit | Main work |
|---|---:|---:|---|---|
| for reduction | 1,000,000 | 10 | 10M loop iterations | total += i*scale |
| nested reduction | 256 | 20 | 1,310,720 inner iterations | total += (i+j)*scale |
| branch reduction | 1,000,000 | 10 | 10M iterations | add in first half, subtract in second |
| harmonic division | 200,000 | 10 | 2M iterations | total += (1/(i+1))*scale |
| rational helper calls | 128 | 20 | 327,680 helper calls | spectralnorm-shaped A(i,j), nested loops |
| Mandelbrot grid | 200 | 3 | 120,000 pixels |50-update cap, post-update escape>4 |

The rational denominator preserves explicit grouping; Mandel coordinates
multiply then divide (no precomputed step), capture old squares, update both
components, then test escape. Exact per-call and accumulated checksum bits
match across languages at all declared inputs. Ten preselected Mandel points,
including near-boundary coordinates with binary64 input bits retained, also
match. The main Mandel work unit is a **pixel**, not a fixed-count iteration.

SBCL uses speed3/safety3 and NOTINLINE helpers; FASL compiled outside trials.
Actual code keeps helper calls. The frozen Mandel source includes a generic
TWO-ARG-= helper-result comparison; it was not tuned away after inspecting
code. SBCL exactly strength-reduces `/2` to `*.5` and `2*x` to `x+x` where
applicable; sources match finite results, not literally every machine opcode.
FP exception masking and scheduler differences are disclosed below.

## Time results

**Eight alternating native-Bender/SBCL pairs per case**, one excluded warmup
per language/case. No retries, exclusions, selected fastest observations or
workload-size adjustments. Each cell below is the median inner interval;
the final column is the reciprocal of the paired geometric SBCL/Bender ratio,
not necessarily the quotient of the two medians.

| Case | Bender frame-native median | SBCL median | Bender/SBCL elapsed, paired geometric |
|---|---:|---:|---:|
| for reduction | 41.196ms | 10.432ms | **3.75×** |
| nested reduction | 5.895ms | 1.435ms | **4.15×** |
| branch reduction | 46.081ms | 12.167ms | **3.84×** |
| harmonic division | 10.999ms | 2.010ms | **5.38×** |
| rational helper calls | 12.385ms | 6.020ms | **2.04×** |
| Mandelbrot grid | 32.208ms | 9.508ms | **3.18×** |

Paired SBCL/Bender elapsed ratios and within-sample bootstrap95% intervals:

| Case | Ratio | Interval |
|---|---:|---|
| for | .266349 | [.221486,.328974] |
| nested | .240907 | [.230313,.250643] |
| branch | .260308 | [.254641,.265189] |
| division | .185885 | [.181127,.191112] |
| calls | .491064 | [.462761,.525744] |
| Mandel | .314240 | [.289090,.347185] |

These are fixed-executable, one-host sample intervals, not machine-population
confidence or universal compiler superiority. The for-case outliers61.750ms
Bender and20.808ms SBCL are retained. Small nested/division intervals warrant
caution: do not adaptively enlarge them or treat process startup as kernel work.

### Interpreter observations (descriptive only)

The same Bender executable/source was also run once per case with **zero native
registration/activation**, at exactly the same arguments/call count. Those
six observations are correctness/native-off gates, **not an eight-pair
interpreter performance experiment**:

| Case | Single interpreter interval | Whole-process instructions |
|---|---:|---:|
| for |113.564ms|1,348,726,505|
| nested |16.866ms|247,400,940|
| branch |173.963ms|1,983,573,704|
| division |30.760ms|390,396,426|
| calls |16.490ms|244,134,515|
| Mandel |88.801ms|1,200,385,955|

Do not quote ratios from these single observations as stable VM/SBCL speedups.
Notably the calls-case native run retires more total instructions than this
single interpreter observation while running in less inner elapsed: instruction
counts, time and cycles are not interchangeable, and execution paths differ.

## Measured retired instructions

These are **whole-command** `/usr/bin/time -l` retired-instruction medians.
They include source parsing/runtime startup for Bender and core/FASL loading
for SBCL, plus wrappers, printing and teardown. They are not isolated hot-body
PMU counts, and no startup subtraction was performed.

| Case | Bender frame-native instructions | SBCL instructions | SBCL/Bender paired ratio |
|---|---:|---:|---:|
| for |883.58M|163.64M|.184412|
| nested |175.30M|109.82M|.624706|
| branch |1,147.60M|184.46M|.160787|
| division |251.98M|121.03M|.488910|
| calls |309.02M|146.02M|.479441|
| Mandel |668.89M|176.05M|.263741|

For example, the for workload's10Miterations normalize these whole-process
medians to **≈88.36 Bender versus≈16.36 SBCL instructions/iteration**. This is
not inconsistent with the prior100M-iteration weighted result≈30vs7: this
study executes the ordinary, nonresident source executor and has different
startup amortization. Never compare these numbers as if only the loop body
changed or as per-op expansion factors.

Whole-process cycle ratios also expose the scope difference: SBCL/Bender
cycles are **1.959 for nested,1.468 for division,1.574 for calls**, despite
SBCL's faster inner intervals. Startup/wrapper work and clock/counter scopes
matter; those data are retained and do not establish slower SBCL hot loops.
All raw cycle/resource fields and18computed summaries are in the evidence.

## Exact generated bytes and total static symbol instructions

Bender bytecode bytes=wordcount*4; this is not native machine-code size.
Bender native sizes below are exact **linked executor symbol ranges**, covering
all success/guard/fallback/entry paths, excluding shared VM/poll/TLS/trampoline
and pure-C helper code. SBCL sizes are exact parsed machine instructions in
**XEP argument-check prefix + native body**, excluding its pre-XEP constant
area/code-object metadata/alignment/shared callees. Different ABI obligations
mean these are scoped function footprints, not whole-runtime memory ratios.

| Definition | Bender bytecode words / bytes | Bender executor bytes / static instructions | SBCL XEP+body bytes / static instructions | SBCL body alone bytes |
|---|---:|---:|---:|---:|
| study-for |9 /36|572 /143|216 /54|132|
| study-nested |16 /64|784 /196|244 /61|160|
| study-branch |16 /64|840 /210|244 /61|160|
| study-div |12 /48|588 /147|232 /58|148|
| study-call |18 /72|1,412 /353|516 /129|424|
| study-mandel |27 /108|1,896 /474|560 /140|464|
| study-rational-a |9 /36|708 /177|224 /56|140|
| study-mandel-iter |22 /88|1,076 /269|272 /68|188|

**Static symbol totals are NOT instructions per iteration.** Raw `.bin` files,
virtual/file ranges, hashes and disassembly prove every byte count. Bender
linked machine slices were independently reconstructed from Mach-O load
commands; instruction rows*4 exactly equal all8ranges. SBCL text.bin has32bytes
before XEP and code-area includes trailers/alignment: neither is mislabeled
as machine bytes or double-counted with XEP/body.

### Actual for-loop continuing path

Successful finite numeric Bender `study-for` iteration with a taken backedge:
**62 executor instructions plus the external poll/TLS body**, versus SBCL's
**6 instructions**. Independently verified exact addresses:

- Bender0x1000019b4..0x100001a00:20instructions;
- taken branch to0x100001970:1instruction;
- taken true branch to0x100001a14..0x100001ab4:41instructions;
- last `cbz` branches back after poll returns zero.

Disjoint Bender breakdown:

| Purpose | Instructions |
|---|---:|
| VM-slot loads/stores (7loads,4stores) |11|
| Seven operand number guards, five instructions each |35|
| Bound comparison, multiply, accumulation, induction add |4|
| Constant1.0 materialization |1|
| Boxed Boolean construction/truth-tag handling |7|
| Poll-site moves/call/result branch |4|
| **Total caller-side continuing path** |**62**|

The repeated slot traffic is not a stack spill; no per-iteration stack spill
occurs on that route. Poll callee/TLS instructions and one-time entry/exit are
additional. SBCL's6 are FMUL,FADD,FMOV1,FADD,FCMPE,BMI. Both arithmetic cores
are register operations, but ordinary Bender reloads/checks/boxes each bytecode
operation. The **earlier8-instruction resident Bender path is not selected
by normal source generation on this host**; do not silently substitute it here.

Other SBCL path counts: nested inner7plus separate outer transition;
branch first-half8/second-half9; division10; Mandel-iter continuing nonescape19,
escape13then return. These exclude their boundary machinery and are not one
universal iteration path. Remaining Bender paths have guards/nesting/calls;
only the for path was enumerated exactly. Full static totals above are supplied
rather than inventing per-iteration counts for variable control flow.

## Native execution and call/return boundaries

This harness explicitly registers exact descriptors from the **same loaded
source functions**, not assembler copies. All eight live definitions match
and attach, with registry empty and no Tier-A replacements. Interpreter mode
asserts none attached/native_possible0. Timed binary telemetry is off; a
separate telemetry build proves active definitions/ops and boundary behavior.

- for/nested/branch/div execute numeric loop regions, no fallback; only top
  return boundary exits10/20/10/10. Division remains native through committed
  S4b, not an interpreted division per iteration.
- calls:327,680rational helper native entries/returns; parent327,700entries.
  Call sites exit at original JOP_CALL53, VM dispatches function-frame entry,
  helper body executes natively and return trampoline chains back. Do not
  label the helper body interpreted or the call chain uninterrupted-native.
- Mandel:120,000helper native entries/returns; parent120,003entries. Same
  VM-dispatched call boundary, helper body native. No continuation edge
  metadata was provided by the controlled emitter.
- All descriptor fallbacks0 on fixed inputs. Helpers' boxed return/VM-frame
  behavior differs from SBCL, whose safety3 noninline calls allocate boxes:
  two16-byte double args + one16-byte return per rational invocation, plus
  spills/result checks. Mandel similarly retains boxing/generic equality.

Controlled helper admission uses structural leaf eligibility, not ordinary
profile-count/ABI policy. **This does not claim default AOT selects the same
8descriptors.** Ordinary generation is separately inventoried below.

## How many new kernels were introduced?

Three distinct units must not be conflated:

| Unit | Implementation change | Observed added normal-generation coverage here |
|---|---|---:|
| Guarded arithmetic bytecodes |4 spellings/opcode handlers, compatibility throughout native consumers|not kernels|
| Exact resident-loop specialization |1new recognizer/emitter for weighted9PCshape|0source matches on this host|
| Tier-A native kernels / frame executors |existing generator reused; no new general generator tier|0additional manifests in census|

Same current runtime, baseline74c7ed76 tools vs current7645d666 tools,
unprofiled, BENDER_CODEGEN_TYPED_NUM=0 for old-reader compatibility, executor
emission enabled. Current weighted specialization requested1; baseline0.
No benchmark was executed in this census; source retention uses compile-only
call roots. Therefore this isolates compatible tools emission, not a rebuilt
historical compiler or historical performance.

| Input | Baseline Tier-A / executors | Current Tier-A / executors | Delta |
|---|---:|---:|---:|
| Benchmarksgame spectralnorm |1 /3|1 /3|0 /0|
| Benchmarksgame nbody |0 /5|0 /5|0 /0|
| Benchmarksgame mandelbrot |0 /1|0 /1|0 /0|
| Benchmarksgame binary-trees |0 /1|0 /1|0 /0|
| Benchmarksgame fannkuch |0 /2|0 /2|0 /0|
| Original weighted source fixture |0 /1|0 /1|0 /0|
| Six-case study entry |1 /7|1 /7|0 /0|

Spectralnorm Tier-A kernel is A; study Tier-A kernel is study-rational-a.
All14baseline/current emitter runs succeeded. Existing sum-template matches
and new weighted matches are zero in these sources. Totals across files count
emission instances, not globally unique kernel identities.

### Resident deployment gap and correction to prior evidence

On this host, source functions have flags0x60dc0000, including HASENVS0x400000
with zero captured environments. `compile_funcdef.c` allocates environments
with count0 and sets HASENVS based on non-NULL pointer; libc malloc(0) may
return non-NULL. The weighted matcher permits mask0x609cffff and rejects that
bit even though its environment-count check accepts empty[]. Assembler fixtures
leave the zero-length pointer NULL. Thus **source-word equality did not prove
metadata equality**. Default-current additional probe also yields resident0,
not an artifact of the census's typed-off switch.

The earlier1.864× result and30vs7SBCL comparison remain valid for the pinned
**explicit assembled-descriptor resident microbenchmark**, but the earlier
AOT entries/ops only prove a generic executor ran, not the resident path.
Prior reports now include that correction. No matcher/runtime patch was made
to improve census numbers. A later production fix would need its own review,
source-path activation tests and explicitly separate measurement—not relabeling
this study as coverage success.

## Method, raw evidence and limitations

- Exact protocol/inputs: [bender-sbcl-study-protocol.md](bender-sbcl-study-protocol.md),
  [bender-sbcl-study-inputs.json](bender-sbcl-study-inputs.json).
- Code: study/bench-study-kernels.ben, bench-study-sbcl.lisp,
  bench-study-bender.c, bench-study-emit.ben, bench-study-build.sh,
  bench-study-correct.py, bench-study-run.py, bench-study-codebytes.py,
  bench-study-census.py. These are AI-authored measurement artifacts.
- Source/FASL compilation, parsing and registration are outside inner timers;
  Bender resets/resumes/result checks/per-call-bit writes/checksum additions
  are inside; SBCL native calls/return checks/checksum are inside. Process
  counters include all startup/core/source/FASL/printing/teardown. SBCL command
  uses env+launcher, Bender uses direct executable. Different ABI/startup costs
  are not subtracted or disguised as hot-body PMU counts.
- Bender clock CLOCK_MONOTONIC; SBCL internal-real-time1Munits/s converted to ns.
  Quantum0 Bender still polls backedges; SBCL code has its normal compiler
  interrupt/boxed-return behavior, not equal interruption latency. No unchecked
  global math or safety0 policy was introduced; SBCL masks selected traps on
  finite fixed inputs, which is not universal IEEE/NaN/scheduler equivalence.
- All114children (96paired+12warm+6interpreter) exited0 with matching checksums.
  Independently audited every raw record/counter, fixed order,31frozen hashes,
  all18statistical summaries and10point witnesses. No benchmark execution by
  reviewers and no unreported omissions. Compilation/census-driver failures
  before gates are retained; no failed timed child was retried.
- Failed first harness build (missing newline/pure-cfun declarations) was fixed
  before gates without changing kernels. A temporary SBCL local declaration
  change was rejected/restored exactly before any recompile/trial; only the
  original frozen source/FASL was used. No post-result optimization/tuning.
- No claim for full original spectralnorm/nbody/fannkuch application timings,
  arrays/GC-heavy allocation workloads, portability beyond the tested target,
  or general SBCL/Bender superiority. This matrix identifies gaps to pursue;
  it does not establish new native coverage.

Durable [bender-sbcl-study-evidence](bender-sbcl-study-evidence/) contains exact
bytecode binarywords, linked native `.bin`/disassembly, SBCL XEP/body `.bin`,
raw114stdout/stderr/status files, paired records, per-case summaries, source/
product provenance, correctness/activation, census and hashes. Private fullroot
`/tmp/bender-sbcl-study-BVzl7x2T`; frozen manifest SHA
`c23a32749c020377dd7a898f8098fce24dc9b7ae7abbfc13e13f4d7490d32a99`.
Bender timing binary SHA
`d39ddd5cb34e1187601ef6e367ce87d5a1363daca220846f5ce8a6da1d734f77`;
SBCLFASLSHA`7139a9c98978fefaaa4c3277e99ee2a73c9373a62f46cf50c8f3ae3a3d33c34b`.
No runtime change, commit or push was performed in this study.

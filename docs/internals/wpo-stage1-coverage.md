# Stage 1 capability review

This AI-authored review follows the user's two capability lists. It
tracks Stage 1 implementation separately from the historical assessment. The assessment
and recommendations remain unchanged. **Implemented** refers to the
stated Bender scope. **Partial** means some programs use the mechanism,
with the remaining boundary shown. **Open** indicates a missing general
facility even where a local counterpart exists. No rating implies parity
with SBCL or a measured speedup.

The [recommendation update](wpo-stage1-recommendation.md) explains which
changes improved application timings and how the evidence affects priorities.
The [Stage 1 execution plan](wpo-stage1-execution-plan.md) sets the next
implementation steps and the correctness and performance checks for each.

## Acceptance criteria for the shared pipeline

The user set this implementation order. Each stage should feed the next
through shared analyses, with benchmark workloads used for qualification:

1. Capture semantic SSA, including loops and backedges, at original compilation.
2. Solve whole-program types, effects, escapes and aliases to a fixed point.
3. Choose storage across joins and calls, with explicit conversions and ABI constraints.
4. Inline CFGs with effect checks and recovery information.
5. Use interprocedural lifetimes for stack placement and allocation elimination.
6. Lower to machine IR with CFG liveness, register assignment and spilling.
7. Share typed lowering and recovery across ARM64, x86-64 and portable C.

Before promoting a capability, identify the general pass and its supported
program structures, show production integration, verify correctness and
fallback, demonstrate actual execution, and measure representative workloads.
Record planning, emitted code, execution counts and elapsed time separately.
An isolated test or benchmark improvement cannot establish completeness.

## What changed inside the partial ratings

The two lists ask different questions about some of the same code.
For example, a guarded integer loop advances both unboxed arithmetic
and numeric specialization. The 25 ratings count capabilities that meet
their acceptance criteria. They do not measure the fraction of compiler
work completed.

This AI-authored breakdown separates what the compiler can infer from
what an application actually runs. A **boxed** value uses the VM's
general tagged format. A **private call** lets a verified caller and
callee agree on a different format for particular arguments or results.

| Mechanism | What the compiler can do | Evidence and remaining boundary |
|---|---|---|
| Types, effects and aliases | `early-inter-flow` revisits call targets, parameters and results until they agree. It widens facts when an entry opens or an unknown effect appears. | The solver works within one captured batch. External callers and mutable aliases can invalidate a narrow assumption. |
| Storage at joins and calls | `early-global-storage-cut` prices boxing and unboxing across incoming branches, calls and returns. The optional Boolean and signed refinements propagate through eligible components. | The fallback cut is boxed or binary64. The portable backend rechecks each narrower choice. Array entry guards still need a separate proof over slot SSA. |
| Guarded array loops | The slot planner propagates operand requirements around backedges. The generated helper stages writes until it can commit. | At `ebf80055b` the read-only control committed 600,000 calls. Of 14 application builds, zero emitted that path and one emitted a mutable call. This count measures those passes only. |
| Checked integer arithmetic | `slot-storage-i32` verifies operand and result widths, including every incoming branch. The helper checks conversions and overflow. | The `66d1cb817` Fannkuch 10 probe committed 3,628,791 integer calls. Its caller still uses the VM format. Multiplication and division keep the binary64 path. |
| Escape analysis and scalar replacement | Lifetime proofs can replace local pairs and selected small arrays with individual fields. | The [joined-pair control](../benchmark-archive.md#length-after-a-branch) recorded 600,000 private-stack hits. Shared objects with observable identity or unknown writes still require materialization. |
| Machine code and recovery | ARM64 and SysV x86-64 use linear scan for supported scalar regions. Portable C can publish a complete frame at selected loop exits. | A physical managed call also needs a description of every live GC reference and an exact place to resume after each committed effect. Scalar loop recovery alone cannot supply that. |

### Call selection in the 14 application entries

The AI-authored `early-call-dispatch` pass separates a known function's
identity from eligibility for private arguments and results. The global
cut prices transfers from that decision. The signed and predicate passes
only connect private edges, and private lowering checks each decision
against the current row. A full plan must still agree with fresh input
facts. A profile carrying only weights and an input basis has no dispatch
decisions to reuse.

At `200067fba` the AI-run census verified 61 of 88 bodies (4,505 rows).
The additional bodies since `bcc0557f0` were FASTA `cumulative`, revcomp
`make-complement-table`, K-nucleotide `main` and regex-redux
`count-patterns`. The global plan kept 51 known lexical calls boxed
because their targets had unknown effects. The other 438 calls had no
proved lexical target or supported builtin proof. All 189 WPO suites
passed; five standalone module imports produced the same next gensyms
as the checkout before adding the dispatch pass.

At `0cabc6236`, capturing binary `%`, `mod` and `div` as opaque calls
also admitted FASTA `emit-repeat` and extended LRU `main`. The benchmark
entries then had **63 verified bodies, 4,782 SSA rows and 522 calls**.
All 63 entries were open and had unknown effects. Both storage policies
chose the same 53 boxed lexical calls and 469 generic calls. Neither
chose a private call. Of 300 arithmetic sites, 97 had numeric proofs.
The ordinary plan kept all rows boxed. The loop experiment selected
299 numeric rows including 48 arithmetic sites, nominated 156 separate
guarded candidates and emitted 45 guarded spans. Neither emitted a
complete machine frame in these applications. These are static counts.

Of 25 compiler refusals, five each concerned calls, lexical bindings
and special forms, four concerned destructuring, and two each concerned
mutable captures, constructors and control conditions. The indexed
operation analysis can still recognize individual receiver uses inside
a body with an opaque interface.

Run the following with Python 3 and a native executor build on macOS
ARM64. Use a fresh directory per run and check the version before testing.

```sh
make clean
make NATIVE_EXECUTORS=1 all
build/bender -v
make NATIVE_EXECUTORS=1 test-wpo-semantic-coverage ARGS="--out ../baseline"
make NATIVE_EXECUTORS=1 test-wpo-semantic-coverage ARGS="--local-numbers --loop-numbers --aot-local-numbers --out ../panel"
```

The local archive `Benchmark-results/bender-dispatch-0cabc6236.zip`
contains 348 byte-checked files including these two censuses and the
[string-key work probe](../benchmark-archive.md#k-nucleotide-allocation-and-table-work).
SHA-256: `d807ca30eca88423b4e20025b68c10eda28a39e5d9bb1658d2429b9b35fa8b0f`.

Runtime tuple capture at `fda3dbe4e` admitted regex-redux `main`,
bringing coverage to 64 bodies, 4,878 rows and 541 calls. At `a29dcf921`
the all-edge numeric solver proved that two of the 53 known lexical
calls return numbers when they complete normally. Both are in Fannkuch:
`count-flips` and `fannkuch-core`. Their effects and boxed calling
conventions were unchanged. The 488 generic calls had no numeric proof.
The optional loop plan selected 309 rows and 50 of 300 arithmetic sites,
up from 299 and 48. The two new selections were the multiply and add at
SSA IDs 92 and 93 in `fannkuch-core`. The solver proved 99 arithmetic
sites overall. Emission stayed at 45 guarded spans and zero complete
application machine frames. The [entry timings](../benchmark-archive.md#entry-checks-for-nonallocating-signed-writers)
isolate the runtime admission change; they do not measure a speedup from
this analysis. Both archives listed in the [progress record](wpo-spec-progress.md#admission-of-nonallocating-signed-writers)
include the corresponding baseline and optional censuses.

At `66f103330` the AI-run census verified 68 of 88 bodies (5,253 rows).
The running closure became a boxed `:self` in `bottom-up-tree`,
`item-check` and `serialize-into`. Its identity remains dynamic. All
595 calls still had boxed interfaces: 540 generic and 55 known lexical
targets. Of 307 arithmetic sites, 99 had numeric proofs. The ordinary
cut selected zero raw arithmetic operations. The experimental loop
cut selected 342 numeric rows including 54 arithmetic operations;
emission found 45 local spans and zero complete application frames.

The same census tested a separate guarded array variant per body.
203 calls had conditional array decisions (135 invocations, 48 stores,
nine lengths, seven `get` and four `in`). They overlap ordinary calls.
Only `count-flips` passed the independent signed slot plan, with two
array guards and nine operations. Of the remaining bodies, 36 lacked
guards, 28 had unresolved calls, two needed unsupported literal pools
and one needed an unsupported opcode. This census did not enable
optional math or multiple writers. It measures eligibility only.

`Benchmark-results/bender-key-lifetime-66f103330.zip` retains both
censuses and the [allocation probe](../benchmark-archive.md#k-nucleotide-allocation-and-table-work).
SHA-256: `b3beb00f36ee04791474e5554d0b9e68295360fabc4f8d296ccfb3a1b71d5b06`.
The archive retains three failing suites. Unused self declarations
shifted pair-count binding IDs, and two suites still expected fully
supplied optional calls to refuse capture. This revision is diagnostic.

At `fad5b6233` the AI-run census verified **73/88 bodies** with 5,783
rows and no verifier refusals. The 15 compiler refusals comprised four
calls, five lexical bindings, two mutable owners, two constructors and
two special forms.
All 617 interfaces remained boxed (555 generic, 62 known lexical).
102 of 326 arithmetic sites had numeric proofs. Ordinary selection chose
zero raw arithmetic sites; the experimental cut chose 56. The independent
array planner accepted `count-flips` and JSON `skip-ws`. The latter
requires an array guard; real JSON input need not pass it.

Add `--machine-captures` to the optional panel above to reproduce
46 local spans, 45 guarded loop spans and one emitted `mandel-iter`
frame (11 recovery slots). The ordinary panel emitted zero frames.
[Separate execution probes and timings](../benchmark-archive.md#captured-machine-frames)
show why this does not justify a default change.

At `5b50caeed` the AI-run census verified **78/88 bodies** with 6,093
rows and zero verifier refusals. FASTA `gen-random` and `flush-out`
now retain live environment reads and writes. A returned assignment
includes the VM's second load. Mandelbrot `main`, LRU `lcg-next` and
JSON `utf8-push` preserve one-sided immediate shift dispatch, including
the distinct error when a method is missing. These additions leave
all 637 call interfaces boxed (572 generic, 65 known lexical).

Of 349 arithmetic sites, 108 had numeric proofs. The ordinary global
plan selected zero raw operations. The optional panel selected 63 and
emitted 47 local spans, 46 guarded loop spans and the same one captured
frame. Two complete array plans passed. The remaining compiler refusals
were three deferred mutable reads, two mutable owners, two constructors,
two special forms and one call. These counts measure static coverage.
The partition regression on this revision still failed because a test
assertion prevented capture of the enclosing function.

At `65cefcb0e` the AI-run census verified **81/88 bodies**, 6,217 rows
and zero verifier refusals. FASTA `emit` and JSON `parse-array` and
`parse` now represent the actual load of a shared mutable value after
argument evaluation. A late load must be the sole first input of its
consumer in the same block, with a matching emission cursor. The
compiler still refuses ambiguous reads. The linked partition check
passed after isolating independent lexical strip requirements.

All 649 calls still crossed boxed interfaces (584 generic, 65 known
targets). The 354 arithmetic sites had 108 numeric proofs, zero ordinary
raw selections and 63 optional selections. Two array plans passed.
The optional panel emitted 47 local spans and one captured frame.
The seven compiler refusals cover two mutable owners, two constructors,
two special forms and one call. These additions do not change the ratings.

### Shared private calling convention

The AI-authored `early-private-abi/project` pass takes one fresh storage
selection and maps it to the machine arguments and result of each
reachable function. Closed recursive groups and guarded lexical calls
now use the same rules for parameter positions, the boxed callee,
numeric operations and unboxing at specific operands or normal returns.
An unresolved call gets no private calling convention. Guarded owners
still check closure identity and account for constructor effects.

`make NATIVE_EXECUTORS=1 test-wpo-global-call` checks these decisions
against actual machine CFG operands, including a mutually recursive
group and two calls to a child with different result conversions.
The AI-authored signed refinement uses `BENDER_WPO_GLOBAL_I32=1` and
`BENDER_WPO_MACHINE_I32=1` together. The public numeric entry still
accepts binary64. It rejects fractional values, negative zero and
values outside the signed 32-bit range before narrowing. A private
caller and child can pass signed arguments and return a signed result.
Checked addition and subtraction require round-to-nearest. An overflow
must leave the caller's arguments, FP status and remaining quantum
available for replay. The independent Boolean refinement uses
`BENDER_WPO_GLOBAL_PREDICATES=1` and `BENDER_WPO_MACHINE_PREDICATES=1`.
Both refinements are off by default.

### Why a faster loop can still have a boxed caller

The AI-authored `BENDER_WPO_RESULT_REGIONS=1` experiment projects a
successful scalar call into the caller's slot SSA. It considers the next
24 original instructions, stops before backedges, calls and unsupported
effects, and retains all slots for debugging and recovery. A join can keep
a number or Boolean only if every incoming representation agrees. Otherwise
the incoming paths publish their values into the original boxed slot.
After an array helper commits, an operand refusal resumes at that operand's
instruction. An overflowing operation publishes its result and continues
at its successor. Neither path repeats the call. Existing numeric call
chains retain priority. The switch is off by default.

For the linked checks use an ARM64 or x86-64 macOS/Linux host with Python 3,
a C toolchain and the native runtime. For the canonical N-body benchmark,
use macOS ARM64 with Xcode command line tools and a fresh output directory:

```sh
make NATIVE_EXECUTORS=1 clean
make NATIVE_EXECUTORS=1 -j6 all
build/bender -v
make NATIVE_EXECUTORS=1 test-wpo-shared-arrays
make NATIVE_EXECUTORS=1 test-wpo-length-coverage ARGS="--shared --out ../array-emission"
make NATIVE_EXECUTORS=1 bench-wpo-array-math ARGS="--out ../array-nbody"
python3 -B bench/wpo_array_math.py --verify ../array-nbody --csv ../array-nbody.csv
```

The emission census counts generated sites. The AI-authored benchmark
checks canonical outputs, linked ARM64 branches and untimed commit counters
separately from eight balanced timing blocks. It compares ordinary WPO,
shared arrays with exact math, the same flags plus multiple writers, and C.
The result-region experiment stays off in that comparison.

On the same clean macOS ARM64 build, use the following independent
comparison for Fannkuch. Both experimental arms use shared signed array
storage. Only the last Bender arm enables caller result regions.

```sh
make NATIVE_EXECUTORS=1 bench-wpo-array-write ARGS="--regions --out ../result-fannkuch"
python3 -B bench/wpo_array_write.py --regions --verify ../result-fannkuch --csv ../result-fannkuch.csv
```

Use `--regions-f64` in place of `--regions` in both commands with
fresh paths to compare binary64 helpers. Use the following commands
for the paired emission census and a separate dense-array comparison:

```sh
make NATIVE_EXECUTORS=1 test-wpo-length-coverage ARGS="--result-regions --out ../region-emission"
make NATIVE_EXECUTORS=1 bench-wpo-array-math ARGS="--dense --out ../dense-nbody"
python3 -B bench/wpo_array_math.py --dense --verify ../dense-nbody --csv ../dense-nbody.csv
```

`BENDER_WPO_ARRAY_DENSE=1` lets the AI-authored loop planner check
all elements on entry and keep up to 128 per receiver as binary64.
An unsupported element, even on an untaken path, sends the call to
the original bytecode. Each dynamic subscript must come from an
integer component seeded by `ldi`. The bound on taken backedges and
the limits on instruction count and immediate increments keep every
index calculation exact. The helper checks bounds on each access,
stages writes in the same storage used by subsequent reads, and
publishes only dirty elements after the final poll reservation.

`BENDER_WPO_ARRAY_CAPTURES=1` requests binary64 storage for numeric
upvalue reads inside shared array helpers. The planner compares the
number of lexical reads with the original `ldu` instructions. The
decoded instruction identifies the environment and slot. The caller
uses the runtime's closure identity check, retains the ordinary stack
and GC guards, and passes the actual closure. Each `ldu` checks its
environment and numeric value. A pending or foreign environment,
non-number, or exceptional input leaves the original call in charge.
No value is cached across calls. Stores to captured variables remain
unsupported. Diagnostics report `guarded-captures` separately from
successful execution.

At `06cf5ee06` the early compiler refused both Fannkuch functions at
`:call`. A later pass recovered the loop from bytecode. The AI-authored
capture change now records two-argument `get` and `in` and three-argument
`put` as opaque calls when the resolved definitions match the builtins.
Verified pair projections retain their existing path. The graph keeps
operand order and discarded stores. Unknown dispatch, aliasing and
exceptions still prevent the solver from authorizing a direct load or
store. A capture PC identifies the original emission cursor; it cannot
substitute for a checked recovery PC in optimized bytecode.

`test/suite-wpo-indexed-capture.ben` verifies the real `count-flips`
body with three loops and three stores. At `81d63e707` the same suite
also verified five loops, six stores and one `count-flips` call in
`fannkuch-core`. The compiler follows the short-circuit test and
retains the unary sign change's immediate multiply. The call still
has unknown effects and the caller's signature remains opaque.

In Fannkuch, `fannkuch-core` calls `count-flips` with two arrays.
The caller checks the function and the arguments before passing array
pointers to a private helper. The helper can keep a loop index and
pending values in integer storage. It checks each element as it reads
it. On a late overflow it discards pending writes and restarts at the
original call. On success it publishes the changes once and returns
to a boxed continuation. Knowing that an argument is an array says
nothing about the next element's type or whether another argument
shares its backing store.

### From semantic array receivers to storage

The AI-authored `early-global-arrays` pass follows parameter origins
through moves, joins and direct private lexical arguments. Every incoming
edge must lead to a guarded root argument. `BENDER_WPO_INDEXED_ORIGINS=1`
reports candidate sites separately. A literal that agrees with the
current image dictionaries can still be a replacement binding.

`BENDER_WPO_GLOBAL_ARRAYS=1` with `BENDER_WPO_PGO=1` and
`BENDER_WPO_UNBOXED=1` requests the experimental consumer. It checks one
callee's semantic argument positions and operation counts against a
fresh slot CFG. It uses the decoded bytecode for the actual operations,
operands and polls. The receiver must be a live ordinary array. Each
index and element is checked on the path that uses it. Loops need no
explicit `length` when every access checks its own bounds.

The shared helper accepts one to eight fixed arguments, 48 slots,
48 instructions (96 with exact math) and 128 taken backedges.
Array invocations and exact unary calls consume additional polls.
Each writer needs at most 128 elements, disjoint backing from every
other array argument and a compatible runtime barrier policy.
Multiple writers require `BENDER_WPO_ARRAY_MULTI=1`. A forwarded
store must still address its verified destination.
`BENDER_WPO_UNBOXED_LENGTH_I32=1` additionally requests signed storage
for eligible single writers. The caller stays boxed unless a guarded
continuation is separately selected. General multi-function
array lowering, resizing and visibility across arbitrary calls remain
open.

### Application capture and execution

#### From numeric facts to generated arithmetic

At `34bc94e60`, capturing an explicit `get` default as an opaque
operand raised verified coverage from 47 to 56 of 88 bodies. Seven of
14 `main` bodies now verified. The change preserves eager evaluation,
nil-only selection, exceptions and the resolved callee. It gives the
call no fixed private ABI. The AI-run clean check passed 188 suites
(19,692 assertions, including 278 for indexed capture), nine scripts,
the bytecode comparator, byte-identical linear algebra regeneration
and optimization notes.

At `d3f149b8a`, the AI-authored census followed the same `add`, `sub`,
`mul` and `div` sites through inference, independent numeric proof and
storage selection. It checked generated C separately against the
emitter diagnostics and executor hooks. These are static site counts.
The two N-body entries and two spectral norm entries each contribute
separately. The denominator excludes refused bodies.

| Stage | Ordinary storage | Local numbers and AOT consumer enabled |
|---|---:|---:|
| Verified SSA rows | 4,043 | 4,043 |
| Rows inferred numeric, including literals and copies | 1,051 | 1,051 |
| Arithmetic sites | 281 | 281 |
| Arithmetic sites with both operands proved numeric | 86 | 86 |
| Arithmetic results selected for raw storage | 0 | 4 |
| Local arithmetic spans emitted in applications | 0 | 0 |
| Whole machine frames emitted in applications | 0 | 0 |

All 56 verified bodies had both an open interface and unknown effects.
Only 44 of 432 call rows had lexical targets. The ordinary cut boxed
every row. The optional plan selected six rows, including two multiplies
in each N-body initialization thunk. Both thunks reported `captured-frame`.
The control emitted two spans at PCs 4 and 8, with 17 linked hits apiece
and 17 refusals apiece on forced replay. Other native executors and
guarded array helpers are separate paths.

N-body's `advance` had 38 arithmetic sites, of which four had numeric
proofs. Fannkuch's `count-flips` had three of four and `fannkuch-core`
four of ten. None of these functions received raw results from either
plan. Prioritize checked element types and loop-carried values across
the repeated calls. Check the continuing path in linked assembly, count
entries and recoveries, and compare full-size timings against the fastest
existing executor before promoting a change.

The local `Benchmark-results/bender-stage1-execution-d3f149b8a.zip`
contains both censuses, generated C, linked control results, suite logs,
the earlier site profiles below and the historical Spinel CSV. All 333
files matched their originals after extraction; archive SHA-256:
`beb1eacff3ae04089040ae061b17238803a24ff61923751141eedfaaeab0d464`.

#### Earlier entry and storage coverage

At `3cd4b3a9e`, the AI-run census verified 47 of 88 bodies across 14
entry units. It reported 920 number facts among 3,425 rows, including
literals and copies. Of 336 call rows, 29 had a verified lexical target.
The other 307 include builtins and indexed access. All 47 bodies had
open interfaces and unknown effects. `early-global-storage-proof` blocks
unguarded numeric arguments and results at these boundaries. In
`early-global-storage-cut`, the opaque-body rule also excludes internal
values from the normal storage choice. All 3,425 rows stayed boxed.
The local-number experiment selected zero rows, and the machine-frame
backend emitted zero application frames. A linked control ran two local
arithmetic spans 17 times each and refused both on every forced retry.

Plain `[&]` functions now pass parameter capture. All 14 `main` bodies
still stopped later: 11 at `call` and three at `constant-kind`. Open
arity remains part of the storage plan's identity, and a guarded entry
cannot substitute a fixed signature.

#### What the native executors actually ran

The AI-run `test-wpo-sites` comparison at `3cd4b3a9e` exercised the
existing native executors with the seven ordinary WPO switches off and
on. All nine check-size workloads passed the output and deterministic
work checks. Counts below come from the process-wide work profile.
Native operations count Bender work, not retired CPU instructions.
The per-function boundary counters include returns serviced by a
continuation; the VM exit column counts actual transfers to the VM.

| Check input | Interpreter dispatches off → on | VM exits off → on | Chained calls on | Native operations on |
|---|---:|---:|---:|---:|
| FASTA 1,000 | 221,784 → 5,400 | 16,604 → 737 | 16,000 | 670,875 |
| Fannkuch 7 | 76 → 76 | 1 → 1 | 5,040 | 1,101,853 |
| N-body 1,000 | 182 → 181 | 17 → 16 | 1,001 | 745,494 |
| K-nucleotide, FASTA 1,000 | 3,270 → 3,269 | 44 → 43 | 34,962 | 512,170 |

`count-flips` and its caller accounted for 739,062 and 362,791 native
operations respectively. `advance` accounted for 728,000 of N-body's
745,494 operations. Both applications already ran these functions
natively with WPO off. Another avoided VM exit has limited scope here.
Measure the continuing path inside the loop, including element checks,
slot traffic, calls and polls. These counts cannot assign elapsed time
to any of those mechanisms.

For a clean native build, run the following commands sequentially,
checking `-v` against the intended revision and using fresh output paths:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
build/bender -v
make NATIVE_EXECUTORS=1 test-wpo-sites ARGS="--all --out ../sites"
make NATIVE_EXECUTORS=1 test-wpo-semantic-coverage ARGS="--out ../semantic"
make NATIVE_EXECUTORS=1 test-wpo-semantic-coverage ARGS="--local-numbers --aot-local-numbers --out ../local"
python3 -B test/wpo-aot-local-numbers.py
```

At `633049cfa`, the AI-run 14-application census verified 44 bodies
with 3,022 SSA rows. The compiler refused 44 other bodies. No captured
graph failed verification. All 44 verified bodies retained unknown
effects, all 3,022 rows used boxed storage in the unconditional plan,
and zero whole machine frames were emitted for applications. The
[later linked experiments](../benchmark-archive.md#guarded-calls-and-caller-results)
measure conditional paths reached from boxed callers.

The AI-run census at `5df0eb39c` examined nine Game and five extended
entry units. The compiler verified 17 bodies with 1,114 SSA rows and
refused 71 bodies, including 28 at `constant-kind`, 14 at `parameters`
and 11 at `call`. All verified bodies retained unknown effects. The
unconditional batch plan assigned boxed storage to all 1,114 rows.
The separate machine-frame experiment emitted three control frames
and zero application frames. In Fannkuch it reported `unsupported-opcode`
for `count-flips` and `environments` for `fannkuch-core`.

The [shared array experiment](../benchmark-archive.md#shared-array-storage)
reached one guarded call through a boxed executor. At `dedab4928`
the linked test matched VM results for 11 cases in each of four modes.
The direct reader charged one entry poll plus three polls per iteration.
It refused 129 iterations and insufficient quantum. A refusal after
inexact arithmetic restored the call frame and FP flags before VM replay.

In separate AI-run private-call tests at `dedab4928`, each of 12 rounds
ran 800,000 calls per mode. Boolean storage reduced median CPU time
from 8.0815 to 7.030 ms (12 wins). Checked signed arithmetic increased
it from 8.0505 to 9.000 ms (one win). These are different call bodies.
Use `make NATIVE_EXECUTORS=1 test-wpo-machine-predicates ARGS="200000 12"`
and `make NATIVE_EXECUTORS=1 test-wpo-machine-i32 ARGS="200000 12"`
after the clean build below. Neither test measures application startup.

The [two earlier array timing runs](../benchmark-archive.md#checked-integer-array-writes)
show the benefit within the writer. A stronger demonstration would
carry the same storage choice from a caller through a loop, a branch
join and a second function, with conversions only where required.
Check the emitted arguments and returns, count executed calls, then
force a late refusal and compare the VM's state, including GC roots,
polls, FP status and writes. An unresolved call must retain a safe
boxed path.

### What the Spinel comparison establishes

The historical same-host nine-workload comparison at `cfd899cfe` gave
geometric mean elapsed ratios of **1.080× C for Spinel** and **2.227× C
for Bender WPO**. The median workload ratios were 1.229× and 3.017×.
Both beat C on reverse complement and regex-redux. Spinel won all six
pairs against Bender on eight workloads; spectral norm was effectively
tied. Load warnings affected 49 of 54 blocks. These are historical
measurements with different source implementations. They cannot isolate
the contribution of one compiler pass.

The [matched SBCL study](bender-sbcl-comparative-study.md#actual-for-loop-continuing-path)
illustrates the difference between native execution and efficient
code. On the measured ARM64 reduction, Bender's ordinary executor ran
62 instructions per continuing iteration before counting the external
poll body. Of these, 35 checked numeric operands and 11 moved VM slots.
SBCL ran six instructions. This was one older kernel; it provides
a method for comparing current loops, not a current application ratio.

The AI review of Spinel `c8adb1c` used its source. Its documented
pipeline runs inference over a program's syntax tree and passes those
facts to a C generator. In `src/repr.h`, the representation query
distinguishes an inferred type from its storage, including container
elements, nullable values and captured cells. In `src/call_plan.h`,
the call planner uses settled types to choose direct dispatch, several
alternatives or refusal. Bender can apply that separation of concerns
to SSA. The source comparison does not establish that Spinel implements
all 25 Bender requirements, including recovery into Bender bytecode.

## Execution evidence

The AI-authored [Spec and storage update](wpo-spec-progress.md) adds
guarded consumers while retaining **6 implemented, 15 partial and 4 open**.
In particular, a declared result kind can nominate a guarded load without
establishing its representation on every incoming edge.
The [named layout experiment](../benchmark-archive.md#layout-selection-with-named-predictions)
avoided repeated receiver refusals for ordinary arrays in both tested
positions. The loops still require live layout and bounds checks.

The [held-out tier comparison](../benchmark-archive.md#vm-and-native-feedback-on-held-out-inputs)
at `28ca40431` shows generated images executing ARM64 JIT batches with
live captured bounds and indexed helpers. Five of seven applications
recorded zero JIT entries. Only a separate synthetic driver exercised
both native feedback and JIT in the same process. These measurements
leave the direct machine-code generation rating partial.
The [admission follow-up](../benchmark-archive.md#filtering-unsupported-jit-loops)
at `745abeba4` retained execution on Mandelbrot and spectral norm, with
no JIT execution on Fannkuch. At `b7c337200` the [copy JIT](../benchmark-archive.md#counted-array-copies-in-the-jit)
completed 2,902,785 Fannkuch copies in the VM image. All three combined
native application probes still recorded zero JIT entries. The separate
[nested S32 experiment](../benchmark-archive.md#signed-vector-induction)
executed 142,440 guarded accesses in its check run and regressed on all
eight timing pairs. Reusing the comparison's integer endpoints at
`41e315a7c` won all eight pairs against that nested implementation.
Neither run establishes a general benefit from nested induction.
These experiments remain opt-in.
The [nested array benchmark](../benchmark-archive.md#eliminating-arrays-across-nested-loops)
eliminated two allocations per call across two backedges. The proof
requires preheader births and unambiguous aliases at each recovery PC.
The [linked lexical chain](wpo-spec-progress.md#vm-owned-forwarding-calls)
uses three real frames as the source of guarded arguments and closure
identities. Both CALLs remain in the VM. Only the arithmetic write in
the final frame retires in this experimental executor.
The [linked timing control](../benchmark-archive.md#arithmetic-after-two-vm-calls)
lost all 12 pairs. The [finite-index proof](../benchmark-archive.md#proving-alternating-indices)
removed two guards but regressed in 47/48 short batches. Neither result
supports enabling these experiments by default.

The AI-authored [pair join pass](wpo-spec-progress.md#scalar-fields-at-branch-joins)
can select two scalar fields across an acyclic branch. The standalone
live tier and registered AOT frames share an independent bytecode proof
for numeric diamonds. A hit eliminates one tuple on the taken path.
The AOT executor commits only the result and returns to the original
`ret`. The VM fallback still allocates, and general allocation
elimination remains open.
The [paired execution check](../benchmark-archive.md#scalar-fields-at-a-branch-join)
at `8eca59d9a` won all 12 linked pairs and lost all 12 standalone pairs.
It used an explicit zero leaf threshold and does not establish production
selection frequency.

The AI-authored [local pair experiment](wpo-spec-progress.md#length-of-a-local-pair)
checks a straight-line definition against its original instructions.
The broader inference pass can also keep an exact length across a
branch, loop or resolved lexical call when all incoming immutable
values have that length. Those facts alone authorize no allocation
removal. Unknown or mutable inputs still need runtime checks.
The opt-in [standalone text count](wpo-spec-progress.md#immutable-text-counts-in-standalone-functions)
path checks a straight-line function's original slots and literal pool
before lowering its `LEN` results. General builtin calls remain boxed.
At `0c1d0fb82`, the opt-in branch caller can also include constant
text counts in one or both children. The AI-authored planner accounts
for the original boxed builtin ABI separately from lexical calls.
It checks the child bytecode and literal pools, replaces the verified
counts and reruns storage selection before lowering the lexical calls.
The linked checks passed with both poll views and forced fallback.
Both closures still allocate. This standalone path does not cover
arbitrary lexical call graphs or cross-unit storage.

The [controlled local-slot comparison](../benchmark-archive.md#keeping-loop-slots-in-c-locals)
at `507d264e5` measured faster execution with up to 64 local slots in
verified call-free array loops. The host C compiler still chooses physical
registers. The optimization preserves tagged slots and copies the complete
frame on exit, so general representation selection remains open.

## Compiler capabilities

| Capability | Status | Execution evidence and boundary |
|---|---|---|
| Type inference | Partial | Fresh semantic batches propagate arguments and results through verified recursive call edges. Unknown calls and externally visible entries can still yield `any`. |
| Flow-sensitive refinement | Partial | Slot SSA intersects incoming path facts, refines finite ranges and preserves unchanged versions through backedges. Redefinitions invalidate dependent tests. Native coverage varies by consumer. |
| Unboxed arithmetic | Partial | Numeric leaves and caller arithmetic use doubles. Checked additions and subtractions can stay in signed integer storage across guarded mutable loops. General dynamic operations can still require VM slots. |
| Specialized arrays | Implemented | Typed vectors have specialized access and guarded bounds paths. Ordinary mutable arrays retain tagged elements. |
| Representation selection | Partial | Per-function minimum cuts price conversions on individual phi edges including latches. Native truth-only Boolean/number joins use a predicate bit. Mixed payloads still require fallback. |
| Native calling conventions | Partial | Numeric helpers can return predicates. Opt-in ARM64 raw recursion passes doubles between guarded peers. Other light frames remain tagged. |
| Inlining | Partial | The shared inliner remaps cyclic CFGs and loop metadata. Live execution covers verified arithmetic and loop children at a forwarding tail call. The machine C variant keeps separate bodies and can use validated child VM branch counts. General effects and nested calls remain unsupported there. |
| Stack allocation | Partial | Fixed storage covers selected small arrays and tuples. Escaping values need managed identity. |
| Escape analysis | Partial | Lexical summaries and local aliases can remove allocations. Backward argument demand proves when a closed callee does not observe a pair operand in semantic SSA. Open entries and unknown effects limit propagation. |
| Register allocation | Partial | Direct arithmetic uses ARM64 and SysV x86-64 linear scan. The shared allocator drives standalone scalar leaves and loops on both architectures and opt-in linked AArch64 loops, including spills and phi transfers. The AArch64 poll view avoids callback clobbers. Machine calls with scanned roots remain open. Portable C uses the host allocator. |
| Generational GC | Implemented | Runtime barriers and collection verification remain mandatory for optimized code. |
| Direct machine-code generation | Partial | Direct JIT regions cover selected shapes. The standalone tier emits guarded assembly for AArch64 and SysV x86-64 scalar leaves and loops without managed calls. Registered AOT executors can opt into physical AArch64 scalar-loop bodies with C fallback. General native AOT emits C. |
| Optimization diagnostics | Implemented | Opt-in notes identify uncertain arguments, generic dispatch, boxed results and missing guards. They describe unguarded VM facts; they do not count executions. |

## Progressive typed SSA

| Capability | Status | Execution evidence and boundary |
|---|---|---|
| Control-flow graphs | Implemented | Validated original PCs, predecessors, successors and reachability. |
| SSA construction | Implemented | Supported bytecode has versioned values, pruned joins and explicit conditional writes. |
| Interprocedural analysis | Implemented | Conservative target and effect summaries. An unresolved call stays open. |
| Escape analysis | Partial | Fresh values can be tracked through selected lexical calls; summaries alone cannot authorize removal. |
| Unboxed numeric specialization | Partial | Numeric and checked int32 operations execute in native leaves. Standalone and opt-in linked loop subsets handle guarded binary64 arithmetic with verified backedge polls. Linked machine C can reconstruct the full frame at an interrupted jump. General loops still rely on other executors. |
| Scalar replacement | Partial | Local array writes preserve order and aliases through bounded forward joins. An opt-in loop pass stores up to four nonescaping preheader arrays in raw binary64 fields and materializes executed allocations at recovery. The private machine C tail adapter can skip immutable numeric pairs passed only to unobserved child arguments. Arbitrary object graphs, growth and heap-reference writes fall back. |
| Direct-call specialization | Partial | Up to four captured targets at a join can use live descriptor checks alongside unresolved alternatives. |
| Recursive specialization | Partial | Guarded raw ARM64 components support 1–3 numeric arguments, up to 16 slots and 64 instructions. A root tail call returns to the VM. Arbitrary signatures and effects remain open. |
| General representation-specific SSA | Open | Storage annotations exist on verified subsets; there is no general physical SSA for all VM values. |
| Universal typed SSA lowering | Open | Boxed lowering supports cyclic scalar CFGs with parallel copies. Exact full-frame slot binding and executable recovery cover only the opt-in linked machine C scalar loops at verified poll PCs. General effectful lowering and physical frame recovery remain open. |
| Whole-program representation selection | Open | Guarded standalone and linked AOT scalar loops and physical leaves use the batch planner. An opt-in forwarding caller and child can share a cut across call operands, results and child joins, including at a linked lexical tail call. General call graphs and cross-unit placement remain open. |
| General allocation elimination | Open | Small aggregate elimination does not cover arbitrary object graphs and observable identity. |

The 13 compiler ratings remain three Implemented and ten Partial. The
12 progressive SSA ratings remain three Implemented, five Partial and
four Open.

### Mixed storage across array length calls

The AI-authored `slot-storage` pass selects array pointers, binary64
numbers and projected truth values by slot SSA version in bounded,
forward-only helpers. Each phi requires agreement on all predecessors.
Conflicts, unsupported effects and incomplete coverage leave the call
boxed. The caller checks the live descriptor, argument tags, stack,
polls, FP controls and GC before it can skip a callee frame. Numeric
guards use integer bits: a speculative FP comparison can set x86 MXCSR
status for a subnormal argument on an untaken branch.

The [controlled call comparison](../benchmark-archive.md#calling-array-length-helpers)
improved. None of the 14 application builds emitted the forward helpers.
The [cyclic extension](../benchmark-archive.md#ordinary-array-wpo) at `ebf80055b`
uses simultaneous phi copies and a shared limit of 128 taken backedges.
The read-only control improved 51.8%, with zero application sites.
Allowing writes through a single argument reached one application call,
Fannkuch's `count-flips`. Private storage and final publication preserved
the VM results but added 106.87 ms at size 10. The separate counted
transfer saved 8.29 ms against its own WPO control. Both measurements
include the runtime barrier fix. General physical SSA and whole-program
representation selection remain open.

The AI-authored [checked integer helper](../benchmark-archive.md#checked-integer-array-writes)
selects `:i32` storage for compatible additive loops under a narrower
set of guards. It stages only written elements, preserving reads through
array phis. Two AI-run comparisons agreed at size 10 and disagreed
at size 7. The helper still uses a boxed call boundary and VM replay
for misses.

The local `Benchmark-results` archives retain the AI-run captures. Each
CSV was regenerated from its extracted archive and compared byte for byte.

| Archive | SHA-256 |
|---|---|
| `bender-join-length-5dc736a4a.zip` | `b8d0c6fcb3089f3451ed2df29f8c562f3308c3a6491d29a25912b3a33d5706be` |
| `bender-array-entry-abf6919b6.zip` | `c9ce7f287e7d18c9203b014fd34318764008893f3ba007beec1dadebcc2a4eeb` |
| `bender-array-length-dbb090196.zip` | `fe2f585774906aff2e72af6f70d9e2e26f5b54be5b6cb82b5177a3db9622f7ad` |
| `bender-array-all-ebf80055b.zip` | `ec634c2283877ce245f208e8dca87eda8ddfff45d41fa51d2dc4b88dcd152bdc` |
| `bender-array-i32-1dc1ecfe4.zip` | `43e0cc0c5bb576f8801d25d4b7302e1c407057b9f8ae27ad36fb559d821f8215` |
| `bender-array-i32-66d1cb817.zip` | `d1922fd0037e3e54df17a5d440a6892be8b702dc39d47a3a0c4c342f3e38bd69` |

### Boolean storage in portable machine C

`BENDER_WPO_MACHINE_PREDICATES=1` enables an AI-authored pass after
machine CFG admission. It joins storage decisions across copies, loop
phis and private call arguments. A group needs a Boolean literal or
numeric comparison as a source. Every definition and use must agree;
one unknown caller, root argument, function identity or incompatible
conversion keeps the connected group boxed. Budget exhaustion keeps
the entire original representation. The public entry is unchanged.

The emitter uses C `int` for each selected value, including simultaneous
phi temporaries and private arguments, and wraps the pre-copy Boolean
when an interrupted poll publishes a frame. The selection comment
counts virtual registers. Execution is checked separately. This pass
covers admitted portable numeric regions; other backends and arbitrary
object-valued calls retain their existing storage policies.

On a supported Clang host with Python 3, run:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-machine-predicates
make NATIVE_EXECUTORS=1 test-wpo-machine-predicates ARGS="250000 12"
```

The last command measures process CPU milliseconds for one million
calls per arm per round, alternating order. It uses a pre-existing
closure token. Constructor work and VM dispatch are outside the
measurement. For application timing and peers see the
[AOT comparison](../../bench/aot-loops/README.md). The
[AI-run controls](../benchmark-archive.md#unboxed-booleans-in-portable-machine-c)
showed lower CPU time for private Boolean calls. The three linked loops
had identical ARM64 machine bodies in the matched builds.

### Deferred polls in SysV x86-64 loops

The AI-authored `BENDER_WPO_MACHINE_SYSV_LOOPS=1` experiment selects
standalone scalar loops independently of `BENDER_WPO_MACHINE_SYSV` for
acyclic leaves. The emitter checks the original poll edge PCs against the
machine graph, recomputes liveness and allocation, and requires every
value live across the callback to reside on the stack. Its private state
pointer has a separate slot. The frame preserves SysV call alignment.
Live boxed roots, managed calls and interior recovery remain unsupported.

Each callback checks cumulative room. Only a successful final recheck
allows the live adapter to consume the polls. A refusal, including poll
65,537, restores SSE status and replays the VM from PC zero. The tier
bypasses deferred execution under quantum scheduling. Trained branch
directions affect block order; they cannot admit a loop.

On a Clang x86-64 Linux or macOS host with NANBOX64 and `/usr/bin/clang`:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-physical-sysv
BENDER_BENCH_SYSV_LOOPS=1 make NATIVE_EXECUTORS=1 bench-wpo-semantic-loops
```

The timing comparison also requires Clang as `/usr/bin/cc` for portable
C. It uses 12 balanced blocks of 64 invocations per kernel and checks
native hits and VM results. On Apple Silicon with Rosetta, run
`make clean` then `make NATIVE_EXECUTORS=1 bench-wpo-physical-rosetta`
to rebuild the x86-64 runtime, run the linked and live tests, then run
the comparison. Both SysV builds lost all 36 pairs against the existing
tier in the [translated run](../benchmark-archive.md#stage-1-physical-loops).
The verified local archive `Benchmark-results/bender-sysv-rosetta-55c5409df.zip`
contains the build and execution logs and CSV (SHA-256
`a4ee07507a1f18c4dc72964a8030c1b9883569e1eb2ba50d90787361bfcd060a`).

## Verification

Use the [integration ledger](wpo-progress.md) for exact commands and
prerequisites. `test-wpo-register-c` executes generated C, `test-wpo-direct`
counts guarded calls, `test-wpo-unboxed` checks raw transfers and recovery,
and `test-wpo-scalar` compares allocation counts against disabled and forced
fallback controls. `test-wpo-evidence` captures execution profiles separately
from the timing runs. The [benchmark guide](../benchmarks.md) describes the
three unscored workload diagnostics and their comparison limits.

The AI-authored profile and machine checks below run individually from a
checkout with a local C compiler and Python 3. Machine execution requires a
supported Clang target, matching runtime headers and native executors.
The physical checks require little-endian AArch64 with NaN-boxed values
on macOS or Linux. The standalone physical loop check requires hits
under stock guards for both polling modes. The separate lifetime suite
compares the semantic rewrite with the original VM result and checks
intentional native refusal.

```sh
make clean
make -j4 NATIVE_EXECUTORS=1 all
build/bender -v
make NATIVE_EXECUTORS=1 test-wpo-machine-c
make NATIVE_EXECUTORS=1 test-wpo-global-call
make NATIVE_EXECUTORS=1 test-wpo-physical-arm64
make NATIVE_EXECUTORS=1 test-wpo-aot-machine
make NATIVE_EXECUTORS=1 test-wpo-aot-join
make NATIVE_EXECUTORS=1 test-wpo-aot-arm64
build/bender --no-jit test/suite-wpo-lifetime-arguments.ben
make NATIVE_EXECUTORS=1 test-native-index-tail
make NATIVE_EXECUTORS=1 test-wpo-profile-v2
make NATIVE_EXECUTORS=1 test-wpo-inline-feedback
make NATIVE_EXECUTORS=1 test-wpo-read-feedback
make NATIVE_EXECUTORS=1 test-wpo-loop-array
make NATIVE_EXECUTORS=1 test-wpo-shared-arrays
make NATIVE_EXECUTORS=1 test-wpo-semantic-coverage ARGS="--out ../semantic-sites"
make NATIVE_EXECUTORS=1 test-wpo-length-coverage ARGS="--shared --out ../shared-sites"
make NATIVE_EXECUTORS=1 test-wpo-feedback
make NATIVE_EXECUTORS=1 test-wpo-pgo-cycle
make NATIVE_EXECUTORS=1 test-wpo-sites ARGS="--all --extended"
```

The two coverage commands need fresh output directories. The first
collects registry and machine-frame evidence; the second compares
generated C for ordinary WPO, shared array storage and its signed
refinement. Neither counts runtime hits. For the linked application
comparison use a clean macOS arm64 native-executors build, Clang,
`objdump`, Python 3 and fresh paths:

```sh
python3 -B bench/wpo_array_write.py --i32 --shared --out ../shared-fannkuch
python3 -B bench/wpo_array_write.py --i32 --shared --verify ../shared-fannkuch --csv ../shared-fannkuch.csv
```

`test-wpo-sites` checks original-PC counts against the work profile.
`BENDER_WPO_SITES=1` requests generated events at build time. Use the same
setting with `BENDER_NO_PROFILE=1 ./app --work-profile work.json` at run
time for `work.json.sites.json`. The table holds 16,384 rows with a probe
limit of 32. Check `dropped` and `truncated` before interpreting a result.
Labels count visits before guards; retired instructions and VM dispatches
are separate events. Allocation totals include the entire VM, including
the allocations that preceded counter setup.

The [linked AOT execution record](wpo-progress.md#linked-stage-1-aot-machine-execution)
keeps fixture results separate from the combined panel. The C recovery
fixture at `6ea28286d` matched VM output with 16 scheduled recoveries at
`rotate` PC 9. The check-size panel at `fb49580f0` passed with no whole-loop
machine attempts and 201 span hits, all in Mandelbrot `main`. These are
opt-in paths; the panel leaves the ratings and defaults unchanged.

# Stage 1 contracts, storage and linked execution

This AI-authored update follows the user's request to carry useful types
from executable specifications to guarded native execution. Stage 1
remains the recommended compiler. Stage 2 stays experimental.

## Shared receiver and private-call checks

The AI-authored array planner follows parameter identities through
copies, joins and direct lexical calls. Its first linked consumer checks
one body against slot SSA. An observed receiver type or a Spec nomination
alone cannot authorize an indexed load or store. The caller checks the
descriptor and argument kinds; the helper checks indices, bounds,
numeric values and poll room before publishing changes. The linked
tests at `dedab4928` cover both kinds of indexed calls, a loop-carried
store destination and VM replay after an attempted resize.

The [application census](wpo-stage1-coverage.md#application-capture-and-execution)
and [shared writer timings](../benchmark-archive.md#shared-array-storage)
are separate experiments. Only Fannkuch emitted this writer. Its signed
variant improved size 10; the separate scalar private-call test regressed
with signed storage. Neither experiment changes the default.

The local archive `Benchmark-results/bender-shared-array-5df0eb39c.zip`
contains the timed revision's capture, runtime, disassembly and semantic
census, plus the follow-up linked checks and emission census at `dedab4928`.
The initial revision's test logs include the two test-harness failures
corrected at `dedab4928`. All 607 files were verified and the extracted
capture reproduced the 64-row CSV byte for byte. SHA-256:
`e6695e339e41cdaeb9325a75b4fb066a414d7c7aec8e8e67e5ce8fb72796a86c`.

## Executed array calls and caller continuations

The AI-authored [paired comparisons](../benchmark-archive.md#guarded-calls-and-caller-results)
separate successful calls from elapsed time. The N-body writer and
Fannkuch caller region both executed millions of times and both lost
to their respective controls. A pending-GC assertion in the initial
multi-writer test harness read disabled counters. Enabling work counters
at `b69b266cf` verified the major collection at VM replay. The separate
timing executable did not use that harness.

Local retention under `Benchmark-results/` (SHA-256):

- `bender-array-math-0346b4a6d.zip`, 213 files,
  `8525863fb105aa616c9c27b6e245b220565485ffe0a91b2112268ff8d80577a7`.
- `bender-result-i32-b69b266cf.zip`, 194 files,
  `0641cf069fa0249a6ac3946cda49f95bae92116beaeec56251a1f0f8d25e6374`.

Both extracted captures reproduced their 64-row CSVs byte for byte
using the [offline commands](wpo-stage1-coverage.md).

## Full initialization of a signed array

The AI-authored `BENDER_WPO_I32_FULL_WRITE=1` refinement requires the
existing checked signed writer. It checks the induction phi, length
receiver, uninterrupted body and all exits against decoded slot SSA.
The induction starts at zero and advances by one. Only reads indexed by
that exact value can use a source length check at entry. Other indices
keep individual bounds checks. Aliasing, invalid inputs, overflow or
insufficient poll room refuse before publication. An unsupported loop
keeps the existing dirty mask.

The [measured result](../benchmark-archive.md#complete-array-initialization)
is specific to one application. Reproduce on a macOS ARM64 host with
Clang, Python 3, `llvm-objdump` and a fresh output directory:

```sh
make clean
make NATIVE_EXECUTORS=1 all
build/bender -v
make NATIVE_EXECUTORS=1 bench-wpo-array-write ARGS="--full-write --out ../full-write-run"
python3 -B bench/wpo_array_write.py --full-write --verify ../full-write-run --csv ../full-write.csv
```

Local retention: `Benchmark-results/bender-full-write-a50f9664d.zip`,
201 verified files, SHA-256
`a8495cba4cdbb834d9b26a2172e5ba868eec3434db82122a78b8f8664d63f4d6`.
The extracted `measure/` directory reproduced all 64 CSV rows byte for byte.

The clean repeat `61a70f58d` included the AI-authored direct final-poll
test. With enough room the post-loop `PUTI` publishes the staged update.
One poll short, it leaves the destination's heap references, original
PC, arguments, quantum and FP flags unchanged before VM replay. All 13
inputs matched the VM in six configurations. The repeat archive
`Benchmark-results/bender-full-write-61a70f58d.zip` contains 202 verified
files and reproduced its 64-row CSV byte for byte. SHA-256:
`3605082285a2f18f2aa5def73f0d8b0dc07a6a321958b7dbe1552189be5c7951`.

### Signed induction bounds

The AI-authored `BENDER_WPO_I32_BOUNDS=1` pass requires a proven full
overwrite. It matches the exact compared SSA versions in a strict
ascending or descending loop. The entry check runs after the incoming
parallel copies and only for a taken iteration. Access to the upper
endpoint requires an index strictly below the original count. Other
receivers and unproved recurrences retain their checks. A direct test
refuses after staging the fill and before publishing any writes; VM
replay performs the fill and raises the expected bounds error.

Use the [full-write prerequisites](#full-initialization-of-a-signed-array)
and a clean build at `f9dd217f1` for the [paired comparison](../benchmark-archive.md#moving-index-checks-to-loop-entry):

```sh
make clean
make NATIVE_EXECUTORS=1 all
build/bender -v
make NATIVE_EXECUTORS=1 bench-wpo-array-write ARGS="--i32-bounds --out ../bounds-run"
python3 -B bench/wpo_array_write.py --i32-bounds --verify ../bounds-run --csv ../bounds.csv
```

The extracted `measure/` in `Benchmark-results/bender-i32-bounds-f9dd217f1.zip`
reproduced the 64-row CSV byte for byte. The archive contains 211 verified
files, SHA-256 `c66ff7673d61f2c660254d80adfa8ed49753bc6c30a5fe6b142f2d980098f1d4`.

### Exact signed writes and FP status

The AI-authored `BENDER_WPO_I32_EXACT=1` policy requires a checked signed
writer whose integer operations, staging and conversion back to binary64
preserve FP status. A failed entry guard or final poll must leave arguments,
heap cells, the call PC, poll budget and FP state available for VM replay.
The caller keeps the rounding check even for exact arithmetic: cancellation
under downward rounding can produce negative zero. Mixed math, captured,
pooled, dense and multi-writer helpers retain the snapshot.

Use the [full-write prerequisites](#full-initialization-of-a-signed-array)
at either revision in the [paired comparison](../benchmark-archive.md#skipping-the-fp-snapshot-for-exact-integer-writes):

```sh
make clean
make NATIVE_EXECUTORS=1 all
build/bender -v
make NATIVE_EXECUTORS=1 bench-wpo-array-write ARGS="--i32-exact --out ../exact-run"
python3 -B bench/wpo_array_write.py --i32-exact --verify ../exact-run --csv ../exact.csv
```

The following local archives under `Benchmark-results/` each reproduced
the corresponding 64-row CSV byte for byte from the extracted `measure/`:

| Archive | Files | SHA-256 |
|---|---:|---|
| `bender-i32-exact-bcc0557f0.zip` | 360 | `1c4a825f5f080e41488418ad9930642507bfd25ad094c7c4f55b8c704065f5e8` |
| `bender-i32-exact-5bce92023.zip` | 518 | `2c0112f04b9645ce4b9ade6b11c248d6144af783b996cff13d9955539e058cbf` |

### Admission of nonallocating signed writers

The AI-authored `BENDER_WPO_I32_ENTRY=1` path checks visibility, physical
and VM stack room, runtime barrier policy, live descriptor identity and
collection pressure in the linked runtime. On cold attachment it also
reserves space for the registry's candidate pointers. The caller still
checks FP controls and the writer reserves all polls before publishing.
`BENDER_WPO_I32_EXACT` remains independent. The direct tests cover both
switches, a warmed descriptor invalidated by a bytecode edit, a one-byte
stack shortfall and the last byte before the major GC threshold.

Use the [full-write prerequisites](#full-initialization-of-a-signed-array)
for the [paired comparison](../benchmark-archive.md#entry-checks-for-nonallocating-signed-writers):

```sh
make clean
make NATIVE_EXECUTORS=1 all
build/bender -v
make NATIVE_EXECUTORS=1 bench-wpo-array-write ARGS="--i32-entry --out ../entry-run"
python3 -B bench/wpo_array_write.py --i32-entry --verify ../entry-run --csv ../entry.csv
```

The 510 files in `Benchmark-results/bender-i32-entry-fda3dbe4e.zip`
were checked byte for byte. The extracted `measure/` reproduced the
published CSV. SHA-256: `0c5ea5529bf69b324d68adc761e8f4490adeeb6c58d6cbed0fd406dff2985860`.
The repeat passed the same checks for all 698 files and the regenerated
CSV in `Benchmark-results/bender-i32-entry-a29dcf921.zip`, SHA-256
`87d14404a78d1d591ee7cb02d5d064a7139ca233e8c45b481eeec5b0b951c06a`.

The second archive retains the failed storage assertion at that revision.
The AI-authored fix `efd9ad5fd` checks the changed SSA operand explicitly.

## Guarded loop arithmetic

The AI-authored opt-in loop-number planner retains numeric recurrence
facts across unrelated effects and nominates short guarded arithmetic
spans. At a nominated bytecode PC, the native executor checks the live frame,
code identity, instruction words and floating-point environment before
trying the span. A successful span publishes its results and resumes at the
following bytecode PC; rejection preserves the original instruction path.
This adds a hook to the boxed executor. An ordinary loop strip can run
ahead of the hook.

The [application evidence](../benchmark-archive.md#guarded-loop-arithmetic-at-05d795ddf)
at `05d795ddf` separates emitted spans, actual small-input probe execution
and elapsed results. The default-strip Fannkuch probe hit its span;
default-strip N-body and spectral norm recorded zero attempts. The boxed
probes confirmed hits in those two applications at the check inputs.
The uninstrumented timings do not support changing the defaults.

Local retention: `Benchmark-results/bender-loop-numbers-05d795ddf.zip`
(497 files), SHA-256
`0667605adb3c4d4b9c056a337749fbac476f92a206875d55119531dd01fa108f`.
Pass that ZIP to `python3 -B bench/wpo_loop_report.py --verify` to authenticate
and check the capture without building or launching its binaries. Add
`--csv PATH` to regenerate the published download. Run the AI-authored
offline regression cases with
`python3 -B -m unittest discover -s bench -p test_wpo_loop_report.py`.

To repeat measurements, use a fresh checkout of `05d795ddf` on macOS ARM64
with Clang, Python 3.10+, SBCL and Chez on `PATH`. Use a fresh output root
outside `build/`. The converter is pinned to the published receipt identity;
the original runner emits the evidence for a new session.

```sh
make clean
make NATIVE_EXECUTORS=1 all
build/bender -v
mkdir ../loop-qualification
make NATIVE_EXECUTORS=1 test-wpo-semantic-coverage ARGS="--out ../loop-qualification/baseline"
make NATIVE_EXECUTORS=1 test-wpo-semantic-coverage ARGS="--local-numbers --loop-numbers --aot-local-numbers --out ../loop-qualification/panel"
make NATIVE_EXECUTORS=1 bench-wpo-loop-numbers ARGS="--out ../loop-qualification/apps"
```

## Length of a local pair

The AI-authored semantic SSA analysis checks the boot `length`
function's identity and definition before using its normal return
value. A tuple shape gives an element count. A literal string, keyword
or symbol gives a byte count. The analysis retains a shared count when
literal identity is lost across a join, including closure argument and
return flow. Unequal widths widen the result. A mutable receiver's
current size, a sampled contract and a shadowed `length` cannot supply
an exact count. The VM still executes discarded length reads that can
throw or call an abstract method.

For `(defn count-two [x y] (length [x y]))`, the lifetime pass can
identify the pair observed by `length`. The optional AOT consumer
then checks the original SSA, uses, binding IDs, source positions and
bytecode. Only three straight-line forms qualify: returning the count,
observing the count before projecting one field, or adding the count
to a projected field. The entry guard checks both arguments as exact
signed 32-bit numbers, even if the result ignores the fields. This
excludes user-defined hashing. A projection returns the original box
so the sign of zero survives.

The helper writes only the result slot. The executor records each
completed instruction through the word before `RET`, then the VM
returns. A guard miss leaves the entry frame untouched at PC 0.
Stepping, a checkpoint hook, insufficient stack space and imminent
collection can all require fallback. Skipping a successful allocation
can still change later GC pressure, weak-reference clearing and
finalizer timing. The [switches and linked tests](wpo-build-profiles.md)
are opt-in. With `BENDER_WPO_NOTES=1`, `wpo-pair-count-refused`
identifies a failed proof for a candidate. Only the separate execution
probe establishes hits and retirements.

The [AI-run pair benchmark](../benchmark-archive.md#length-of-a-local-pair)
at `68b813208` verified all three bodies in the timed, probe and census
images and their absence in both Bender controls. The local archive
`Benchmark-results/bender-pair-count-68b813208.zip` contains the
workloads, runtime, compiler arguments, generated C, linked images,
disassembly, logs and CSV (SHA-256
`8f9785035b04e76557871a63c2d3d80961b640747d13e6af9ad5368e300d0af2`).
Re-exporting the extracted capture with the original Clang executable
and archived runtime reproduced the tracked CSV byte for byte.

## Immutable text counts in standalone functions

The AI-authored SSA capture pins quoted symbols through compilation and
records the actual symbol in `:literal`. For example, `(length (quote café))`
counts five UTF-8 bytes. The name of a lexical binding supplies no literal
evidence. Guarded storage selection checks the boot function and every
syntactic receiver origin, including aliases and both arms of a join.
It can price a numeric conversion after a normal boxed return even when
the possible lengths differ. For a constructed pair, it additionally
checks field hashing, capture visibility and every use. The ordinary
machine region still refuses to call a builtin through a lexical ABI.

`BENDER_WPO_TEXT_LENGTH=1` separately enables an AI-authored standalone
machine C path for one straight-line anonymous function. For example,
`(fn [x] (+ x (length :abc)))` can add the binary64 value 3 after checking
`x`. The independent bytecode matcher follows original VM slots, sources,
bindings and constants. The private graph receives the count only when
the storage proof identifies the same literal. The plan records both
the SSA anchor and the physical `LEN` PC; an intervening `LDC` can make
them differ. The machine backend recomputes storage and requires a
call-free, poll-free body. The live adapter checks the bytecode and the
entire constant pool, including tags and bytes after embedded NULs.
A miss preserves the original arguments and restarts the VM at PC 0.

The path accepts at most 32 parameters, 64 slots, 64 instructions, 128
SSA rows and 4,096 text bytes across the constant pool. Mutable receivers,
dynamic lengths, joins and nested functions remain outside this proof.
The switch defaults off. It has no application timing or linked AOT claim.
For the native differential on macOS ARM64 with Apple Clang, run:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-text-length-live test-install-aot
```

## Named contracts and deterministic fixtures

The AI-authored fixed-width fixture planner generates scalar and
[typed vector inputs](../clj-spec.md#typed-vector-fixtures) from nested
cats and equal-width alternatives. It samples each
alternative as a unit. Repeated aliases count against a shared expansion
budget before materialization. `t/verify` records evidence separately
from compiler inference. The optional compiler pass reads the unexpanded
source, takes only positions with known widths, and keeps a prediction
across alternatives only where they agree. Unknown widths preserve any
known direct prefix and independent return. All nominations require live
guards. See the [contract rules](../clj-spec.md) and the
[measured costs of hits and misses](../benchmark-archive.md#named-argument-and-result-predictions).
In the [layout follow-up](../benchmark-archive.md#layout-selection-with-named-predictions),
both ordinary-array cases selected the matching loop once. Neither
vector loop ran on those inputs.

The vector replay check supplies a saved `:f64` argument to the named
`bump` contract, checks the original input in the postcondition and
reference, and requires the instrumented guarded loop to execute.
The saved data does not participate in compiler inference.

## Counted transfers between ordinary arrays

The AI-authored `BENDER_WPO_ARRAY_TRANSFER=1` experiment recognizes a
counted loop with an increasing unit index, a callable-array, `in` or
`get` read and a `put` at that same index. Slot SSA must prove the
induction recurrence, the exact read feeding the store, stable receiver
and bound versions, an empty argument stack and no entry into the body
from another edge. The proof uses original bytecode, independent of
function names or annotations.

At the loop header, the linked executor checks that between 1 and 128
iterations remain. The endpoints must be exact, nonnegative int32 values
and the final index must be legal for `put`. Both operands must be arrays
with sufficient elements. A self-copy is allowed; separate arrays must
have disjoint backing ranges. The helper scans the source tags before any
change. Only normal binary64 values and signed zeros qualify. No store
can grow the destination, add a GC edge or trigger a collection. Forced
deoptimization, full barriers, commit probes and insufficient poll room
leave the original paths available.

An `in` or `get` iteration needs one backedge poll. A callable read also
needs one call poll. The reservation covers at most 256 polls. The
callable array uses the VM's in-slot key and can run with `stacktop`
equal to capacity, subject to the separate `maxstack` check. Success
publishes the last value, updated index, false comparison and last store
PC, then charges the polls. The comparison wins
when the read and flag share a slot. An earlier refusal can still allow a
shorter suffix on re-entry. The switch defaults off. `--no-wpo` clears
it; the explicit linked JIT copy experiment takes priority if requested.

Ordinary retirement census builds also bypass transfers because the
boxed fallback omits credits for these instructions. Only the linked
test defines `BENDER_WPO_ARRAY_TRANSFER_RETIRE_TEST` to verify that a
committed batch credits each original instruction, including the final
comparison and branch. These counts cover the batch alone. The benchmark
uses a separate copied-element counter and times uninstrumented binaries.

On macOS ARM64 with Apple Clang and Python 3.9+, from a clean checkout
with a fresh external output directory:

```sh
python3 -B test/wpo-spec-clean.py --array-transfer --measure --out ../transfer-run
python3 -B bench/wpo_spec_report.py --array-transfer ../transfer-run ../transfer.csv
make NATIVE_EXECUTORS=1 test-install-aot
```

The runner cleans and rebuilds, runs `test-wpo-array-transfer` and uses
eight balanced blocks per input size. It checks the unchanged Fannkuch
program and C peer against both reference outputs. Probe and timed C
must agree in each WPO arm. The verifier requires 35,280 copied elements
at size 7 and 36,288,000 at size 10 when enabled, and zero when disabled.

## Scheduler checks in call-free array loops

With `BENDER_WPO_LOOP_ARRAY=1`, the independent opt-in
`BENDER_WPO_LOOP_MULTI_HEADER=1` extends the AI-authored allocation
proof to nested and sequential loops. All array births must precede
every loop. A read and a write of the same array must be mutually
reachable. A write in one loop and a read only in a later loop do
not qualify. The existing single-header check stays in use for loops
whose backedges all target the same instruction. Each taken backedge
retains its own scheduler poll and recovery PC.
Multiple headers may use up to 128 bytecode words. The second 64-bit
entry mask is always zero, so only PC 0 can enter the executor. The
single-header limit remains 64 words. Both proofs allow at most 64
slots and 1,024 dataflow steps.
The linked differential parks a 128-word function at PCs 115 and 121,
compares aliases and slots before and after collection, then verifies
that the VM resumes without a second native entry.

`BENDER_WPO_LOOP_FINITE_INDEX=1` separately enables an AI-authored
fixed-point analysis for these PC-0-only executors. Each slot starts
unknown. The analysis tracks sets of exact integers from −4 through 4
from immediate loads, fixed array lengths, moves and exact addition,
subtraction and multiplication. Joins include all backedges. A value
outside this domain makes the result unknown, and unfinished analysis
after 1,024 steps keeps all checks. A dynamic access can omit its check
only when every incoming key fits that particular array. The arithmetic
still runs and the original slot retains the sign of zero. Linked tests
check an alternating key across interrupts, collection and resume, plus
a proven access followed by a miss on an argument-supplied key.

On Apple Silicon with Clang, Python 3 and the stock runtime, run
`python3 -B test/wpo-spec-clean.py --finite-index --measure --out ../finite-run`
from a clean checkout. This cleans and rebuilds, runs the linked checks,
then compares ordinary WPO, guarded local slots, proven indices and
strict C in 48 balanced blocks. It also runs the VM-owned chain control.
Keep `layout/results.json` alongside the generated driver, `*-native/native.c`,
probe profiles and site sidecars. The CSV exporter rechecks those files.
The [measured comparison](../benchmark-archive.md#proving-alternating-indices)
at `c608d07d7` found a short-loop regression and equal long-loop medians.
The [chain control](../benchmark-archive.md#arithmetic-after-two-vm-calls)
lost every pair even after separating instrumentation from timing.

The AI-authored nested timing control groups the alternating-index
recurrence into inner loops of up to four updates. The `off` arm keeps
the single-header optimizer and index reuse enabled. `reuse` adds
multiple headers and `local` additionally uses compiler-local slots.
The runner compares the VM, generated executors and strict C by output
bits, including partial groups. The [nested results](../benchmark-archive.md#eliminating-arrays-across-nested-loops)
show a long-loop regression with write-through slots and a gain with local
slots. The exporter requires all six differential lengths, including
length six for a two-update tail. On Apple Silicon with Clang and Python 3:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-loop-array
make NATIVE_EXECUTORS=1 bench-wpo-layout ARGS="--multi-header --out ../nested-layout"
python3 -B bench/wpo_layout_report.py ../nested-layout/results.json ../nested-layout.csv
```

`BENDER_WPO_LOOP_POLL_VIEW=1` lets an eligible `BENDER_WPO_LOOP_ARRAY=1`
executor borrow scheduler addresses for the current activation. It tests
the live interrupt flag and charges the original quantum on each taken
backedge. A refused view uses the runtime poll helper. The AI-authored
latch differential checks both slot modes, including a failed accessor
that leaves partial output. The timing comparison keeps index reuse and
local slots enabled in both experimental arms. On macOS ARM64 with Apple
Clang and Python 3, run:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 all
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-wpo-loop-array
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 bench-wpo-layout ARGS="--poll-view --out ../poll-view"
python3 -B bench/wpo_layout_report.py ../poll-view/results.json ../poll-view.csv
```

## Scalar fields at branch joins

The AI-authored semantic capture pass follows both sides of a completed
branch when `get` or `in` projects field 0 or 1. Every path must reach
an immutable pair. A backward scan uses one bit per SSA definition.
An independent verifier checks all incoming operands and charges repeated
edges against its work budget. Escape analysis propagates every possible
source of the selected field, including when the predecessor order differs
from the block order.

With `BENDER_WPO_PAIR_JOINS=1`, the semantic optimizer can replace one
closed group of local pairs with two scalar phis at each join. It keeps
both field computations in the original arms and records the original
constructors, aliases and joins for recovery. The proof requires safe
hashing, exact local aliases, no cycles and no materialization requirement.
It admits at most 16 constructors, 128 blocks and 1,024 values per graph.
Outside those limits the existing single-origin pass still runs.

On macOS ARM64 with Apple Clang and Python 3, run `make clean`, then
`make -j6 NATIVE_EXECUTORS=1 all` and
`make NATIVE_EXECUTORS=1 test-wpo-machine-c test-install-aot`. The
standalone differential passes the transformed graph through storage
selection and the machine C backend. It checks both zero signs, the
inexact flag from division in just one arm, and refusal on the wrong
closure, arity or rounding mode. The original VM bytecode still allocates
the selected pair.

The AI-authored standalone tier also supports a guarded variant when the
fields depend on open numeric arguments. `early-join-bytecode.ben` tracks
VM slots, pending pushes, the two tuple births and every arithmetic
operation along both paths. The tier requires the original SSA bindings
in the recovery records, matching field order at the two scalar phis and
numeric entry guards for every arithmetic argument. Either field can
also come directly from a parameter, a lexical alias or an immediate
integer load. Both fields contribute guard demands even if only one is
read, because tuple hashing observes both. The matcher checks parameter
identity and compares the binary64 bits of numeric literals, including
the sign of zero. A branch condition used only for control can remain
boxed. This proof is limited to a single diamond, 64 VM words,
64 VM slots, 32 parameters, 128 SSA values and no calls or backedges.
These conditional facts never enter the public function signature.

The AI-authored `BENDER_WPO_JOIN_LENGTH=1` extension allows a guarded
diamond to read the joined pair's length, including multiple reads
interleaved with projections and arithmetic. It requires
`BENDER_WPO_PAIR_JOINS=1` and, for AOT, `BENDER_WPO_AOT_MACHINE=1`.
The proof matches every `LEN` to the trusted builtin and the selected
tuple on both paths. Only the private scalar graph receives the number
2 at the original call location. Both recovery records retain the
ordered calls, callee constants and new result IDs. Both field guards
still apply when the program discards the count. The original bytecode
remains the fallback. This switch defaults off.

For a clean macOS ARM64 checkout with Apple Clang, Python 3, SBCL and
Chez Scheme, use fresh paths outside the tree:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-join-live test-install-aot
make NATIVE_EXECUTORS=1 bench-wpo-join-length ARGS="--out ../joined-run"
python3 -B bench/wpo_pair_report.py --joined ../joined-run ../joined.csv
```

`test-wpo-join-length` runs the scalar, proof and linked regressions
before measurement. Each of the three functions receives 100,000 warmup
calls and 100,000 measured calls. The two arms exchange the fields, so
the checksum alone cannot detect an incorrect branch. The driver checks
both arms separately in each program. A separate census requires 600,000
successful entries, no misses, 4,300,000 retired operations and the exact
per-PC totals on both paths. The exporter checks all 72 timed launches.

`early-join-entry.ben` rechecks the original words and frame shape, native
stack space, VM stack space, FP controls and GC budget. The branch
allocation preflight conservatively covers the original `push2` and
`mktup` checkpoints. A successful call hashes neither the returned scalar
nor a result record. Scratch copies preserve the FP effects of normalizing
the two numeric fields for tuple hashing. A late miss restores FP flags
and invokes the VM once at PC 0. A suspended fallback resumes at its
interruption point in the original VM frame. Quantum scheduling bypasses
the adapter.

`make NATIVE_EXECUTORS=1 test-wpo-join-live` exercises this path on the
same host with the stock runtime. It measures allocations across the
warmed tier call, verifies both branch results against the VM, and checks
pressure, breakpoints, late division failure, method dispatch and resume.
The diagnostic `early-live/invoke` API still returns a result struct.
`early-tier` uses `invoke-scalar` where only nil denotes a miss.

The AI-authored AOT consumer requires both `BENDER_WPO_AOT_MACHINE=1`
and `BENDER_WPO_PAIR_JOINS=1` in a WPO build. It runs only inside an
existing leaf executor. For a named function, the compiler can remove an
unused `LOAD_SELF` after semantic capture. The planner adjusts the
proposed anchors and repeats the full proof against the original words.
The first instruction must branch on an argument and both arms must
reach the same final `ret`. The caller already paid the CALL poll and
installed the frame. A successful entry publishes the return slot, counts
only the traversed PCs and leaves the `ret` to the ordinary return path.
Any guard miss leaves the frame and PC unchanged. Work-site profiling
disables this optimization because it can observe the omitted allocation.
The runtime also refuses entry during debugger stepping and when the VM
has a private checkpoint hook. A hit avoids the tuple's allocation debt.
This can delay later collections and weak-reference clearing, and change
allocation statistics. Entry requires room for the skipped checkpoints
without an intervening collection.

On the same host, `make NATIVE_EXECUTORS=1 test-wpo-aot-join` runs the
planner tests, links the generated executors and compares their outputs
to the no-JIT VM. A direct frame test checks the complete stack, PC,
pending interrupt, remaining quantum, allocation count and FP flags
across hits and refusals. A separate instrumented image counts committed
operations per PC on both paths. Forced fallback retires no operations
in the arithmetic fixture. In the parameter and immediate fixture the
original executor can still re-enter at interior PCs, so the regression
checks the full per-PC vector, including zero retirements at both tuple
constructors and the initial branch. The fixture sets
`BENDER_EXECUTOR_LEAF_MIN_CALLS=0` in both arms
to exercise eligible leaves without a training file.

For a clean paired comparison use a disposable checkout and a new external
output directory:

```sh
python3 -B test/wpo-spec-clean.py --pair-joins --measure --out ../join-run
python3 -B bench/wpo_join_report.py ../join-run/joins.csv --control ../join-run/control.csv
python3 -B bench/wpo_join_export.py ../join-run ../join-recheck.csv
cmp ../join-run/combined.csv ../join-recheck.csv
```

`make test-wpo-join-report` runs the offline checks with Python 3. The
exporter verifies the retained sources, generated C, binaries and sample
hashes, command sequence and probe totals. Probe columns repeat one
capture's totals across the 12 rows; do not sum them.
The [AI-run comparison](../benchmark-archive.md#scalar-fields-at-a-branch-join)
at `8eca59d9a` is retained under `Benchmark-results/bender-joins-8eca59d9a.zip`
(SHA-256 `dafc8f1176f41d53ed8fbcae527e64c58a89b3c35c6ba1dea31cbee9e498269b`).
The archived sources, binaries, disassembly excerpts and receipts yielded
the same CSV after extraction.

The standalone arms use `early-tier` and the same original source. The VM threshold
prevents installation and the machine threshold installs before timing.
Twelve alternating blocks each measure 20,000 calls per arm. The report
requires the analytical checksum, zero VM attempts, at least 90% native
hits per machine sample. The clean driver checks compiler and runtime
hashes before and after the run. Timings include standalone tier dispatch.
The separate strict C99 process prebuilds the same inputs, checks each
result, and times 12 batches of indirect calls to a non-inlined function.
The C median provides context only. The linked comparison times two
additional AOT images with telemetry disabled. They use identical input
rows and an ordinary Bender caller, with pair joins off and on. Each
launch warms up for 20,000 calls before timing 20,000 more. Compare
paired wins within each experiment; the standalone and linked callers
perform different dispatch work.

## Transitive calls in the portable backend

The AI-authored `early-call-tokens.ben` computes an ordered suffix of
boxed closure arguments for each function in a closed lexical region.
`token-contract` identifies local constructors in SSA order followed by
each child's suffix. `lower-guarded-calls-with-tokens` checks the entire
mapping against the current storage plan before forwarding the arguments.
It recomputes live GC roots at each call. The C executor checks actual
closure identity before reserving that call's poll.

For a straight-line chain of three capture-free functions,
`early-machine-chain.ben` checks each graph against its own original
bytecode. It records constructor order, pushed slots, frame sizes and
both CALL PCs separately from their SSA anchors. The AI-authored compiled
differential exercises the two-poll path and refuses a different closure
from the same definition. The fixture supplies rooted closures separately
and checks output against VM execution of the original constructors.
The narrower `emit-forwarding` gate also requires two arguments per
function, empty constant pools, and exactly `clo`, `push2`, `call`, `ret`
in both callers. Validation and lowering share a bounded immutable copy of the compiler
graphs and disassembly. The proof retains all three original instruction
streams, flags, arities, child positions and numeric constant bits. Only
structs can supply record fields: a small mutable table can have a large
backing store after deletions.

### VM-owned forwarding calls

The AI-authored `early-machine-chain-vm.ben` generates an experimental
linked adapter for a private lexical tree. The owner explicitly calls
`bender_ssa_chain_attach` with a rooted function and keeps the generated
code mapped for the VM's lifetime. The adapter checks existing ownership,
including explicit V2 registrations. The compiler never installs it by
default. Only the innermost definition receives an entry at PC 0.

The VM executes both constructors, argument pushes, CALL polls and
frame installations, including their collection checks. At the leaf the
adapter verifies adjacent frames, both saved CALL PCs, all three original
instruction streams, both actual closure identities and the bits of the
forwarded arguments. The two machine call sites correspond to polls the
VM has already paid. The adapter performs no further scheduler debit.
A guard miss keeps the leaf at its first instruction, preserving both
births. A hit writes one arithmetic result and leaves the original RET
to the normal return path. The linked controls disable native return
fusion to isolate this effect. This experiment retains the cost of both
VM calls and both allocations.

On Apple Silicon with Apple Clang, Python 3, interpreter interrupts and
the stock runtime, check the private ABI, linked adapter, installation
and fallback with:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-global-call test-wpo-machine-c test-install-aot
make NATIVE_EXECUTORS=1 bench-wpo-chain-vm ARGS="--out ../chain-control"
python3 -B bench/wpo_chain_report.py ../chain-control ../chain.csv
```

The last target reruns `test-wpo-chain-vm`'s linked checks and records
alternating pairs of 200,000 calls each. The same Bender loop calls
independent copies of the original function with varying numeric inputs.
The runner checks the exact result bits in two builds. `probe.csv` records
zero control entries and requires at least 99% successful arithmetic
entries in each attached batch. `samples.csv` times the same work with
those counters compiled out. Both use a single multiplication per leaf.
Use a clean checkout and rebuild the in-tree runtime at the same revision.
For offline export retain `chain.c`, `build.json`, `probe.csv` and
`samples.csv` together. The exporter checks the recorded compiler commands,
file hashes, analytical checksum and alternating order of all 12 pairs.
Run `make test-wpo-chain-report` to check rejection of altered captures.

## Evidence and limits

* **Contracts.** [Function specs and replay](../clj-spec.md#function-contracts-and-replay)
  record and exercise requirements. A bounded test result describes the
  tested inputs. It cannot prove a type, an effect or an object's lifetime.
* **Inference.** The compiler recognizes restricted literal declarations
  without invoking user code. A vector result can flow through resolved
  calls into the caller's private vector analysis. The caller checks the
  actual vector before specialized access, including when a producer
  violates its declaration. Public ABI hints and semantic SSA stay separate.
  A callee-first traversal carries an opaque leaf's nomination through
  acyclic wrappers. A separate analysis accumulates conflicting values
  across control-flow joins, pushed arguments, optional arguments and
   immutable captures. It tracks up to 64 pending arguments and keeps
   register evidence separate for each known stack depth. An exact count
   outside a resolved callee's arity cannot contradict a valid call.
   Spread arguments can hide positions; equal-depth joins can still lose
   precision. If the bounded solver fails to converge, it
  restarts ordinary analysis without return nominations. Predictions use
  the original disassembly's call sites; ordinary module analysis retains
  its resolved private edges.
* **Storage.** Checked signed reads can feed integer indices and stores.
  Double reads can reuse a vector cleanliness check at strip entry. The
  linked regression compares FP state, interrupted writes, slots, resume
  PC and remaining quantum with VM execution. A typed source still has to
  outperform the original program; see the [eight-block comparison](../benchmark-archive.md#guarded-vector-reads-and-table-updates).
* **Lifetime.** A reused table bucket lives only from a successful own-key
  lookup to a matching store. A callback that rehashes the table forces
  a new lookup on resume. The substring allocation remains. General
  storage placement and allocation elimination are open.
* **Calls.** Linked forwarding admits an exact capture-free child and
  validates the pending arguments. It keeps the original closure and
  pushes. Active V2 tracking, a possible child executor, or a failed live
  guard defers the tail call to the VM. This path does not cover general
   interprocedural inlining. A warm forwarding proof may reuse the
   child lookup only after a locked read confirms the same registry
   generation. Each entry still checks the live child and its attachment;
   publication invalidates the proof. The adapter checks the generation
   again before commit.
  The [return and forwarding measurements](../benchmark-archive.md#guarded-return-predictions)
   include the cost of wrong predictions and the forwarding regression.
   The [alternate receiver test](../benchmark-archive.md#alternate-receiver-layouts)
   measures a separate dispatch path for two of those mismatches.

### Clean Stage 1 integration checks

Use a disposable clean checkout on Apple Silicon with Apple Clang,
Python 3, Rosetta, the normal full-suite dependencies and the historical
`cfd899cfe` Git commit available locally for the callgraph comparison.
The AI-authored runner removes previous builds and test installation
outputs. Run these in order, with fresh external output directories:

```sh
make qualify-stage1-clean ARGS="--jit --out ../stage1-jit"
make qualify-stage1-clean ARGS="--out ../stage1-native"
```

The first invocation checks direct JIT execution, feedback and installation.
The second rebuilds with the production JIT policy, checks native and
machine backends, exercises the K-nucleotide control, compares golden
output and runs the full suite. Each invocation records the compiler
revision, artifact hashes, commands, elapsed seconds and exit statuses.
Individual logs remain available after the next cleanup.
The default comparison applies `test/fixtures/callgraph-golden-fp.patch`
to a temporary copy of `cfd899cfe`. It adds the reviewed integer guard
and helper to the reference emitter. The original reference generated
different C in 80 cases after the FP correction. All generated files,
logs and exit codes still go through the ordinary golden comparison.
Use `--golden-base REV` to compare with an unmodified reference.

### Additional guarded experiments

The AI-authored nested-loop regression in `test/suite-wpo-nest.ben`
compares VM and linked execution on aliased arrays. The loop reads
indices 1 through 3. A signaling NaN at index 0 previously raised
`FE_INVALID` during the speculative scan, even though the VM never
read that element. The ARM64 NaN-boxed prefix guard now tests unsigned
bits. Finite numbers, both zero signs and infinities qualify; every NaN
and nonnumber goes to the checked loop. Each read still reloads the
element after any earlier writes. Run `make clean`, then
`make -j6 NATIVE_EXECUTORS=1 all` and
`./build/bender --no-jit test/suite-wpo-nest.ben` with a C compiler
on macOS arm64 for the linked floating-point and mutation checks.
For the matched application comparison, use
`make NATIVE_EXECUTORS=1 bench-wpo-range-guards ARGS="--prefix --out ../prefix-run"`
with a fresh destination. The control substitutes only the bounds
emitter from `1449bd497`. Generated C must match except for those
guard expressions. Both arms must also complete equal, positive
numbers of unchecked reads in at least one changed strip at each size.
An inactive strip is recorded as zero only when its independent
activation, refusal and generic counters are all zero in both arms.
Applications with no changed guard are checked and left unscored.

At `6649c8d50` the [AI-run comparisons](../benchmark-archive.md#decoding-integer-bounds)
verified 24 prefix and 48 decoder launches. The decoder probes agreed
on 3,628,801 active strip entries for Fannkuch 10 and 10,000,003 for
N-body 5,000,000, with no range refusals or generic activations.
Ordinary and commit-probe builds passed the decoder refusal and
54-turn frame differentials. The local archive
`Benchmark-results/bender-guards-6649c8d50.zip` retains generated C,
linked images, ARM64 disassembly, counters, logs and timings (SHA-256
`37574c16b4e6f3b4c2ae7364e4c35d4bffe52b0d90dfc248017cfec16b211755`).
Both CSVs were verified again after extracting the archive.

The AI-authored [linked-copy experiment](../benchmark-archive.md#using-the-jit-inside-a-native-executor)
confirmed simultaneous JIT execution and trained native decisions in an
application. Fannkuch 9 regressed from 65.195 to 85.469 ms. The independent
switches and same-image control are documented in the [JIT guide](../jit.md).
The verified `bender-linked-copy-671ac47ce.zip` in the local
`Benchmark-results` archive contains both captures, CSVs, build hashes,
commands and selected gate logs (SHA-256
`3870c23e92e56a364411060b91b4595574d9ff2f494742dc969da516c7694349`).
The same-image control lost all 12 Fannkuch pairs. Its verified archive
is `bender-linked-pairs-f1683f344.zip` in the same directory (SHA-256
`09ca37b08b44e8db820604200599a4321cc26a113e42ab8b9ec553b308798cbd`).

The [Boolean storage comparison](../benchmark-archive.md#unboxed-booleans-in-portable-machine-c)
includes private calls and three linked controls. The verified local
archive `Benchmark-results/bender-predicates-038e5765a.zip` contains the
samples, disassembly and original logs (SHA-256
`dd49c5892edd2068c8c488b0ad93cff12c50a9fff4d89599cbbc32a8f3b44dc7`).
The timing runs, linked recovery checks and installation passed. The
subsequent machine group could not create scratch directories because
the supplied `XDG_CACHE_HOME` did not exist. An AI-run clean repeat at
`038e5765a` created the cache and AOT directories before running
`make NATIVE_EXECUTORS=1 -s -k test-wpo-machine-c test-wpo-aot-machine test-wpo-global-call`.
All three targets passed. The CLI and both archive hashes stayed fixed
through those checks but differed from the timing build; only the header
matched across builds. The repeat supplies correctness evidence only.

The AI-authored [ordinary array induction](../benchmark-archive.md#ordinary-array-induction)
experiment reuses guarded endpoints for reads and direct numeric stores.
The clean `52f347b9c` planner passed 40 assertions. Recovery tests matched
the VM over 54 turns per configuration with both normal and commit-probe
builds. They include a fractional upper bound that previously set an extra
floating-point exception flag before the first access. The verified local
archive `Benchmark-results/bender-array-52f347b9c.zip` preserves the
commands, logs, generated C, disassembly, timing capture and CSV (SHA-256
`8f9be1d03a82ba58bcddc3016a6c3fe067ce53984dd048baabcac5935c4ce849`).

The AI-run [guard comparison](../benchmark-archive.md#speculative-integer-checks)
at `b55be46cc` isolated the cost of that correction: +0.67% on Fannkuch
and +3.44% on N-body. The verified local archive
`Benchmark-results/bender-range-b55be46cc.zip` contains the build logs,
generated sources, hashes and all 48 launches (SHA-256
`467faabe1fc1630beb7fef494485bcc2b0b292f214559c67abd8524563449599`).
See [build profiles](wpo-build-profiles.md#everyday-commands) for the rerun.

The `0b9dbc13b` follow-up keeps the signed-zero check in integer registers
and replaces a variable mask with one bounded left shift. The AI-authored
test checked 221,184 binary64 patterns with a pre-existing exception flag.
The local archive `Benchmark-results/bender-range-shift-0b9dbc13b.zip`
contains the verified results, generated C and ARM64 strip disassemblies
(SHA-256 `33642cefa74bbf8578d063686a28faacaf66fd4b88fdad6d5372af0fb1be65db`).

The AI-authored `BENDER_WPO_INDUCTION=1` and `BENDER_WPO_VECTOR_REUSE=1`
passes are independent and default off. The former checks integral live
endpoints and vector length before a single-latch S32 loop. The latter
retains a previous f64 load across writes only within a basic block
and only if the source and intervening destinations have distinct owning
blocks. Aliases and borrowed storage take the checked load. The original
poll charges and recovery slots remain in both paths.

The [signed induction run](../benchmark-archive.md#signed-vector-induction)
recorded 70,567 completed accesses but only two paired wins. The linked
follow-up at `2d1520e6e` observed 20 in-place refills with the scheduler
feature enabled and zero with it disabled, in both induction modes.
The differential collected between 97 interrupted turns per mode and
checked that a failed S32 conversion after a successful store left
exactly one committed store in the probe.

`BENDER_WPO_NESTED_INDUCTION=1` independently selects eligible inner
loops in a native strip. Each new invocation checks both live endpoints
after its first successful comparison. A failed check resumes at the
first body instruction. The AI-authored Fannkuch control keeps S32
flow and the outer induction switch on in both typed builds. It requires
successful inner-loop accesses in a separate probe before taking timings.
At `02924f508` the AI-run probe counted 142,440 such accesses. The
linked differential matched the VM across 55 interrupted turns per mode,
including FP status and all parked slots. It recorded 20 scheduler refills
with refill enabled and zero when disabled. Despite these checks, enabling
nested induction lost 8/8 timing pairs (539.30 to 603.12 ms).

`BENDER_WPO_NESTED_SHADOW=1` additionally reuses both exact integer
endpoints when the current strip already uses them for the comparison.
The AI-authored guard retains the signed range and length checks. If
either fact is missing it still checks both original doubles. The linked
test reloads an endpoint from the mutated vector and compares generic
body interruption, recovery and short-vector failures with the VM.
At `41e315a7c` the AI-run differential passed 55 interrupted turns
and 27 turns with a generic prefix per mode, with 20 enabled and
zero disabled refills. The timed and instrumented executors had
identical C. At size 7 the probe recorded 18,508 entries using exact
integers and 142,440 completed accesses. The
[size-10 comparison](../benchmark-archive.md#signed-vector-induction) took 606.15 ms
without reuse and 543.94 ms with it (8/8 wins).

On macOS ARM64 with Apple Clang and Python 3, use fresh output directories:

```sh
python3 -B test/wpo-spec-clean.py --induction --measure --out ../induction-run
python3 -B bench/wpo_spec_report.py --induction ../induction-run ../induction.csv
python3 -B test/wpo-spec-clean.py --nested --measure --out ../nested-run
python3 -B bench/wpo_spec_report.py --nested ../nested-run ../nested.csv
python3 -B test/wpo-spec-clean.py --shadow --measure --out ../shadow-run
python3 -B bench/wpo_spec_report.py --shadow ../shadow-run ../shadow.csv
python3 -B test/wpo-spec-clean.py --reuse --measure --out ../reuse-run
python3 -B bench/wpo_spec_report.py --reuse ../reuse-run ../reuse.csv
```

The separate `BENDER_WPO_MACHINE_BRANCH_CALLS=1` experiment admits one
acyclic two-arm caller with two distinct, closed numeric children. The
adapter verifies all three bytecode images, requires VM and native stack
room, checks collection pressure and V2 state, and commits two real
closure allocations plus the selected call poll on success. Refusals
leave the caller at its original entry. Run `make NATIVE_EXECUTORS=1
test-wpo-global-call` after a clean native build. Mandatory execution
requires `/usr/bin/cc` to be Clang, a supported 64-bit target, and the
stock runtime with allocation and GC telemetry. The test checks both
poll modes against the requested setting and separately forces fallback.
GCC builds exercise fallback only. The 32 KiB committed-stack admission
margin assumes the stock allocator and FP helpers; it has not been
qualified for replacement allocators or sanitizer instrumentation.

The AI-authored integration with `BENDER_WPO_TEXT_LENGTH=1` first
prices the private calls and boxed builtin results in the same batch.
The caller's lexical sites must cover both children exactly. Each
immutable `length` needs a separate proof against its child's original
instructions, including the receiver's origin and the actual `LEN` PC.
The compiler then replaces those observations with numeric literals and
solves storage again across the three functions. The second solution
must retain the same lexical targets. Original and rewritten value IDs
are recorded separately. Neither the proof nor the original conversion
prices permit a generic call to enter machine code.

`make NATIVE_EXECUTORS=1 test-wpo-global-call` also checks the joint
plan, scalar rewrite, linked literal guards and fallback. This extension
is confined to the standalone branch adapter. It gives no application
speedup estimate.

## Reproduce

Use a clean macOS ARM64 checkout with Apple Clang and Python 3. The
storage driver runs `make clean` and verifies the revision before testing.
Keep Make invocations sequential. `test-callgraph-golden` also needs the
base commit available locally.

```sh
python3 -B test/wpo-spec-clean.py --storage --out ../storage-check
make NATIVE_EXECUTORS=1 test-wpo-spec test-wpo-aot-forward
KNUCLEOTIDE_TABLE_REUSE=1 make NATIVE_EXECUTORS=1 test-game-knucleotide GAME_KNUCLEOTIDE_AOT_FLAGS=--native
make NATIVE_EXECUTORS=1 test-native-registry-matching test-native-registry-hint-vm test-native-frame-v2
make NATIVE_EXECUTORS=1 test-callgraph-golden CALLGRAPH_GOLDEN_BASE=cfd899cfe CALLGRAPH_GOLDEN_FP_FIX=1
make NATIVE_EXECUTORS=1 -j6 -k test
```

To measure return candidates and forwarding separately, use
`python3 -B test/wpo-spec-clean.py --results --measure --out ../spec-results`.
This runs `bench-wpo-spec-results` and `test-wpo-aot-forward` after a clean
build. The first measures a caller updating a dynamically selected result
two million times. Only the double vector matches the declaration. Both
the float vector and ordinary array exercise the cost of a wrong prediction.
The second times a pair of capture-free tail calls repeated 200,000 times.
Both use alternating launches and count execution in separate probe builds.
Export the 68 launches with
`python3 -B bench/wpo_spec_report.py --results ../spec-results ../spec-results.csv`.

## Representation across calls

The AI-authored [call planner](../../tools/wpo/early-call-representation.ben)
checks every declared call against a fresh storage selection. It matches
the caller, value, anchor PC and target and prices both sides of the
private ABI. A boxed function argument carries each child identity. A
wrong target or an omitted site rejects the plan. Numeric conversion at
a join belongs to a particular predecessor; conversion of a call result
belongs to the successful continuation.

`make NATIVE_EXECUTORS=1 test-wpo-global-call` checks the choices at
multiple call sites. `make NATIVE_EXECUTORS=1 test-wpo-machine-c` compares
separate compiled C bodies with the VM, including a second-call refusal
after the first call changed FP status. The single-child forwarding path
and the optional two-arm path above have linked entries. Other nested
constructors without verified live closure identities stop at planning.

## Ordinary array WPO evidence at ebf80055b

The AI-run [benchmark panels](../benchmark-archive.md#ordinary-array-wpo) use
`ebf80055b3c8d98e5e908ac4a1e94500229723fb`. This build checks the linked
runtime's barrier policy before eliding barriers in counted transfers,
guarded writes or their boxed executor replay. The differential linked
the same generated C to both runtimes: the stock runtime reported one
write commit and three copied elements in the respective cases; the
full-barrier runtime reported zero fast-path commits and matched the
VM's barrier counts (two for the write and three for the transfer).
The transfer test matched 14 VM cases per configuration, including
forced deoptimization, full barriers and retirement census. The
read-only and mutable helper tests matched 13 and six cases per
configuration respectively, including the opt-in and refusal paths.
Install, diagnostic and offline report tests also passed in the
archived qualification.

The read-only helper uses local storage and permits at most 128 taken
backedges per call. The write helper additionally needs at most 128
destination elements and disjoint backing from its other array
arguments. It stages mutations and publishes only the overwritten
elements after reserving the call, backedge and callable-read polls. A
refused call leaves the arguments and array available for VM replay
with the original floating-point state. A successful transfer reserves
the polls for a batch of at most 128 elements. A mixed-runtime barrier
fallback preserves the generic store behavior. See the
[transfer limits](#counted-transfers-between-ordinary-arrays) and
[length controls](wpo-build-profiles.md#wpo-controls-for-compiler-engineers).

The emission census compared WPO, leaf, CFG, loop and write modes.
The four positive fixtures emitted 3 leaf, 3 CFG, 6 read-only loop
and 2 write sites in their respective modes. The only application
site was the Fannkuch write; the read-only planner refused its
`call1`. Other refusals included constant-pool references and an
out-of-shape helper. No storage diagnostic output was truncated.
Emitted sites do not establish live use or account for VM replay. The
Fannkuch panels use a copied-element or commit probe; the loop panel
counts successful guarded calls. Those are separate instrumented
launches from the timings, and none is a whole-program retired
instruction census. Ordinary retirement census disables the transfer
fast path.

The local external archive
`Benchmark-results/bender-array-all-ebf80055b.zip` retains command
records, logs, JSON, captures and the three tracked CSVs (SHA-256
`ec634c2283877ce245f208e8dca87eda8ddfff45d41fa51d2dc4b88dcd152bdc`).
The CSVs extracted from it matched the tracked downloads byte for byte:
[transfers](../../bench/results/wpo-array-transfer-ebf80055b.csv),
[writes](../../bench/results/wpo-array-write-ebf80055b.csv) and
[read-only loops](../../bench/results/wpo-loop-length-ebf80055b.csv).
The capture retains linked binaries for all panels and disassembly for
the loop and write panels.

### Historical pre-fix external archives

These AI-run captures predate the linked-runtime barrier fix. They are
retained separately in `Benchmark-results` as historical measurements
and excluded from the corrected panels.

| Revision and experiment | Local external archive | SHA-256 |
|---|---|---|
| `3324d7717` counted transfer | `bender-array-transfer-3324d7717.zip` | `3abe7645a488d15e8760db1ff1c99407b17b9a701c16c9b34de32c9d01bb5772` |
| `f49583aaa` guarded write | `bender-array-write-f49583aaa.zip` | `2487f3f0a77b46c89c123dd59ff21c004aa9fa50891a0315fd8e3b32e906a889` |

### Rerun the corrected array panels

Use a clean, disposable macOS ARM64 checkout of `ebf80055b` with Apple
Clang, `objdump`, Python 3, SBCL and Chez. Start from fresh external
output paths. The first command cleans and builds with native executors,
then runs the transfer tests and measurement. The following commands
reuse that build.

```sh
python3 -B test/wpo-spec-clean.py --array-transfer --measure --out ../transfer-run
python3 -B bench/wpo_spec_report.py --array-transfer ../transfer-run ../transfer.csv
make NATIVE_EXECUTORS=1 test-wpo-unboxed-length test-wpo-notes test-install-aot \
  test-wpo-length-write test-wpo-array-write-report test-wpo-array-length-report
python3 -B bench/wpo_length_coverage.py --out ../length-coverage
python3 -B bench/wpo_array_length.py --loops --out ../loop-run
python3 -B bench/wpo_array_length.py --loops --verify ../loop-run --csv ../loop-length.csv
python3 -B bench/wpo_array_write.py --out ../write-run
python3 -B bench/wpo_array_write.py --verify ../write-run --csv ../write.csv
```

The three exporters also verify an existing capture without repeating
its timings. To inspect static ARM64 sizes, use `objdump -d
--no-show-raw-insn` on `transfer-run/storage/fannkuch/off` and `on` and
compare the `_nx_1` bodies. The write capture retains the
`_nx_wpo_unboxed_1` body in `on.disassembly`; the read-only report records
the linked helper counts and checks the call edges against its
disassembly. The published timings and CSV copies are checked by
`test/suite-bender-doc.ben`.

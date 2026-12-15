# Profile collection, trained execution and direct JIT

AI-authored handoff. Use the [branch map](README.md) to restore named
revisions. P1/P2 landed at `8ce584543`: two replayable observations,
installation on the third build, with source/tool/target identity. Retest
that sequence whenever recording, profile schema or backend policy changes.

## P10

**Target:** +10–15% retired instructions for collection with equivalent
specialization decisions or explicitly measured differences. The target is
unmet. Start with `git show 95c3af4d4:docs/internals/pgo-cheap-profiling.md`
and `git show 33072e887:docs/internals/p10-strip-shadow.md`.

### What is saved

* `c533f3247` fixes prefix weighting and periodic bias. Record 4,096 exact
  eligible events, then one position per block of 16 using fmix32 and
  weight 16. Reset the clock with the profile. `2c9e057e1` reduced
  check-size profiled instructions 4.35% and RSS 0.28%; collection
  overhead still +38.50%. This is not a bench-size result.
* `2949ca647` moves cache, counters and clock with the VM heap. A parked
  heap used to return `calls=1`, weighted edges 4095 instead of 4096.
  The two-heap oracle now gets 4096, 4112 and 1 after reset. Save/load
  requires the latest quiescent snapshot and exclusive ownership.
* `f2c720ef0` uses the saturating generation issuer; token zero disables
  deferred events. Stop detaches before callbacks and roots the retiring
  table across the final major. A callback-started profile survives.
  Avoid weak function materialization during active collection.
  `BENDER_PROFILE_STOP_SUSPENDED=0` reproduced an unjudged `:func` in the
  peg callback (4/5 assertions). `fc0798c6e` removes that bypass and tests
  it in a fresh child alongside an ordinary successful stop.
* `c78e3bd8b` from `2949ca647` moves automatic
  destinations and workload metadata to `vm_auto_profile.c`. Before the
  fix A could publish to parked B's destination. Both swap tests passed
  there. `3c56480f4` reconciles `vm.c`, `state.h`, boot amalgamation,
  Make and Meson with `95c3af4d4`.
* `d975bd7d8` copies the first effect reason into the armed workload.
  A process-global reason incorrectly changed both the writer and a clean
  VM to `side-effect-network`. Note thread effects on the submitting VM
  before worker dispatch, including reused pools, routed spawns and lazy
  lanes. A daemon created by an earlier workload still escaped detection:
  `abecfd332` covers delivery; `0e7457b0a` covers observing queue depth,
  fullness and closed results before the early return. Plain and isolated
  channels stay local. Both swaps passed at `-O0` normally and with both
  verifier arenas. Optimized results at `abecfd332` exclude the last fix.
* `95c3af4d4` adds the private numeric-strip recorder in
  `src/core/profile_strip.{h,inc}` and an instrumented fixture. The
  ordinary helper still refuses profiling. The live tests passed 21
  cases each in normal and verifier arenas 0/1, covering all 16 sample
  positions. VM-swap and inline passed too. This is diagnostic evidence.

### Protocol and remaining independent review findings

The instrumented driver branches at PC 3, pushes at 5, calls at 7, polls
at latch 10 and exits at 11. The outer helper calls at 1, the child reads
at 2, both return at 4. Three iterations produce 22 events, 16 eligible
ticks and 12 polls. Exact successful/late failure/exhaustion/interrupt
prefixes are 22/8/8/6. A reset after publication invalidates the old batch.
Compare same-image descriptor presence for native call-edge subtotals.

Require a warm cache line, numeric signature, initialized call-edge slot,
rooted exact closure, valid code epoch, generation, cycle and current fiber.
Reserve whole trees before effects, discard children on late failure,
publish the first unexecuted original PC and drain the committed prefix
once. Record call before call-edge. Branch and receiver use the site
clock; returns do not. `PUT`/`PUT_INDEX` are not receiver events.

Before any normal emitter can opt in:

1. **Stack growth.** `f801ce019` checks physical capacity through the
   bound fixed-arity call tree. One byte below major pressure, stacks of
   15 and 30 slots require growth at the first push and child frame
   respectively. VM and native refusal each collect once and interrupt
   at child PC 2. The diagnostic passed normally and in verifier arenas
   0/1 at `-O0`. At 32 credits the 30-slot case refuses and collects;
   31 slots permit three trees with no collection. Prove any additional
   unbound pushes before expanding it.
2. **Fallback.** `f801ce019` exercises real entry refusal (`-1`).
   Exiting to PC 2 alone lost the PC 3 branch on immediate native reentry.
   The disposable profiled executor now allows only the header and one
   batch. Native dispatch stays enabled during the actual refusal.
   In `tools/native-loop-strip.ben` and `tools/loop-executor.ben` ensure
   cold/colliding lines, absent signatures/edges, changed identity and due
   GC reach observation-preserving dispatch at the first unexecuted PC.
   `0979ada05` fills 29 of 32 events naturally; the fifth tree refuses
   before pushes. Still test a root branch with no slot available.
3. **Completeness.** `6d3476afb` validates observed paths and finite
   arguments/results by bits before accepting the tree. `4b0863660`
   checks the detached parent capture against the exact closure; peers
   sharing definitions gave 6 and 8 on the VM. `0979ada05` requires
   independent continuations and reserves a latch before its poll.
   Generalize only with proven silent spans, rooted identities and
   non-reentrant polls. A late validation error must
   never replay a committed helper. Compare every bucket, tag mask,
   numeric range, signature and poll with an independent VM run.

`7ec6430ba` handles both empty header refusal and `-1` after a successful
latch (five credits, seven committed events, resume PC 2). The private
fixture passed budgets 1–13 and an external request at PC 10 retaining
one credit. The owned scheduler turn expires once, parks or refills in
the VM, and resumes through nine polls. The strip never carries a live
batch through refill. Normal and verifier arenas 0/1 passed with the
matching `0979ada05` runtime at `-O0`. Review cleared the five-credit
case. `5479e6726` validates the interrupted frame before inspecting it
and clarifies that refill accounts for the second task run in place;
the same three checks passed. General emitter admission and the cost
target remain open.

The AI-run optimized `abecfd332` control passed both VM swaps and strip
shadow normally and in verifier arenas 0/1, GC reentrancy, VM-inline,
GCC syntax and 15 PGO, profile, pool, lane, event and thread suites.
The same gates passed at `6d3476afb`, before the exact closure,
continuation and scheduler fixes. `7ec6430ba` subsequently passed the
optimized controls, both arenas, GCC and 16 focused suites including
quantum refill. This precedes the entry/return changes below.

**Opt-in boxed pilot.** `d3edc057c` adds the generated entry gate
`BENDER_NATIVE_PROFILE_DISPATCH=1`. Without a proven provider it exits
to the VM on every profiled entry. The unmodified image lost branch
counts before the change. Afterward 261 runs (4,176 eligible ticks)
matched the VM across sampling, branches, signatures, ranges, receivers
and call edges. `eea6755d3` restores the gensym sequence and passes
outline counters through the normal flush, including `-1` after a
successful prefix. The new 29-op/three-edge check failed before repair.
Normal and both verifier arenas passed. Disabled fixture, SHA-256 and
OpenSimplex C matched `5479e6726` byte for byte. `2af8acbff` reproduces
a finalizer starting profiling at return GC. The direct continuation
skipped the next branch. Reentering via the trampoline at `CALL+1`
fixes it. `ccdb64564` combines both fixes; six return cases and the
strip trial passed normally and in both verifier arenas with a compatible
archive and the corrected return translation unit.

**AI-authored private emitter `33072e887`.** A separate generated scalar
outline uses detached numeric helper captures and fixed event counts.
`test-p10-strip-shadow` compiles it directly without the Python rewriter.
The VM seeds the first iteration. The following 15 events, 260 full
drains and 4,176 total ticks match the VM projection. Also passed: real
guard failure at a nonnumeric read (only the branch survives), growth,
13 poll budgets, both refill settings and a 28-event capacity exit at
the header. The old instrumented arm separately exits after 29 events.
Clang normal and both verifier arenas passed with the compatible
`0979ada05` runtime. GCC-16 compiled the generated harness to an object;
linking it to the Clang archive failed on `___emutls_v.bender_vm`.
Use a matching compiler/runtime. Default and dispatch-only C matched
`ccdb64564` for the fixture, SHA-256 and OpenSimplex. The latter two have
zero observed strips. Branching helpers, nested loops and writes still
require separate proofs.

The later AI-run optimized rebuild at `33072e887` passed the two VM swaps,
shadow and return checks normally and in both verifier arenas, GC reentry,
VM-inline, GCC-16 syntax, 16 focused suites and all 542 byte-identical
goldens against `7ec6430ba`. See `bender-p10-emitted/build/qualification-3307/`.
These receipts cover the initial emitter, before the later path changes.

**AI-authored repeated-site pilot `a20c0469b`.** Each occurrence is
identified by parent site and original call PC, even with a shared capture
handle. Parents at PCs 7 and 12 each call a child at PC 1. The result is 6
with 14 polls. The cold drain has 13 events, later capacity exits have 24.
All 260 VM/native comparisons passed normally and in verifier arenas 0/1
with the compatible runtime. Branching and 37-event controls kept the
ordinary strip and declined the private arm. GCC compiled the harness
object. Default and dispatch-only C matched `33072e887` byte for byte on
both fixtures, SHA-256 and OpenSimplex. Only the repeated fixture changed
with the private arm enabled. Neither extended workload is admitted.

Independent static review cleared the admitted release path but identified
two qualification issues. The root and helpers must occupy distinct lines
of the 64-line direct-mapped profile cache for the positive drain assertion.
`BENDER_DEBUG` can replace stack storage even when the frame fits; decline
the private batch there. `81e4176c9` checks both. `1233314bd` combines
the change with `6e42db5c3`. The rebuilt `-O0` runtime passed both VM
swaps, the strip diagnostics and direct return cases; the latter two
also passed both verifier arenas.

**AI-authored compression pilot `6bf0db76f`.** The read-only `process-block`
loop at PCs 80–142 now executes with 15 call/return pairs, eight receiver
reads and two branches per iteration. The private buffer holds 40 events.
Full committed latches can reopen after publishing the header and draining;
the cold block went from 32 to 63 native iterations out of 64. The
`test-p10-strip-shadow` harness now compiles the real benchmark's C and
invokes its original definitions through a factory. It checks four blocks
and one error (254 full drains), interrupted PCs 101/102/142, failed read
at 101, VM error at 105, 2,696 polls on the uninterrupted block and all 13
profile fields. Both GC/heap/old-holder verifier arenas passed, including
the return-side tests. GCC-16 compiled the generated harness object.
Default and dispatch-only C matched `1233314bd` on both fixtures, SHA-256
and OpenSimplex. The latter still admits no observed strip. The SHA-256
schedule writes remain outside the pilot. The factory detaches captures;
verify actual coverage on a complete AOT image before inferring savings.

**AI-run complete image `f9c6111c4`.** At `6bf0db76f` the image opened
322,660 batches and drained none: the top-level lexical environment was
still on the running stack. The private loader, binder and drain now
accept a strict same-fiber ancestor after checking frame links, owning
environment, slot count and non-overlap. The tests reject invalid
offsets and other fibers and compare numeric evidence bit for bit.
The `-O0` runtime passed normal and both verifier arenas, GCC-16 harness
object compilation and eight byte-identical default/dispatch-only C
comparisons. With profile-selected continuations the SHA-256 check
recorded 317,695 complete compression iterations, 322,659 drains and
12,712,764 events. Both profiles and downstream C matched byte for byte;
OpenSimplex passed as a no-entry control. The unoptimized paired smoke
test showed essentially flat profiled instructions. Do not infer a speedup.

On arm64 macOS with Clang and Python 3, run in a clean optimized build:
`make NATIVE_EXECUTORS=1 check-profile-strip SAMPLING_OUT=build/sha-check ARGS='--pairs 4' </dev/null`.
Repeat with fresh output directories for `STRIP_BENCHMARK=opensimplex`,
`ARGS='--pairs 4 --profile-continuations'` and `SAMPLING_SIZE=bench`.
`509c00914` requires 99–100% coverage of the compression iterations
derived from the padded input lengths. It compares every measured
profile with the reference outside the timed process. The AI-run
forced-continuation `-O0` smoke pair had 317,695 full header drains out
of 317,696, identical profile bytes and identical downstream C. The
runner rejected 1, 314,519 and 317,697 full iterations and a replaced
profile. This tests a private path; production entry remains closed.

**AI-run optimized `f9c6111c4` check-size control.** Both verifier
arenas, VM swaps, inline, GC reentry, GCC-16, 16 focused suites and all
542 goldens against `1233314bd` passed. Four pairs per setting:

| Workload | Continuations | Profiled candidate / profiled base, instructions | Profiled / off, candidate instructions | Profiled candidate / profiled base, peak RSS |
|---|---|---:|---:|---:|
| SHA-256 | default | 0.9631 | 77.88 | 0.9994 |
| SHA-256 | forced | 0.9631 | 77.61 | 1.0012 |
| OpenSimplex | default | 0.9999 | 39.95 | 1.0028 |
| OpenSimplex | forced | 1.0000 | 39.97 | 0.9959 |

The `509c00914` post-check compared all 32 timed profiles with their
respective references byte for byte. In each setting both untimed
profiles also matched, as did downstream C. Each enabled SHA trial
covered 317,695 of 317,696 compression iterations. OpenSimplex was a
no-entry control at this revision. See `bender-p10-image-check/build/qualify-f9c6/`
(`postcheck-509c.json` plus the four `results.json` files). These
figures predate the schedule, pixel, span and sample-clock changes.

**AI-run optimized numeric drain `b7634247d`.** The focused, VM-inline,
swap, GC reentry and two verifier checks passed. The same four-pair
check-size comparison saved 10.98% / 10.99% of profiled SHA-256
instructions (default / forced continuations); RSS +0.25% / −0.31%.
Profiling still cost 71.98× / 71.71× the unprofiled candidate. OpenSimplex
remained a no-entry control at 39.96× / 39.94×. Within each setting all
ten profiles and both downstream C digests matched. Receipts:
`bender-p10-numeric-check/build/qualify-b763/`.

**AI-run optimized schedule and pixel pilot `8b7922711`.** The focused,
inline, GC reentry, swap, verifier and GCC-16 checks passed. In each of
four check-size panels the ten profiles and both emitted C hashes
matched. Against profiling on without the private path, SHA-256 retired
22.31% / 22.32% fewer instructions (default / forced), still 63.11× /
62.93× profiling off. **OpenSimplex regressed 27.25% in both settings**,
to 51.28× / 51.30× profiling off. RSS changed less than 0.6% in all four
comparisons. The pixel path now runs (1,048,575 pixels and 37,234,944
events), unlike the earlier no-entry control. Compare later span and
sampling changes before deciding whether to retain this path. See
`bender-p10-floor-qualify/build/qualify-8b79/`. Keep production closed.

**AI-authored private numeric drain.** `f41a9310d` reuses preflighted
cache lines and matching signatures only within the synchronous drain.
The first 63 calls and every 64th tick use the VM recorder; other numeric
calls update exact counts without reboxing or looking up the signature
again. Per-site edges and captured closures remain checked. Independent
Sol review found no scoped mismatch. VM and trial each recorded 17,731
hits and four misses in the compression fixture. Both verifier arenas,
return observation, VM swaps and GCC-16 VM syntax passed. `b7634247d`
forces a real cache collision after preparing a branch. Both opener
and drain refuse without recording a branch, even across rewarming;
normal and both verifier arenas passed with refill off and on.

One forced-continuation, check-size `-O0` pair at `f41a9310d` measured
39,623,226,350 → 35,922,733,111 instructions (−9.34%) and 12,058,624 →
12,353,536 bytes peak RSS (+2.45%) for observed vs refused within the
same image. The observed arm was still 133.61× its unprofiled control.
All 317,695 complete iterations and identical profiles and C were
verified. Use the optimized paired command above before judging speed.

**AI-authored grouped binding `1bb3d263c`.** Repeated occurrences of
one captured handle share its descriptor, arity and signature check.
Validate each parent, PC, edge, capture and frame limit before publishing
the group. The repeated-site negative control needs both sets of rooted
closures; initializing the peers after the early return crashed the test.
Normal and both verifier arenas passed 260 repeated pairs, 254 compression
drains, return observation and both swaps. GCC-16 syntax passed. Sol
review found no scoped blocker. One forced-continuation `-O0` check pair
measured 39,579,689,148 → 32,588,617,740 profiled instructions (−17.66%)
and 13,107,200 → 13,205,504 bytes RSS (+0.75%). Both profiles and C
matched over 317,695 full iterations. At 121.08× unprofiled instructions
this is far from the P10 target; it is not an optimized measurement.

**AI-authored schedule prefixes `a472dee37`.** Keep the real `put` at PC
67, GC checkpoint, increment and latch in the VM. An observed root prefix
from PC 24 publishes the pending word and index and drains 33 events
before the store. The harness checks the original destination is still nil
or just beyond the current array. Normal and both verifier arenas matched
381 pre-store exits (48 before VM growth), 446 compression iterations,
27,243 cache hits, four misses and all 13 profile fields. Interrupts
matched at PCs 27, 66, 69, 101, 102 and 142 with a major before resuming.
GCC-16 compiled the harness object and checked the VM. Eight default
and dispatch-only emissions matched `1bb3d263c`. Independent Sol review
cleared the prefix and requested stronger first-slice coverage.

One forced-continuation `-O0` check pair matched the reference profile
and generated C, recording 238,271/238,272 schedule prefixes and
317,695/317,696 complete compression iterations. Check the two 99–100%
coverage gates independently. Observed vs refused profiling cost
39,673,576,787 → 31,266,693,942 instructions (−21.19%) and 13,090,816 →
13,139,968 bytes RSS (+0.38%). The observed run still cost 116.49×
unprofiled instructions. OpenSimplex remained a no-entry control with
matching output, profiles and generated files. See
`git show a472dee37:docs/internals/p10-strip-shadow.md` for exact reruns.

**AI-authored helper branches `e4c1cc201`.** Reserve the longest
forward path by adding each event cost to the maximum successor cost in
reverse PC order. Commit only the observed arm after the outer return.
Normal and both verifier arenas passed 260 VM/native pairs, 19 polls,
early returns, flipped-branch refusal, nil lookup replay and oversized
refusal. The SHA fixture also checks prefix counts before resuming the
three interrupted schedule slices. GCC-16 VM syntax and twelve paired
emissions (default, dispatch-only, private) matched the previous build.
Independent Sol review cleared this change and requested coverage for
variable events propagating through a straight-line parent.

**AI-authored OpenSimplex prefix `d6284c24b`.** A nested exact floor
call requires a live core function, matching constant load on the executed
path, finite operand, one argument slot and C-frame capacity. It consumes
a poll but no sampling tick. A branching child under a straight-line
parent passed 260 VM/native pairs, including a separate eight-credit stop
at child PC 7, major collection and resume. The full strip fixture,
return observation and both VM swaps passed normally and in verifier
arenas 0 and 1. GCC-16 checked `vm.c` and compiled the generated image
object. See `git show d6284c24b:docs/internals/p10-strip-shadow.md`.

The first attempt used 39 slots on its longest path and recorded only
524,288 pixels: the VM ran the next iteration after a partial buffer
returned to the header. Now publish before `addim` at PC 18, with both
the increment and latch in the VM. Keep the 99–100% pixel gate and the
control that refuses batch open. One forced-continuation `-O0` check
pair per workload matched output, profile bytes and downstream C:

| Workload | Recorded | Profiled instructions, refused → observed | Peak RSS change |
|---|---|---:|---:|
| OpenSimplex | 1,048,575/1,048,576 pixels | 38,530,708,798 → 42,436,491,416 (+10.14%) | −1.09% |
| SHA-256 | 317,695 full, 238,271 prefixes | 40,087,857,422 → 31,752,812,156 (−20.79%) | +0.27% |

OpenSimplex performs 1,049,599 drains, each rechecking bindings and the
executed bytecode after commit-time validation. Measure validation costs
before attributing the regression. Both observed arms still exceeded
100× unprofiled instructions. Keep production refusal.

Independent Sol review cleared the private floor proof and requested
live refusal coverage. `f555a1255` tests one missing C-frame slot, an
infinite capture and multiplication overflow in generated code. The
first case grows the stack in the VM. All three preserve the result,
12 polls and profile evidence normally and in both verifier arenas.

**AI-authored bounded span experiment `95370977f`.** Retain both
validation passes, replacing the per-word switch with an opcode table.
Count pushes in a wide accumulator: unclassified words cost 255, greater
than any legal argument count. Tests include a breakpoint, an omitted
call, a 256-push span and a 1,023-word silent span. The shadow, return and
swap checks passed normally and in both verifier arenas, plus GCC syntax.
Use only `build/span/frozen-{opensimplex,sha256}/results.json`; a concurrent
rebuild invalidated the earlier comparison. The frozen `-O0` smoke pairs
kept the same event counts, profile bytes within each image, and generated
C. Across worktrees only source path prefixes differed in the profiles.

| Workload | Profiled instructions, refused → observed | Peak RSS change |
|---|---:|---:|
| OpenSimplex | 38,589,478,271 → 40,735,370,322 (+5.56%) | +0.69% |
| SHA-256 | 39,991,530,931 → 31,311,185,332 (−21.71%) | +2.05% |

The smaller OpenSimplex regression is still above the 3% threshold.
`8b7922711` combines the span experiment with the live controls. Run the
optimized four-pair commands above in this clean checkout before deciding
on the table. Keep every build separate from its timed processes.

**AI-authored leaf-owner experiment `856b8df23`.** OpenSimplex performs
four callable-container reads on the long arm of `contrib`. Each `CALL_1`
had searched every bound site twice, even in a helper with no children.
Publish a parent bit only after a successful group bind. Reconstruct the
mask independently while rechecking every occurrence at drain; reject
any disagreement before recording. Keep the exact constant-load exclusion
for floor and the bound-PC search for owners with children.

The ordinary and both verifier runs of the strip, return and VM swap
targets passed, including a forged leaf mask, 260 floor pairs, 446 full
compression drains, 381 schedule prefixes, and identical cache counters.
GCC-16 checked `vm.c`. One forced-continuation `-O0` check pair per row
matched the `95370977f` profile after normalizing only the checkout path,
with unchanged generated C and coverage.

| Workload | Profiled instructions, refused → observed | Peak RSS change | Observed / unprofiled instructions |
|---|---:|---:|---:|
| OpenSimplex | 38,289,072,759 → 37,650,341,428 (−1.67%) | +0.28% | 96.84× |
| SHA-256 | 39,763,360,603 → 29,647,362,424 (−25.44%) | +2.05% | 106.02× |

Independent Sol review cleared ordinary API sequences but found that
clearing the parent bit in a copied batch could admit a `CALL_1` receiver
substitution at prepare. Drain would reject the batch without recording,
but prepare must not authorize the substitution either.

**AI-authored correction `1ddd73b23`.** Remove the stored mask. Prepare
starts with every site eligible and learns a leaf only within one path
walk. Drain builds its own mask while validating the frame tree. Hide and
then restore a helper in the same storage: the second walk must reject
the substitution. Malformed parent links fail before recording. Sol
review cleared the runtime change. The same four test targets passed
normally and in both verifier arenas, plus GCC-16. The same `-O0` smoke
comparison matched the previous normalized profiles, coverage and C:

| Workload | Profiled instructions, refused → observed | Peak RSS change | Observed / unprofiled instructions |
|---|---:|---:|---:|
| OpenSimplex | 38,659,685,955 → 38,200,889,433 (−1.19%) | 0.00% | 99.14× |
| SHA-256 | 40,079,148,879 → 29,926,969,901 (−25.33%) | +0.13% | 110.77× |

`fe57fb266` strengthens the oversized-site control: first accept the
intact event tree, then refuse it with only the site count changed.
Strip shadow passed normally and under both verifier arenas.

**AI-authored reservation correction `b9c2265a2`.** A copied batch with
one event committed, 40 reserved and five valid events could still
prepare that short prefix at `fe57fb266`. A corrupted committed count
above 40 could also wrap the remaining-space subtraction. Check the
reservation against capacity before subtracting it, and check the
committed count before forming the event pointer in reserve and prepare.
The negative control failed on the parent. The exact-fit, one-too-many,
maximum unsigned reservation and overfull committed controls passed
with `make NATIVE_EXECUTORS=1 CFLAGS=-O0 test-p10-strip-shadow test-p10-return-observation </dev/null`
normally and in verifier arenas 0 and 1. GCC-16 syntax passed. Each
compression run recorded 446 full drains, 381 prefixes and 27,243 cache
hits with four misses. Use `4c4cfb655` for optimized four-pair panels
alongside `8b7922711`. Only recovery documentation differs from `b9c2265a2`.
Independent Sol review cleared the scoped bounds correction.
These measurements compare two profiling paths, not parity with
unprofiled execution. Production admission remains closed.

**AI-authored event span experiment `d99b52a85` on `4c4cfb655`.**
Validate the event PC as the exclusive end of each silent span before
indexing either. A zero-push span requires unit cost at every word;
other spans still count pushes in a wide accumulator. The active definition
changes at calls and returns. Prepare and drain each walk the live words.
Copied batches cover PC 1023 vs 1024, negative/reversed starts, shortened
bytecode and changes to an event PC or interior breakpoint after prepare.
Sol cleared the scoped change. GCC-16 syntax and the two swap tests,
shadow and return observation passed at `-O0` normally and in both
verifier arenas. Each mode observed 446 full SHA drains, 381 schedule
prefixes, 27,243 hits and four misses. Require new same-image costs,
coverage and downstream comparisons before selecting the experiment.

**AI-authored private sample clock `67d3a05c2`.** After preflight, an
unselected call edge, receiver or branch advances the active heap's tick
once without entering its recorder. The ordinary recorder still handles
the first 4,096 eligible events, every selected tick and the next-block
hash. Returns and floor witnesses never consume ticks. Numeric calls still
update signature counts on every hit. `test-p10-strip-shadow` moves the
last exact tick through all 16 positions in a native drain, then compares
the next VM evidence; the first selected tick (4111) falls in that VM
run. Separate sampled trials cover every selected position in a drain.
Sol review cleared this scope. At `-O0` the shadow, return and both swap
tests passed normally and in both verifier arenas with the same SHA counts
as `d99b52a85`. GCC-16 syntax passed. Compare optimized costs against
`d99b52a85` before crediting any speedup.

### Rerun

```sh
make -j2 NATIVE_EXECUTORS=1 </dev/null
make NATIVE_EXECUTORS=1 test-profile-vm-swap test-gc-reentrant test-p10-strip-shadow test-p10-return-observation </dev/null
for arena in 0 1; do
  BENDER_GC_ARENA=$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_GC_VERIFY_OLD_HOLDERS=1 \
    make NATIVE_EXECUTORS=1 test-p10-strip-shadow test-profile-vm-swap test-auto-profile-vm-swap </dev/null || exit 1
done
make NATIVE_EXECUTORS=1 test-native-known-call </dev/null
for suite in profile profile-sampling profile-stop-suspended profile-def-reuse profile-uaf profile-merge dev-profile-cheap; do
  BENDER_NO_PROFILE=1 ./build/bender "test/suite-$suite.ben" </dev/null || exit 1
done
```

On `fc0798c6e` both swaps, seven focused suites, strip shadow,
GC reentrancy, inline and the two verifier arenas passed. The 1,200-second
known-call retry passed after an earlier 240-second timeout. Require
counted, portable, non-NaN-boxed and sanitized coverage, plus GCC and inline.

For costs, first compare the **same** AOT image with and without the new
admission on SHA-256 and OpenSimplex. Before the fast
path, bench VM cost was +53.20%; AOT 2.508× over eleven, 1.267× excluding
SHA-256 (70.65×) and OpenSimplex (41.67×). Helper refusal accounted for
about 71% and 69% of their increases. Then on macOS:

```sh
base="$PWD/../p10-control"
git worktree add --detach "$base" 0c1574b44
make -C "$base" -j2 NATIVE_EXECUTORS=1 </dev/null
make NATIVE_EXECUTORS=1 check-profile-sampling SAMPLING_BASE="$base/build/bender" \
  SAMPLING_OUT=build/sample-vm SAMPLING_SIZE=bench ARGS='--pairs 4' </dev/null
make NATIVE_EXECUTORS=1 check-profile-sampling SAMPLING_BASE="$base/build/bender" \
  SAMPLING_OUT=build/sample-aot SAMPLING_SIZE=bench ARGS='--pairs 4 --aot' </dev/null
```

Use fresh directories for each repeat with `--profile-continuations`
added. Compare artifacts and profile rows; investigate the previously
changed spectral-norm `main` mask bits 38–40 and 42–44. Check numerical
answers, observed guard decisions and [P8](#p8) trained replay. Report
collection off/on and changed runtime cost separately.

## P3

**Direct JIT and shared feedback.** Restore `30bc22fe7` and read its
`docs/internals/auto-jit.md`. `src/include/bender-jit-direct.h` and
`bender-jit-loop.h` validate existing bytecode, `bender-auto-jit.h`
selects a backend, `src/core/vm_native_attach.h` controls dispatch. Keep
verified AOT first, automatic JIT on supported targets, explicit selection,
hard `--no-jit`, and offline-only iOS/Switch with VM fallback. `BENDER_JIT=off`
alone does not deny executable-memory FFI. LLVM ORC is research only.

The pilot covers numeric leaves of 8–32 operations, ≤8 slots, eight shared
plans and threshold 256. Running loops are opt-in, 16–32 arithmetic PCs;
the VM keeps the branch and original poll. Nine operations regressed;
17 saved 14.30% instructions at +0.14% RSS over six pairs. Revalidate
complete words, boundary, slot bindings, live values, FP controls, debugger
state and first unexecuted PC. Refusal writes nothing. Preserve NaN boxing,
signed zero, FP order and flags. IA-32 must reject tags, remove/restore
`BENDER_DOUBLE_OFFSET`, require SSE2, `FLT_EVAL_METHOD == 0`, normal
MXCSR and default x87 controls.

```sh
make -j2 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit test-direct-jit-loop test-run-vm-inline </dev/null
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit-loop ARGS='--pairs 6 --out build/jit-cost' </dev/null
make NATIVE_EXECUTORS=1 test-direct-jit-i386 </dev/null
make NATIVE_EXECUTORS=1 test-direct-jit-linux-i386 </dev/null
# In a different clean checkout on Apple Silicon with Rosetta:
make -j2 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 CC="$PWD/test/cc-macos-x64.sh" test-direct-jit test-direct-jit-loop test-run-vm-inline </dev/null
```

Use a JIT-enabled desktop with Python 3, `nm` and matching compiler. Cost
probe needs macOS counters. Encoder test needs `unicorn==2.1.4`. ELF32
requires Docker, local Debian trixie `ruby:3.4` and package network access.
`qemu-i386` is user-mode execution under a Linux kernel, not native timing.
At `1df51a670`, 512 ELF32 frame comparisons, debugger and x87 refusal
passed; leaf `10891264`, 3,841 entries, two misses, loops 3,840/257 blocks.
`e4bff5513` passed 512 frames each on ARM64, Rosetta x86-64 and QEMU
ELF32 including mixed-mode refusal. Independent review then found two
gaps. `d2bb32bee` enforces explicit direct selection at link and startup,
while auto still permits VM fallback. `206aacfdf` requires IA-32 live-ins
on the `2^-8` grid to keep all admitted nonzero intermediates normal.
The new oracle compares all six sticky bits of x87 and MXCSR separately;
glibc `FE_ALL_EXCEPT` omitted the denormal bit. `42fcf5e40` tests an SSE
launcher against an actual mixed SSE/x87 runtime object. `c7595babc`
combines those changes with S1/S2 and the offline tooling.
At that revision a `NATIVE_COMMIT_PROBE=1` runtime could still bind
without dispatching. `4efa1ccee` makes dispatch and the required binding
symbol share the architecture and instrumentation gate in `bender.h`.
The AI-authored `python3 -I test/auto-jit-policy.py --linked-only`
regression failed on the parent and passed on ARM64 and Rosetta x86-64
after the change. Sol cleared this blocker by inspection; run all three
architecture gates before integrating.
`b0dd68054` includes the unqualified analysis changes at `6a87539be`.
Use `30bc22fe7` instead: `42fcf5e40` on `1312793a5`, then the same
dispatch repair. Runtime, JIT, launcher and backend tests match `b0dd68054`.
Requalify the final revision, including VM-only stepping in a separate
`NATIVE_EXECUTORS=0` tree, native Linux/Intel, AOT images and workload costs.

`4a57fc6eb` stages the same runtime on `ab7a70b4d`. The `30bc22fe7`
Rosetta publication test aborted once; 30 isolated reruns passed. Delaying
RX sealing reproduced `hits > 0`: a contender can legally complete all
65,536 attempts in the VM while the publisher is descheduled. `b34d97391`
changes only the test and runner. It runs natural contention and a delayed
case that holds sealing until all seven contenders finish. After publication
all eight workers must execute the correct result and reject a colliding
plan without mutation. The revised `test/auto-jit-policy.py` passed with
matching ARM64 and Rosetta builds: 512 frame comparisons each, both
publication scenarios, four worker routes, AOT, PGO and hard-off images.
Use `make NATIVE_EXECUTORS=1 test-direct-jit </dev/null` in each native
build tree. Check the remaining architecture and full-suite receipts before
integrating this branch.

**AI-run follow-up.** ARM64 TSan passed the natural and delayed races;
the latter recorded one plan, 65,289 entries and eight workers. On
`30bc22fe7`, Unicorn, QEMU ELF32 runtime and link checks, both ABI
probes, VM-only debugger and superop checks, installation, GCC, 542
goldens and Clang PGO passed. Both full runs stopped at
`test-no-fixed-tmp`: the IA-32 runner used a fixed apt log. `ff6c3c5de`
uses the private container work directory instead; the guard and both
shell syntax checks passed. Relative to `30bc22fe7`, it changes only
the race test, policy runner, Linux runner and recovery/checklist files.
The AI-run `ff6c3c5de` optimized build, direct policy and both full
suites returned zero. The corrected Linux IA-32 rerun also passed: 512
whole-frame comparisons, loop resume at PC 16, and cold and stale
refusals. Do not count the earlier aborted suites as passes.

`d08aa344e` extends `test-direct-jit-linux-i386` to run the target CLI's
own `--aot -c` output under QEMU. Compare explicit x86, auto, runtime
opt-out and hard-off to the VM and reject an x86-64 launcher. Both shell
layers and the fixed-path guard passed. Require the actual image run.
`5e77ad90d` stages it on `655628cba` with only recovery notes and
`todos.md` differing from `d08aa344e`. `src/`, `tools/`, Makefile and
Meson match `30bc22fe7`. Check both the target CLI and the peak repeats
below before integration.

`a59e06431` stages `5e77ad90d` on `164565163`. The merge tree matched
the prediction; runtime, tools, build lists, benchmarks and tests still
match `d08aa344e`. Confirm the ELF32 image run and resolve LRU variability.

The host run of `d08aa344e` failed **before Docker** with `mode: unbound
variable` at line 8. `83ff6a9e3` sends literal script bytes over stdin.
`fe11b611f` checks the automatic launcher for explicit backend macros and
preserves diagnostics on failure. Delivery to Debian matched all 6,716
bytes and passed `sh -n`. Run `make NATIVE_EXECUTORS=1 test-direct-jit-linux-i386 </dev/null`
at `fe11b611f`; transport checks alone do not qualify the ELF32 launchers.

The `30bc22fe7` whole-process panel passed all 48 output pairs versus
`baa58271b` with JIT disabled. Geometric mean instructions / RSS changed
−0.069% / −0.003% native and +0.010% / +2.356% VM. No instruction
increase exceeded 0.32%. Initial outliers: VM Nsieve peak 58,163,200 → 83,345,408
bytes (+43.30%) and native LRU 32,391,168 → 35,028,992 (+8.14%) over
the original single pairs. Major and minor counts matched on both outliers.
These are regression controls, not direct-JIT throughput measurements.

Five matched AI-run repeats with unchanged binary and library hashes
passed all 20 output pairs. VM Nsieve median paired RSS was +0.239%
(−1.725% to +1.611%). Native LRU median was +0.099%, with one +12.120%
outlier. VM LRU was +3.003% (−0.245% to +10.835%); its separate arm
medians were 33,210,368 and 33,718,272 bytes. Every LRU run recorded
49 majors, eight global and 28 fiber minors. The tip promoted 121 more
bytes and tenured two more blocks consistently; VM minor marks fell
by 35. These deltas do not establish the cause of the variable peak.
Reverse the pair order with identical binaries before drawing conclusions.
See `bender-jit-runtime/build/runtime-30bc/peak-recheck/` and
`lru-reversed/` (the candidate is the runner's `base` in the latter).

**Still missing:** connect JIT observations to P7 using the same P1/P2
key, workload attribution, per-VM clock and invalidation as AOT. Test
stale profiles, redefinition and worker publication before expanding
opcode coverage. Measure compile/map time separately from warm execution.

## P4

Use [Goose #9](goose.md#9), including the two concrete shape regressions
and review matrix. Keep one exit description for pre-effect rollback and
post-effect continuation. First consumers: guarded arrays and records.
Check receiver, layout, callee and alias identities against the live frame.
Force every guard to fail in both AOT and JIT, compare VM-visible effects
and polling, then obtain independent signoff before enabling the route.

## P5

After S3/P4/P7, emit a decision report for one hot polymorphic site:
static alternatives, hot signatures, guard cost, fallback and rejected
choices. Compare boxed, inlined and unboxed variants on identical input.
Train on one distribution and evaluate another plus a redefined callee.
Keep generic entry and cold exception paths. Require correct live guards,
actual hit/miss evidence and lower total instructions including exits on
both the training and held-out workload.

## P6

`f8e5af8f7` on the offline integration branch contains the Clang probe; see
`docs/internals/clang-pgo-probe.md` there. Eight probe and ten panel tests
passed. Two six-entry `nsieve 4` observations merged to twelve with
verified branch weights, identical outputs and unsupported-tool fallback.
Use Python 3.10+, matching Clang/`llvm-profdata` and fresh output:

```sh
make NATIVE_EXECUTORS=1 test-panel-clang-pgo test-panel-pgo </dev/null
make -j2 NATIVE_EXECUTORS=1 check-panel-clang-pgo PGO_PROBE_OUT=build/clang-fresh </dev/null
```

Extend `bench/micro/panel/clang_pgo.py` from that probe to verified P8
observations. Keep the runtime archive fixed, reject stale, incompatible
or missing data, inspect profile-use diagnostics and verify outputs before
publication. Compare untrained, Bender PGO and Bender+Clang PGO; report
offline build, training and execution separately before driver integration.

## P7

`af19c963b` on the columns-free line provides diagnostic snapshots only.
Read `5df8c4353:docs/internals/sa-facts.md`. On that tree use
`BENDER_FACTS_REPORT=1 ./build/bender tools/callgraph.ben app.ben </dev/null`
with an actual source, then repeat with `--profile profile.jdn` from the
same program. `test/suite-sa-facts.ben` passed 31 checks. Build one
versioned query interface keyed by definition and original PC. Keep
possible, observed and live guarded facts distinct. Reject stale source,
PC, layout and target mismatches. Require AOT and JIT to agree on queries
and fallback under missing, conflicting, sampled and invalidated data.

## P8

**Harness landed; full measurements open.** `7573a25b8` verified eleven
isolated workflows, 22 outputs, 22 observation hashes and 142 focused
assertions. Reproduce with `make NATIVE_EXECUTORS=1 test-panel-pgo </dev/null`
and `make NATIVE_EXECUTORS=1 bench-panel-pgo-smoke ARGS='--out build/p8-smoke' </dev/null`.
For full-size [extended PGO](../../bench/micro/panel/README.md#extended-pgo),
use the bench inputs and ordinary thresholds, preserve working directories,
verify both replayable observations and third-build installation, and
compare hard-off cold against trained images. Retain hashes, profiles and
decision diffs. Follow [D2](followups.md#d2) for timing.

## P9

From `e1cb559a5`, run `make NATIVE_EXECUTORS=1 check-p9-comparators </dev/null`
with Python 3 and SBCL on PATH. `docs/internals/p9-comparators.md` records
nine stock serial rows, two labelled serial variants and a four-worker
Fannkuch check. Stock threaded spectral norm saw `sysconf(84) == -1`;
do not report the serial variant as that program. Time serial rows with
identical inputs, startup boundary and worker count. No runnable Stalin
was found. First establish compiler version and a working build/run smoke
test, then port and verify each output before timing. Report unavailable
rows explicitly, never as zeros in an aggregate.

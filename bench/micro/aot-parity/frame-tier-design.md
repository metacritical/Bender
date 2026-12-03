# Whole-function native AOT for recursive frames

AI-authored design under user direction, based on `a22098ad8`. Static analysis
and existing receipts only. No implementation, build, or new measurement.

**Recommendation:** measure the retained costs, then give a real-frame,
single-executor Fibonacci implementation one day to falsify (candidate A).
Do not tune or reintroduce the rejected `bender_native_call_enter` self-link.
A shippable narrow AOT tier is weeks, not a day. The one-day cuts below are
experiments that can kill an idea, not implementation estimates.

## What is running today

* `src/core/emit.c` emits **bytecode** (`benderc_emit`, [lines 77–112][emit]).
  The native backend is primarily C generation in `tools/`. The standalone
  typed-C path resolves leaves first
  ([`callgraph-emit-native.ben:84–112`][typed-emit]); that is not a resumable
  implementation of a recursive function. The relevant backend is the Tier-B
  frame executor: eligibility then loop/PGO leaf selection
  ([`loop-executor.ben:121–191`][eligible],
  [`callgraph-executors.ben:130–166`][select]), C labels entered by original-PC
  switch and operating on the fiber's slots
  ([`loop-executor.ben:566–582`][pc-switch]), and a descriptor registered
  against the original definition
  ([`callgraph-executors.ben:416–448`][register]). Exact words, frame shape,
  flags, constants, verifier and cached epoch verdict remain authoritative
  ([`native_registry.c:103–158,199–213,222–261`][verify]). Stock eligibility
  and the opcode whitelist omit `lds`; adding a C case alone cannot make
  Fibonacci attach.
* `panel_build.py` emits with `bender --aot SRC --native --no-auto-pgo -c -o
  BIN`, takes `suite-native/native.c` and `native-executors.txt`, selectively
  removes fill registrations as required, and links generated image C and
  selective native C against the same `libbender.a`
  ([lines 186–222][panel-build]). `panel.py` checks all eight Bender results,
  print bytes, installation/work evidence and separate full DGEMM snapshots
  before scoring serial whole-suite launches
  ([lines 79–113][panel-check], [318–352][panel-run]).
  The [older emitter log][aot-log] records `fib unhandled op lds`; it lists
  an executor for the RNG/array wrapper `sortperf`, not for `qsort!`. Do not
  infer recursive native work from an image being labeled native AOT.
* A fused `CALL_1` reads its argument, checks native-stack overflow, polls,
  and only then pushes on the ordinary function fallback. Plain `CALL`
  already has pending arguments, checks overflow, polls, and checks
  `maxstack` before dynamic dispatch. The function branch commits the caller
  PC, installs a frame and runs the call GC gate
  ([`vm_superops.h:76–114`][fused],
  [`vm.c:2960–3044`][call]). An installed frame normally reuses the fiber
  value stack: fixed-arity args are already in place, unused slots are
  nil-filled, and a header and indices are written. Growth, if needed,
  resizes backing storage and charges GC pressure
  ([`fiber.c:845–892,916–975`][frame]). The four-slot header is exposed in
  [`bender.h:1170–1186`][header]; shrinking it in place is not an option.
* The stock C call ladder dispatches on the live callee and usually exits at
  the call PC; it tries continuation only at selected sites, with rollback
  when a fused argument was staged
  ([`loop-executor-call.ben:242–345`][ladder]).
  The continuation helper checks policy, callee/def, arity, flags, region,
  verification and limits, then polls, calls `bender_fiber_funcframe` and
  runs the call GC gate ([`vm.c:429–537`][enter]). The flat trampoline
  re-dispatches via the descriptor after pushes/pops and leaves at the next
  original PC on its 64-transition cap ([`vm.c:540–597`][trampoline]).
  Native return checks entrance/tail/observer cases and the saved caller
  opcode, pops, and stores the result in the caller. The trampoline keeps
  the call PC visible through return GC; compare VM `RETURN` and
  `RETURN_NIL` ([`native_return.c:37–86`][ret],
  [`vm.c:2555–2583`][vm-ret]). A chain budget exit is not a quantum park.

## Attribution: what is known, and what is not

The [normal panel][fib-panel] reports **0.5285 vs 0.0235835 ms** for Fibonacci,
and [the same panel][sort-panel] **2.293 vs 0.245729 ms** for quicksort (Bender
`combined_normal` vs Julia; roughly 22.4× and 9.3×). Closing those row gaps
would require about **95.5%** and **89.3%** less Bender elapsed time.
These are suite row medians, not component timings. The separate
[Julia codegen receipt][julia] shows `i64` self-calls and **0** Julia heap
bytes for `fib`, specialized calls and **0** bytes for in-place `qsort!` on a
supplied vector, but **49,216** bytes for the allocating `sortperf` wrapper.
The Bender row also generates its array, with a different random stream in
the historical suite; it returns one selected element
([`perf.ben:68–91`][sort-source]; [older comparison caveat][match-caveat]).
The [identical-input whole-output check][vector] is separate from those
timings.

The [Fibonacci census and park trace][census] give **21,891** entries
(**21,890** recursive pushes, **10,946** base cases). At PCs 5/7 respectively:
**10,945/10,945** successful calls and **58/51** retries at quantum 200, or
**21,999** poll attempts total. Deepest observed *parked* chain: 18.
Dividing the suite rows by 21,890 gives ~24.1 ns (Bender) and ~1.08 ns (Julia)
of entire invocation time per recursive edge, including all arithmetic and
returns. Neither is an isolated edge cost or an estimate of removable work.
The [separate rejected prototype][rejected] installed 21,889 native recursive
frames, took one VM fallback and matched all 109 parks; it ran **859 µs vs
485 µs** for VM (Julia 24.5 µs), losing every warm block (1.74–1.79×).
That is a net cost for the whole lowering, not a measurement of the identity
guard alone. Quicksort's [duplicate-input census][sort-census] has **1,769**
entries, **1,768** recursive calls at PC 34 after `push3` at PC 33. Do **not**
divide the seeded suite row by that count: the timed input is not the
duplicate fixture, and partition work, RNG and initialization are included.

| Cost | Evidence and missing measurement | Exact follow-up probe (unrun, diagnostic only) |
|---|---|---|
| Frame push/pop, backing allocation and GC | The two frame counts above are not allocation counts. Fixed-arity push is normally header/slot work; [`fiber.c:1153–1172`][pop] unwinds and detaches any environment. Growth count/bytes, frame work time, and GC time by gate are **unmeasured** for these rows. | Filter on the actual def and caller PC in `bender_fiber_funcframe`, `setcapacity` and `popframe`: count pushes/pops, nil stores (`nextstacktop - oldtop`), capacity changes, actual relocations, copied bytes and pressure bytes separately. Label `maybe_collect` checks at push, call, put and return and count actual collector entries by kind. Bucket *exclusive* samples at the corresponding source ranges, separating growth/collector from ordinary stores. |
| Argument/return boxing | Bender numbers are immediate values: `bender_wrap_number` is a representation conversion and `bender_wrap_integer(x)` uses `int32_t` converted to a number ([`bender.h:821–849,967–976`][box]). No heap box allocation per numeric argument/return; those slots carry already-boxed values. The executed tag tests, int/double conversions and transfers' time is **unmeasured**. | For each original PC count numeric-tag hits/refusals, explicit conversions, and arg/result slot stores in VM and candidate maps. Use emitted/disassembled code and PC samples to distinguish tests/conversions from slot moves and arithmetic (unresolved instructions stay unclassified). Compare A with a same-frame, eager-slot typed lowering that does not keep scalar values across an edge; no changes to polls or frame gates. |
| Arity/type dispatch | Fibonacci has one argument per observed fused edge; quicksort has three at its observed plain edge. No observed variadic packing in these examples. Dispatch, pending-count and arity-branch time is **unmeasured**. | Count dynamic callee-type branches and arity hit/fail at `vm.c:2960–3044`, `fiber.c:917–955`, and the old native helper (separate old arm); keep a histogram of `stacktop - stackstart` at call PC and before fused push. Bucket cycles/samples by those code ranges, not the inclusive call tree. In A, inspect hot assembly for any remaining calls to generic dispatch. |
| Poll and quantum handoff | Fibonacci counts above are real attempts, not time. Inline VM and native poll share the relaxed `auto_suspend` test and conditional debit; an external suspend short-circuits debit ([`vm.c:271–281,601–609`][poll]). Quicksort's suite-input attempts, parks and time for either row are **unmeasured**. | In `vm_poll_condition` callers and emitted polls count attempts/pass/fire split by call vs taken backward edge, PC and external vs quantum. Record credits before/after and park/retry PCs. Separate executing time at poll, revalidation and VM resume from scheduler turn/requeue CPU samples ([`ev_turn_body.inc:59–80,139–195`][turn]); report parked wall time/peer latency separately, not as poll CPU. Run isolated `bender_continue` and a real queued-peer scheduler witness; never subtract a no-poll arm. |
| Environment/closure/callee lookup | Fib PC 0 is `lds`, just wrapping the actual frame function, not looking up an environment. `ldu` checks the live environment and chooses stack vs detached values ([`vm.c:2858–2877`][loads]). No measured lookup time for either row. | On the seeded wrapper and both matched sort inputs, count `lds`/`ldu`, on/off-stack environment loads, closure allocations, dispatch through keyword resolution, and self-edge closure-identity checks separately by function/PC. Use exact trace/PC ranges or report the time as **unmeasured** if samples cannot resolve them. Do not charge wrapper/driver closure work to recursive edges. |
| Tail handling | Neither observed self-edge is tail: fib adds the two returns, qsort updates loop state after the recursive return. Their observed recursive tail count is **zero**, not a source of savings. Other wrapper tail paths' time is **unmeasured**. | Count actual `JOP_TAILCALL` and post-resume implicit-tail returns by def/PC; sample VM tail handler, `bender_fiber_funcframe_tail` (including memmove/env detach), and return refusals separately ([`vm.c:2501–2519,3072–3132`][tail], [`fiber.c:1057–1124`][tail-frame]). |
| Quicksort partitioning and preparation | Wrapper, in-place body and recursive transitions have **unmeasured** Bender shares. A container-call read can itself poll, independent of recursive calls. | On the exact 5,000-element seeded Bender stream, mark wrapper allocation/RNG fill, `qsort!` inclusive, and final selection separately; within `qsort!` count loads, comparisons, swaps/stores, backward edges, pushes, calls and returns by original PC. Use the same complete array and verify all 5,000 outputs, then repeat on the duplicate stream. Keep the full-wrapper control; the prefilled diagnostic is not the scored row. |

Use a census build for counts and a separate counter-free, symbolized build
for sampling. Attribute exclusive PCs where separable (including inlined
code); do not sum inclusive frame/call/poll categories or time every edge
with a clock. Probe overhead, mixed PCs and unresolved samples are reported,
not assigned to a guessed bottleneck. The [known-call profile][other-profile]
was a different workload with only 15–17 samples per process; it cannot
fill in this table.

## Common exactness contract

Install ahead of execution, explicitly opt in, and use the existing
descriptor signature, bytecode and registration. Key admission on exact CFG
and words, constants, slots and flags, fixed arity and live closure semantics,
not function names, hints, or a profile alone. Existing ABI, `BenderStackFrame`
and fiber/wire format, descriptor layout, callback ABI and default behavior
are unchanged. Add a small emitter module beside `tools/loop-executor*.ben`
and a private runtime module/header beside native helpers; wire Make, Meson,
amalgamation and installed tools. Do not add a public entrypoint. Start
with the integrated static AOT build only; unsupported build modes refuse.

* **Exact exits:** original unexecuted PC and interpreter-visible state, not
  restart the function. At every external exit, GC, growth, error/callback,
  debug/trace/profile or observer boundary publish exact frame chain, saved
  call PCs, all original slots (including dead slots), flags and pending
  arguments. GC scans those slots, pending args, frame functions and envs
  ([`gc_mark.c:601–637`][gc-mark]); C locals aren't roots. No raw pointers
  into reallocatable fiber/array storage across a boundary. Reacquire and
  reauthorize on entry after observation; never assume that a structural
  check proves a live argument or mutable element type. Arbitrary valid
  resume PCs must work in the VM even where compiled re-entry is disallowed.
  No native locals are a parked continuation.
* **Exact service:** keep each original conditional/taken backedge or call
  poll, its order and credits, short-circuit and retry semantics; no extra
  return poll. Keep the 64-transition policy in the first variants, with
  state published at cap exit. Preserve pre-poll native-stack overflow,
  post-poll maxstack and argument/arity errors, native-stack depth class,
  the distinct pending sequences for plain/fused calls, and both call/return
  GC gates. A guard miss before a poll hands the unexecuted word to the VM;
  after a poll, either deliver the real interrupt (`NO_SKIP|NO_USEVAL`), or
  finish that accepted transition exactly once. No second-poll fallback.
  A due collection takes a materialized slow seam, not a skipped check
  ([`vm_gc_gate_impl.h:6–11,58–68`][gc-gate]).
* **Exact values and errors:** no reassociation, FMA contraction, changed FP
  environment, raw tagged NaN, unchecked cast/shift, C signed overflow,
  altered `-0.0`, or changed numeric vs overloaded operation. Initial
  Fib domain is finite exact integers `+0` through `20`, round-to-nearest;
  inspect entry bits without an FP trap, prove decreasing children and
  exact add/convert bounds, and use canonical VM boxes on publication.
  Validate strict FP capability on the executing thread per entry; refuse
  unknown/trapping modes ([strict-FP design][strict-fp]). `:long` is not
  permission to replace VM floating arithmetic with wrapping integer
  arithmetic ([`vm.c:626–640,687–704,728–758`][number-ops]).
  Do not fast-path `TAILCALL`, entrance unwinding, foreign calls, captures,
  varargs, trace/profile/breakpoints, or return into an unrelated caller in
  the first tier; leave these to existing VM paths.

## Candidates, in cost/risk order

**A. Compile the complete monomorphic CFG, keep real frames.** First admit
only the observed ten-word Fibonacci. Produce a single C executor with
direct intra-function labels for entry, child body and the two return
continuations. Recursion goes round this executor, not down the C stack;
the root/generic return goes to the stock epilogue. Keep exact real frame
stores and scanned arguments. On the no-observer path keep scalar values
in local C values when possible; save inactive-frame values in their real
slots. In a small internal fixed-shape transition, install the known one-arg
frame after the fused poll, and pop it directly to its proved continuation;
avoid helper/dispatcher/reverification round trips on both directions.
Use the existing slow mechanisms on growth, collection, unusual frames or
ambiguity. If GC is due after the push or result installation, publish the
real transition and go through that exact gate (return GC sees the caller's
old call PC). Never hoist the GC test off either edge or assume it isn't due.

Give the opt-in static image an internal dispatcher beside the trampoline:
look up the exact verified descriptor in a read-only linked table once
per entry, then pass the remaining transition budget to its private body.
Keep the public executor signature and generic fallback intact. A handled
private exit goes straight back to `vm_native` with the ordinary VM or
interrupt result; it must **not** feed a budget exit at `ret` back into the
stock trampoline's opportunistic pop. For a slow call/return GC seam the
adapter completes collection with the proper saved PC, decrements the
transition budget as the stock trampoline does, and hands the exact next
PC to the VM. Disable the private path entirely when not built/opted in.

* **Guard budget:** at entry, one normal descriptor/epoch check, mode/observer
  and domain check. Per proved child edge: no registry/arity/type ladder,
  no type recomputation for a derived child, and no live callee search:
  prove `lds` dominates and nothing writes the callee slot or can observe and
  edit state along the internal path. Check empty pending stack and overflow,
  prospective `maxstack` and sufficient backing capacity with a bounded set
  of scalar comparisons; retain one real poll and the mandatory GC check.
  On pop, check internal depth/budget and choose one of two return labels
  from the proved continuation, without a fresh opcode dispatch. On arbitrary
  entry at a nonzero PC either re-prove all needed values and the actual
  closure (one live boxed-identity comparison, not a def-name cache), or,
  initially, use VM. Abandon authority at any observer; don't use a stale
  check through a collector/finalizer. Branch counts are design targets;
  cycles and net cost are **unmeasured**. Unlike the rejected shape, neither
  steady-state direction calls the generic continuation helpers or does a
  descriptor trampoline round trip.
* **One-day falsifier:** exact-shape scratch C plus the existing proof/timing
  driver adapted to count both directions *inside* one entry. Same stock
  fallback, identical real frames at parks, quantum and cap, actual call/ret
  GC checks. Inspect the hot assembly and force boundaries before timing.
  Kill the design if it cannot run without round trips on the steady path,
  changes a trace, or fails the timing bar below. Rough integrated estimate:
  **1–2 engineer-weeks** for the narrow verified fiber-frame form and tests,
  more if the GC boundary cannot be shared cheaply. Plausible narrowing,
  not a credible parity plan with eager frame stores alone.

**B. Private compact recursive frames with scalar arguments/results.** Only
consider if A shows residual frame stores dominate. Keep the VM entrance
frame and its function rooted. Below it use a bounded executor-local stack
of scalar args/temporaries, phase (the two continuations), and virtual frame
offsets, with no pointer-bearing hidden child slots other than the
reconstructible self value. Real offsets and logical `maxstack` accounting
are those of A, not the physical compact size. Use only already available
backing capacity: no pre-growth that changes allocations, pressure or
failure behavior. Before capacity/growth fallback, any observer, due GC,
cap exit or park, reconstruct all ordinary frames from maps in existing
storage without callbacks or allocation; at a due return gate, reconstruct
the *popped* chain with the boxed destination and committed call PC. Use
the same call/return gate predicate against the same logical state, not a
heuristic "does not allocate" assertion. Refuse configurations where stack,
frame-identity, GC hooks, sanitizer/debug, ownership or asynchronous
observability prevent that proof. No persistent sidecar or change to
fiber/GC/debug APIs. Implement only if that suffices; otherwise stop.

* **Guard budget:** entry as in A plus a fixed buffer constraint. Each child
  has an overflow/maxstack/capacity/depth check against virtual indices, the
  original poll, original GC pressure check, and private push; pop has a
  phase/depth check and return GC gate. No repeated tag/closure lookup and
  no ordinary boxed argument/result transport on the inner edges. Cost
  moved to exits is **O(depth × slots)**, including on quantum retry;
  timings are **unmeasured**. Proof must cover nil/dead slots, pending
  fused vs plain args, nested maxstack failure, rooted function, no observer
  while virtual, and precise reconstruction on an arbitrary slow PC. Never
  hide growth, fault handling, or tail-call frame reuse behind a smaller
  logical stack. Same FP/error semantics as A.
* **One-day falsifier after A:** only substitute a small bounded scalar
  stack for the child slot/header stores in the exact-shape scratch twin.
  Force a park/rebuild at each continuation and compare the full chain;
  compare cycles with A at normal quantum, *including* materialization.
  If the materialized fast path is not meaningfully better, or a boundary
  requires observing the virtual chain before it can be reconstructed,
  stop. A fixture can reject this in a day; a general enough safe tier is
  **3–6 engineer-weeks** after A. Even with fewer stores, per-edge polls,
  gates and materializations make ~1.08 ns/edge of total work implausible
  as a target without contrary evidence.

**C. Extend whole-function typed lowering to quicksort on the existing
array.** Only after split attribution shows headroom. Start with A-style
real frames, a proved self-call, unboxed integer indices, and guarded
binary64 reads/comparisons from the live boxed `BenderArray`. No alternative
sort, storage conversion, RNG substitution, or one-time whole-array scan
that pretends subsequent values are typed. A fixed-shape receiver/call
guard is the only monomorphic inline cache initially; no mutable cache of
code or storage pointers across VM entries. At PC 33 keep the `push3` and
its GC seam; at 34 inspect the actual three pending slots (not earlier
source operands), poll once, keep them on park and consume them on success.
Keep each actual callable-array poll and each taken backward poll
([`vm_native_attach.h:80–86`][backedge]). Preserve exact swap order and array
identity/aliasing. Use existing in-range array PUT plus barrier/GC contract
([`value.c:893–922`][array-put], [`vm.c:3216–3243`][put]); don't omit the
barrier based on a hint or repeat a committed store after a slow exit.
Bounds errors, growth, non-number/NaN/infinity/signed-zero cases outside the
proved numerical domain, overloaded reads/writes and shift/index overflow
fall back before the affected op. Preserve originals, including the bitwise
pivot index rules, sort partition order and exact result/reference. Keep the
boxed array rooted in a real slot; reload `data`/bounds after every observer.

* **Guard budget:** per self-edge, exact pending-count three, actual
  receiver/indices unless proven from the freshly prepared live slots,
  capacity and stack checks, one poll and original GC checks. At most one
  live callee identity compare if static same-instance proof is unavailable;
  if it isn't enough, refuse rather than search. Per element access, live
  bound/type test, the original poll if callable, and the existing write
  checks as appropriate. No claim that this is free or cheaper than
  recursion in isolation; per-site cycles are **unmeasured**.
* **One-day falsifier:** use unchanged `qsort!` and the two full matched
  input vectors to census `PUSH_3`/self-edge vs partition and prep; then
  try only guarded native array-read/store/compare labels for one partition
  region, leaving recursion in the VM. Force fallback before the second
  put and GC/observation at the first put's gate; park with a queued peer at
  an actual poll, not at an invented poll between stores. Assert exact
  ordered writes and full result. Decline the extension if
  wrapper/mandatory service dominates, bounds/type escapes are common, or
  the observed reachable partition work cannot justify the complexity.
  **4–8 engineer-weeks** for a verified narrow extension after A, not for
  a general function compiler. It may narrow the row but Julia also avoids
  boxed-array dispatch; matching the whole wrapper is not a realistic
  promise from self-call lowering.

## First experiment — prepared commands, not run

Run only after the scored panel finishes and the host is explicitly clear
for builds and diagnostic timing. From this worktree, with Julia and Xcode
Time Profiler available and fresh output directories, these existing commands
reproduce the control witness and prepare the old VM/rejected arms. The
profiler launches below are **not** the scoring panel.

```sh
make NATIVE_EXECUTORS=1 HAS_SHARED=0
python3 -IB bench/micro/aot-parity/self-call/run.py "$PWD/build/frame-tier-census"
python3 -IB bench/micro/aot-parity/self-call/timing.py prepare "$PWD/build/frame-tier-controls"
out="$PWD/build/frame-tier-controls"
BENDER_NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1 xcrun xctrace record --template 'Time Profiler' \
  --output "$out/vm.trace" --launch -- "$out/time-fib" "$out/fib.ben" vm 20 warm 12 10000
BENDER_NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1 xcrun xctrace record --template 'Time Profiler' \
  --output "$out/old-native.trace" --launch -- "$out/time-fib" "$out/fib.ben" native 20 warm 12 10000
xcrun xctrace export --input "$out/vm.trace" --toc --output "$out/vm-toc.xml"
xcrun xctrace export --input "$out/old-native.trace" --toc --output "$out/old-native-toc.xml"
xcrun xctrace export --input "$out/vm.trace" \
  --xpath '/trace-toc/run[@number="1"]/data/table[@schema="time-profile"]' --output "$out/vm-samples.xml"
xcrun xctrace export --input "$out/old-native.trace" \
  --xpath '/trace-toc/run[@number="1"]/data/table[@schema="time-profile"]' --output "$out/old-native-samples.xml"
```

Use the same scrubbed environment as `timing.py` (no inherited `BENDER_*`,
`JANET_*`, `JULIA_*` settings except those shown). Use the exported table of
contents if Xcode names its CPU-sample schema differently. If lines are
unresolved use a matched `-g`/optimized diagnostic build for both; do not use
the trace durations for speed claims. `run.py` is the existing proof including
duplicate-sort census, not the proposed detailed counter build. The exact
seams for the latter are in the attribution table.

For A's one-day implementation cut, extend the scratch harness with a
third Bender arm `frame` in the same executable (`vm`, `native` old negative
control, `frame`; Julia stays external). Keep the verifier's narrow `lds`
test admission, the actual source/bytecode witness, changed-type/closure,
backing growth and maxstack ordering, arbitrary-PC fallback, normal root
setup and timing scope. Replace the top-level descriptor tap's
one-push-per-entry assumption with an untimed per-transition audit;
assert the combined native/VM **21,890** successful edges,
**58/51** retry split and full caller/limit/GC traces, with candidate hits
on both PCs and real slow cases. Test quantum 1 (including repeated parks),
2 and 200, explicit suspend and queued-peer service separately. Make the
timing object counter-free and archive linked symbols, disassembly and
outcomes. **Proposed CLI after that edit** (not present in this commit):

```sh
python3 -IB bench/micro/aot-parity/self-call/frame-tier.py prepare "$PWD/build/frame-tier-a"
python3 -IB bench/micro/aot-parity/self-call/frame-tier.py verify "$PWD/build/frame-tier-a"
python3 -IB bench/micro/aot-parity/self-call/frame-tier.py measure "$PWD/build/frame-tier-a" \
  --blocks 8 --warmups 12 --samples 40
```

Rotate the four launch positions twice. Predeclare a go/no-go bar: reject
on any exactness failure; advance only with a consistent warm win over the
same-build VM (median paired ratio at most **0.85**, wins in at least 7/8
blocks). This is a triage threshold, not parity or a predicted speedup.
If it fails, don't widen admission. A positive outcome still needs actual
emitter integration, default-off byte-identical codegen, normal and native
full suites, ASan/UBSan, alternate representation/portable dispatch refusal
or proof, return-GC and disassembly checks, and separate service/adversarial
tests before a scored candidate.

**Campaign vetoes:** no ABI change, no default flip, no dropped polls or
credits, no speculative code replacement inside a running invocation, and
**no partial-demand scoring**. No fib memoization/closed form or selecting
only part of the quicksort work. Keep the historical panel as a trend
control; a parity claim needs same-build whole-suite A/B, full matched sort,
Mandelbrot grid, both statistics and full matrix product, all eight answers
and print bytes, with startup and offline build reported separately
([campaign gates][rules]). No result in this proposal is a measured win.

[emit]: ../../../src/core/emit.c#L77-L112
[typed-emit]: ../../../tools/callgraph-emit-native.ben#L84-L112
[eligible]: ../../../tools/loop-executor.ben#L121-L191
[select]: ../../../tools/callgraph-executors.ben#L130-L166
[pc-switch]: ../../../tools/loop-executor.ben#L566-L582
[register]: ../../../tools/callgraph-executors.ben#L416-L448
[verify]: ../../../src/core/native_registry.c#L103-L261
[panel-build]: panel_build.py#L186-L222
[panel-check]: panel.py#L79-L113
[panel-run]: panel.py#L318-L352
[aot-log]: ../aot/results-2026-12-01.json#L58-L101
[fused]: ../../../src/core/vm_superops.h#L76-L114
[call]: ../../../src/core/vm.c#L2960-L3044
[frame]: ../../../src/core/fiber.c#L845-L975
[header]: ../../../src/include/bender.h#L1170-L1186
[ladder]: ../../../tools/loop-executor-call.ben#L242-L345
[enter]: ../../../src/core/vm.c#L429-L537
[trampoline]: ../../../src/core/vm.c#L540-L597
[ret]: ../../../src/core/native_return.c#L37-L86
[vm-ret]: ../../../src/core/vm.c#L2555-L2583
[fib-panel]: normal-panel.json#L1392-L1417
[sort-panel]: normal-panel.json#L1474-L1488
[julia]: ../julia-codegen/README.md#L3-L21
[sort-source]: ../upstream/bender/perf.ben#L68-L91
[match-caveat]: ../matrix-index/suite-results.md#L86-L89
[vector]: vector-check.py#L44-L59
[census]: self-call/README.md#L8-L29
[rejected]: self-call/README.md#L149-L199
[sort-census]: self-call/README.md#L96-L106
[pop]: ../../../src/core/fiber.c#L1153-L1172
[box]: ../../../src/include/bender.h#L821-L976
[poll]: ../../../src/core/vm.c#L271-L281
[turn]: ../../../src/core/ev_turn_body.inc#L59-L195
[loads]: ../../../src/core/vm.c#L2858-L2877
[tail]: ../../../src/core/vm.c#L3072-L3132
[tail-frame]: ../../../src/core/fiber.c#L1057-L1124
[other-profile]: ../../../docs/internals/aot-known-call-measure/report.md#L13-L15
[gc-mark]: ../../../src/core/gc_mark.c#L601-L637
[gc-gate]: ../../../src/core/vm_gc_gate_impl.h#L6-L68
[strict-fp]: ../../../docs/internals/typed-strict-fp-capability-design.md
[number-ops]: ../../../src/core/vm.c#L626-L758
[backedge]: ../../../src/core/vm_native_attach.h#L80-L86
[array-put]: ../../../src/core/value.c#L893-L922
[put]: ../../../src/core/vm.c#L3216-L3243
[rules]: ../../../docs/internals/aot-parity-tree.md#L96-L110

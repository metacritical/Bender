# Design: observationally minimal frame publication

AI-authored design under user direction. This is a read-only architecture proposal, not an implementation or claim that stores can safely be removed yet. Scope: a bounded, call-free native executor with state held partly in locals; preserve the VM-visible frame at every actual observation point while considering whether steady non-firing polls permit fewer publications.

## Observation points: what may inspect state

1. **A poll that fires.** The original poll is the language/runtime scheduling point. If `bender_native_poll(condition)` returns nonzero, the executor must publish all live boxed slots and scratch state before returning `BENDER_NATIVE_INTERRUPT` with the exact original unexecuted/resumed PC, flags, frame, and quantum budget. The VM must observe the same poll ordinal and state it would see in the baseline.
2. **`NX_EXIT` or generic fallback.** Any VM/interrupt/error/boundary return must publish the complete interpreter-visible frame before the C executor returns; PC and exit kind remain exact. `NX_EXIT` in the current executor sets PC, flushes, and returns (`tools/loop-executor.ben:555`); unsupported operation paths route there before effects (`:969` and boundary macros near `:553-557`).
3. **Collection.** `maybe_collect` may run arbitrary marking/finalizer work and can inspect fiber/frame/slots; no dirty native local may cross it without publication/rooting. Ordinary call/return collectors occur at `src/core/vm.c:3210-3215`, `2719-2733`, and native trampoline return `742-750`. In an admitted call-free nonallocating region, the visible poll itself is not a collection point; other allocations/effects must either be excluded or use a materialize-then-boundary sequence.
4. **Breakpoint, debugger, trace/profile.** Debugger entry and breakpoint paths require original PC and complete slots; profile/trace observers need original call/return events and per-op state. An optimized executor must retain existing descriptor/breakpoint/debug/profile gates and refuse or materialize before any such observer can run. See `src/core/vm.c:2690-2707`, `3131-3215`; native gates in `vm.c:623-649` and `src/core/native_return.c:40-43`.
5. **Fiber/status inspection.** A suspended/queued fiber may be inspected by scheduler, debugger, public fiber APIs or GC. Any operation that can suspend, switch, expose a fiber to another observer, or return control to VM must see the fully published slots, header PC, flags and status. Suspension/resume cannot retain raw locals as authoritative state. Existing full fiber GC traversal scans all frame slots and frame metadata (`src/core/gc_mark.c:590-637`).

## Why a non-firing poll is not an observation point (conditional proof obligation)

`vm_poll_condition` is exactly `(COND) && (relaxed_auto_suspend_load || (quantum && --quantum_remaining <= 0))`; `bender_native_poll` returns that expression (`src/core/vm.c:458-468`). On a zero result it only reads the current thread's auto-suspend flag, quantum and possibly decrements remaining. It does not collect, allocate, invoke callbacks, run bytecode, inspect VM frame slots, mutate fiber status, or switch fibers in this function. Thus, **for the current implementation**, a call-free admitted executor that invokes this helper synchronously and receives zero has no intervening reader of its frame slots caused by the poll itself. Captured `ldu` reads and arithmetic are not callbacks; any call, allocation, effect, or operation capable of exposing/suspending the fiber remains a boundary and invalidates this argument.

This is not a generic statement that no concurrent inspector can ever read the frame. The design must show the current fiber is not concurrently published for inspection during active execution, and the poll's non-firing return does not park/switch it. Any public asynchronous API or future helper behavior change that makes frame slots observable at a poll invalidates the optimization and requires an explicit observer hook or materialization.

## Candidate policy: publish on firing branch and all exits

A proposed emitter/runtime contract can defer bulk slot publication across a sequence of **non-firing** polls only when all above preconditions hold. Keep publication immediately before every region exit, generic fallback, error/deopt, collector, actual interrupt return, debugger/profile boundary, and status/suspension handoff. At each original poll:

```c
if (bender_native_poll(1)) {
    publish_all_live_slots_and_scratch();
    NX_EXIT(original_poll_pc, BENDER_NATIVE_INTERRUPT);
}
```

Do not publish only after the interrupt return or move the poll. Preserve poll condition/weight/frequency/order, every decrement and auto-suspend check, original `NX_EDGE`/retirement/telemetry ordering, precise PC, and `NX_EXIT` exit kind. If a poll helper can signal a safe point or collect before returning in a future/runtime-specific configuration, publication must occur before entering it or that configuration must fall back to always-publish. Keep frame stores on all ordinary exits and on poll firing; no dirty native state may be lost when leaving the executor.

This is a candidate policy to test and prove, not an automatic permission to remove stores. Any store currently required for aliasing captured environments or externally inspectable slots must remain if the alias can observe a value between those explicit boundaries.

## Alias and mutation constraints

- Slots used by upvalue environments may alias live caller/callee frame slots. A deferred publication is unsafe if a closure, callback, other fiber, debugger, or concurrent API can read/write those slots during the region. The initial safe scope therefore excludes calls, closures/captured writes, allocations, and any reentrant path; a read-only capture is permitted only if it cannot expose mutable local slots through its environment during the active region and every required LDU still reads the real live value. In the existing resident Mandel region (`tools/native-mandel-region.ben:53,87`), there are two publications per iteration: only the pre-poll publication at line 87 is covered by the non-firing-poll argument. The pre-capture publication at line 53 must remain in v1 because the capture may alias the executor's own slots (region tests cover on-stack aliases to slots 0..10) and the subsequent LDU at line 58 must see the live value. Deferring that pre-capture publication requires a separate no-self-alias proof.
- A guard/fallback that reads frame slots must first publish local dirty state, then perform the original read/validation at its original PC and side-effect order. Never cache capture values across iterations or move validation ahead of poll/guard semantics.
- All local state must be reconstructed from the real frame at arbitrary-PC resume. No raw local or slot pointer may survive `NX_EXIT`, collection, frame growth, fiber suspension, or thread/fiber migration.

## What must stay identical for debugger and fiber/status

- At every observable point: exact frame slot tags and payload bits (including signed zero/NaN where relevant), all scratch/argument slots, `fiber->frame`, `stackstart`, `stacktop`, `BenderStackFrame.func/env/prevframe/flags`, saved PC, result destination and pending call state.
- At poll: same condition, poll count, edge/tick/retire counters, auto-suspend/quantum decisions and `quantum_remaining`; firing poll returns with same interrupt PC and resume flags. A non-firing poll may defer stores only under proved non-observation and synchronous same-thread execution.
- At debugger/profile/trace entry: original PC and slots before observer runs; do not bypass breakpoint checks or call/return/per-op hooks. If mode is active and exact state cannot be shown, refuse to optimized region.
- At fiber status transition: publish before the fiber can become suspended, yielded, dead, queued, handed off or externally inspected. Preserve status/flags and signal values; resume invalidates any cached local state and begins from committed PC/slots.
- At GC: frame function and environment graph plus every slot are valid roots before collector entry. Raw C locals are not roots. Reacquire pointers after collection/reallocation.

## Required proof and validation gates

1. Enumerate every observer and every call/effect/suspension edge in the admitted CFG; prove no observer can run between a zero-return poll and the next mandatory publication.
2. Prove poll helper implementation/config exactly (interrupt-enabled/disabled, TLS/atomic variant) and no hidden callback, GC, fiber switch or status exposure when it returns zero. Unknown configurations preserve eager publication.
3. Instrument an untimed differential harness that snapshots every slot and header at each firing poll, exit, fallback, GC hook, debug/fiber status transition; compare eager-publish baseline against delayed-publication candidate. Include capture aliases/mutation, quantum boundaries, auto-suspend, invalid input, arbitrary-PC resume and all error paths.
4. Inspect generated and linked code for publication at all firing/exits and reduced stores only on non-firing path; no change to the `bender_native_poll` call or poll schedule unless separately specified.
5. Keep debugger/profile/breakpoint/interrupt-disabled and portable builds on proven fallback unless independently tested. No benchmark or speedup conclusion follows from fewer static stores alone.

No implementation, build, test, profile, timing, or benchmark work is part of this design note.

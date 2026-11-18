# Phase 9 decision: keep real frames and materialize at existing observers

AI-authored architectural feasibility review, user-directed. Reviewed independently; no change to VM stack shape, GC, debugger, profiler or marshaling. **No-go for a lazy-frame prototype targeting the current private tiny-call path.** The evidence does not isolate enough avoidable frame overhead to justify changing the required observer contract. No request to waive a guarantee is implied.

## Cost evidence, and what it cannot say

Phase 4's private-path profile had 843 samples, with 464 at verifier/structure/private-frame check leaves. The reported top-of-stack counts also included 10 in `native_ret_pop_impl` and seven in `bender_fiber_funcframe`. Those two numbers are not the total cost of frames or boxed stores: sampling is inclusive of the observed process, overhead may appear in callees, and there was no useful public profile. Neither divide by 843 to estimate complete frame cost nor substitute operation counts for cycle attribution. The 15→1 verifier work reduction in Phase 5 gave a 14–16% improvement within a losing ABI. It did not change the number of real frames or collection checks. Phase 6 and Phase 8 show an alternative: keep the physical frame and delay specifically proved scalar stores only inside a pure callback-free region, where observability can already be verified.

## Current observers and invariants

| Surface | Actual dependency |
|---|---|
| `fiber.c` frame push/pop, tail replacement, native `vm.c` trampoline and `native_return.c` | Exact `prevframe`, function/environment, flags, `stackstart/top`, slot space and original CALL/PC0/RETURN/caller-resume frontiers; detach before slot reuse; nil-init scanned locals; arity/overflow before commit. |
| `gc_mark.c` | Walks physical frame links and scans function, environment, pending arguments and boxed slots; an unregistered raw C local is not a root. |
| Caller PUSH/CALL/return collection seams | Existing real-finalizer tests inspect and mutate pending copies, child args, caller result and existing bytecode words. The saved caller CALL PC is visible during return collection. Any raw state reused afterward must yield to the authoritative live state. |
| Closure/upvalue ownership | `BenderFuncEnv` may depend on the exact frame offset, environment identity, function layout and old slot contents at detachment. A virtual frame changes both its lifetime and mutation model. |
| `debug.c`, errors, stepping | Stack walk, locals, flags, original opcode PC/source and all visible slots; breakpoint invalidation, synchronous exception and result observers must see ordinary state, not just final results. |
| Trace/profile and callback/reentry | Maintain identity and order of call/return events, args and results. Do not leave cleanup-required ownership spanning unwound C execution. Nested reentry, suspension and interrupt/budget exits need exact resumable PCs. |
| `marsh.c` | Parked fiber serialization includes stack bounds, flags, frame linkage, function and original PC offsets, env and values; current C-frame/alive restrictions are observable too. |

Actual sweep callbacks were tested for nonallocating observation and mutation. The synthetic post-collection reentry tests do not assert that arbitrary reentry inside sweep is supported. This distinction does not make deferred boxes invisible to real collector observation.

## Conditions to reopen

1. A new predeclared study isolates materializable header/slot cost and a realistic workload benefiting from it. Audit spills, validation, polls and collection scheduling separately. Existing profiles do not give a causal upper bound.
2. Specify real-vs-virtual ownership, authoritative root and value maps, flags, environments, slot/PC mapping, stack growth/pointer refresh, C/native stack interaction, exception unwinding and idempotent materialization.
3. Define materialization or precise virtual scanning before every relevant GC/finalizer, callback/reentry, debugger/trace/profile and serializable/suspended frontier. Reconcile observer changes without replay, including boxed-slot or in-place invalidated bytecode edits.
4. Prove compatibility for debugger/stack APIs, serializer, profiling attribution and exact retirement/polls with independent review and adversarial differential tests. If the proposal requires a change to the existing exact-frame/observation contract, obtain the user's explicit approval first.

Keep the existing real-header design, default-off research flags, and earlier [exact-frame inline no-go](native-exact-leaf-inline-decision.md). This is a scoped prioritization and correctness decision, not a proof that lazy materialization is impossible.

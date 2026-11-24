# Typed Residency Execution Prerequisites

## Accepted analysis foundation

- C0 boxed straight-line contracts, C0.5 point-in-time snapshots, reduced C1 CFG/fixpoint, C2 comparisons and C3 arithmetic preguard obligations are analysis-only.
- No analyzer or verifier result authorizes code generation or execution.
- Stage 0 root-publication instrumentation remains blocked on signal/fiber ownership and closed-world entry/dispatch proof.

## Phase E0: strict-FP and trap-state contract

1. Inventory actual compiler flags, floating environment, exception masks, trap handlers, errno behavior and NANBOX/NONNANBOX number checks on every supported target.
2. Define a runtime capability query that is immutable for one executor invocation and can fail closed without callbacks or allocation.
3. Prove pre-operation guards are bit-inspection only and cannot raise FP exceptions.
4. Specify exact publication and PC state before an operation that may trap, or formally exclude observable traps with tested platform gates.
5. Independently verify machine code performs exactly one ordered FP operation without contraction, reassociation, excess precision or speculative replay.

## Phase E1: live identity, epoch and entry binding

1. Bind a verified immutable contract to the exact live definition words, flags, constants, environment shape and supported profile.
2. Revalidate at every entry or under a proven mutation epoch; reject ABA and stale descriptor reuse.
3. Make allowed entry masks and poll-resume entries exact, independently supplied and verified.
4. Bind per-instance environment and alias guards at runtime; never capture instance pointers in descriptors.

## Phase E2: root-publication and deoptimization proof

1. Resolve Stage 0 per-fiber/per-invocation ownership, switch, callback and longjmp semantics.
2. Prove every guard failure, poll firing, callback, frame growth, collection, return and VM exit publishes all raw R/B slots including dead slots and commits the correct original PC.
3. Reject direct descriptor calls and private dispatch unless they pass the same audited entry handshake.
4. Preserve interpreter effect and polling order exactly.

## Phase E3: bounded emitter and verification

1. Emit only the independently verified common contract subset; keep default-off.
2. Add forced deoptimization at every guard and poll boundary, arbitrary-PC tests, GC/fiber stress, portable dispatch, NANBOX/NONNANBOX and sanitizers.
3. Compare full slots, PC, output, FP environment and dynamic effect counters against the interpreter.
4. Benchmark only after independent correctness GO; promotion requires predeclared paired target and unrelated-control thresholds.

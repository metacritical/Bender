## Status (archived 2026-11-19)

IMPLEMENTED (4fde4268, 0de7ea55); measured on residual-direct (ecd5c890).

# Capability 1c — noncapturing known-call implementation

AI-authored implementation under user direction; previous phase commits are parent-owned. No commits/pushes or timings by implementation agent. Captured-callee support remains separately gated.

1. Reinspect current verifier/explicit registration/lazy attachment/revalidation to resolve the captured-environment review question; amend design with exact current evidence and scope v1 noncapturing.
2. Implement narrow default-off known-descriptor call selection/entry for plain fixed-arity sites in existing eligible callers, using real frames and existing poll/GC/deferred-return order.
3. Add refusal/state/interrupt/GC/profile/debug/epoch differential tests; run default golden and full native gates.
4. Build matched residual-direct ordinary registered-leaf control/treatment with private mode off, prove call-site activation and linked path, freeze unique cohort and notify parent before independent timing.
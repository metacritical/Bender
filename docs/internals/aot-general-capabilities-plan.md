# General AOT capabilities — native caller / known callee

AI-authored design under user direction. Current task is Capability 1a design only: no production code, builds, timing, commits or pushes.

1. Inspect authoritative ordinary JOP_CALL/JOP_RETURN, native call-enter/ret-pop/trampoline, registration and epoch validation contracts.
2. Design a narrow opt-in known-callee route for fixed-arity sites in already-eligible callers with registered callee executors; preserve real VM frames, roots, poll/interrupt, debugger/profile and exact fallback semantics.
3. Specify captured-closure handling or explicit scope exclusion, no-go cases, proof obligations and differential/activation acceptance gates.
4. Write docs/internals/aot-known-call-design.md and send the document path to the parent for Luna review before any implementation.
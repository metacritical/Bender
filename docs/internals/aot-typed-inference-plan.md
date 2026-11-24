# Track T2 — guarded typed-opcode and AOT inference design

AI-authored read-only design under user direction. No builds, tests, workload runs or implementation changes.

1. Read T1 inventory and inspect typed VM/compiler/inference/hint wrapper consumers, including every mismatch-panic site.
2. Design unified hint/inferred-candidate guard semantics, finite-lattice whole-program fixpoint, exact-identity sidecar and opcode compatibility.
3. Specify correctness-first wrapper fallback fixes, staged local/interprocedural/compiler/emitter integration, tests/no-go/documentation conventions; write T2 design and notify parent for review.
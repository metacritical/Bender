## Status (archived 2026-11-19)

IMPLEMENTED (a0b9f5eb) after a stalled low-effort attempt was escalated.

# Capability 2b — generic bounded region proof V0

AI-authored verifier implementation under user direction; no emitter integration, commits/pushes or timing. Terra currently owns host: read-only preparation only until explicit release.

1. Read V0 design/handoff/stub/tests and existing CFG/type/range analysis helpers; identify exact schema and theorem preconditions.
2. After host release, implement ≤500-line entry module with cohesive helpers as needed: decoded CFG dataflow/lattice/guards/joins/widening/invalidation and generic checked sum-of-squares invariant; fail closed with structured reasons.
3. Test real Mandelbrot certificate (finite zi/zr, exact-i32 counter), num-kernel same-rule certify or explicit structured refusal, no-bound refusal, exceptional constants, aliases and adversarial theorem precondition mutations.
4. Review soundness/certificate evidence, report files/gates and stop compute before any host handoff. No emitter integration.
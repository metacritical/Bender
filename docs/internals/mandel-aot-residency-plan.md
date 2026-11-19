# Mandelbrot AOT guarded residency

AI-authored implementation under user direction; AOT C only, no JIT/opcodes, timings, commits or pushes.

1. Coordinate matched inputs/protocol/freeze with Terra; inspect current PC0 split and exact Mandelbrot bytecode, poll observability and boxing contracts.
2. Implement an exact bytecode witness and shared guarded domain with automatic generic fallback; separately select boxed guard-only and native-double resident lowering only where all semantics can be established.
3. Preserve arithmetic order, live captured reads, every original poll and counters; publish exact boxed slots/PC at observable seams and preserve untouched arbitrary-PC resumes/default C bytes.
4. Add bit-level/state differential tests covering exceptional inputs, capture mutation, interruption, all exit slots and generic fallback; run default golden and native suites.
5. Build matched kernel/cohort arms, inspect linked data flow for actual residency, freeze metadata, notify Terra and parent after all compute stops. Document unavailable contrasts rather than weaken safety.
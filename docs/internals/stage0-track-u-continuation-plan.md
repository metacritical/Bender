# Stage 0 and Track U Continuation

## Current accepted state

- Guarded array reads are default-on with explicit rollback and independently verified paired evidence.
- The captured FASTA numeric-state leaf is retained default-off behind its explicit opt-in; correctness gates passed, but its valid paired result missed the predeclared default-on performance threshold.
- The scalar store-materialization audit is useful but is explicitly not complete GC root-publication coverage.
- Track U U1 must be reauthored from concepts through endpoint `d8577ab7`; U2 remains quarantined.

## Phase 1: Complete Stage 0 root-publication diagnostics

1. Inventory every current raw-local emitter and every collector, callback, frame-growth, observation, yield/switch, poll, and executor-exit boundary.
2. Add a separate internal audit module containing scalar-only diagnostic state; never make it a root and never change production root selection.
3. Require generated resident emitters to mark dirty VM-visible slots and publish them before every annotated boundary.
4. Instrument trampoline/helper boundaries and fail loudly when dirty state reaches one.
5. Add positive and mutant tests for missing publication, callback/collection/frame-growth/fiber-resume exits, arbitrary-PC entry, and build-mode variants.
6. Obtain an independent adversarial GO; preserve the existing scalar materialization audit as a narrower complementary check.

## Phase 2: Reauthor Track U analysis only

1. Create a new cohesive `tools/native-typed-body.ben` analyzer and independent `tools/bytecode-rep-verify.ben` verifier.
2. Start with no generated typed code: analyze exact bytecode words, flags, constants, CFG, entry masks, representation states, joins, writes, and refusal reasons.
3. Bind a versioned contract to the exact definition; fail closed on stale or forged contracts and malformed joins.
4. Add exhaustive verifier mutants and historical U1 concept fixtures. Do not import U2 raw calls.
5. Only after Stage 0 and analysis/verifier review are green may a separate emitter phase begin.

## Phase 3: Typed emitter, adversarial verification, and measurement

1. Add default-off typed emission for a bounded straight-line/one-loop subset.
2. Preserve arbitrary-PC VM fallback, exact poll/effect ordering, full materialization before all observable boundaries, portable AOT, GC/fiber correctness, and exact output.
3. Independently verify forced deoptimization at every guard, all quantum budgets, fiber growth, GC seams, signed-zero/FP cases, NANBOX/NONNANBOX, portable dispatch, and sanitizers.
4. Benchmark only independently approved artifacts using frozen feature-off/on builds and unrelated controls.
5. Keep the feature opt-in unless every correctness and predeclared performance gate passes.

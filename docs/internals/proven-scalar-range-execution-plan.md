# Proof-driven C unboxing improvements

**AI-authored implementation and experiments; user-directed execution.** Baseline03a8fbb8, keep C and original bytecode as sole Bender IR. Implement the approved next sequence without removing polls/observable state or adding JIT/runtime executable memory.

## Phase 1 — one-site proof-driven finite-check elimination
1. Inspect current scalar type verifier/emitter and machine evidence; independently design a bounded, recomputed original-PC range certificate for induction increment under explicit entry guards. Arbitrary original-PC/resumed state must either satisfy guards/proof or retain checked fallback. No source-name/workload constants as proof, no hints/PGO trust.
2. Implement small cohesive range-analysis/checker module(s), separate numeric type facts from finite/range/integrality facts. Initial scope deliberately narrow: ONE proven arithmetic site, such as guarded induction addim1 under verified bound/branch and one natural backedge. Unsupported/ambiguous/capped cases refuse.
3. Make scalar C lowering consume the independently checked certificate and emit matching actual guards. Omit only the proven site's per-result isfinite check; leave all other finite checks, arithmetic order, polls/retirement/fallback PCs and full-state materialization unchanged. Keep independent opt-out and byte-identical default-off behavior if a new flag is used.
4. Independently test proof forgery/missing edges/guard bounds, arbitrary header/entry PCs, fractional/negative/NaN/Inf/DBL_MAX/carried mutations, aliases, zero-trip roots, conditional writes, quantum1/2/autosuspend/GC/debug, portable/NONNANBOX/nointerrupt/sanitizers. Compare interpreter/generic/current scalar/new scalar, full parked state and exact failed-op retirement.
5. Inspect emitted and actual linked machine code to prove the one check disappeared only with valid proof. Freeze a NEW distinct after/baseline experiment protocol, code/input/binary hashes before timing; no retuning/retries of old frozen studies. Measure fairly and independently audit all records before a win/no-win claim.

## Phase 2 — representation-only materialization specialization
After Phase1 correctness/evidence, identify residual tag/dirty dispatch not already eliminated by Clang. Recompute per-PC/path exact facts; specialize only proved tag/dirty choices while preserving every GC/debug observable slot and actual conditional writes across iterations. If no machine work remains, report no change rather than manufacture an optimization. Independent state/GC/poll review and fresh bounded tests/measurement required.

## Phase 3 — private typed C leaf calls
Add one exact-identity, nonallocating eligible scalar leaf private double ABI plus unchanged boxed/public entry, consumed by a verified native caller. Preserve call polls, frame/trace/debug/profile/GC/stack/redefinition semantics and fallback before effects. Add separate call-containing ordinary-source witnesses; prove actual direct unboxed activation. No allocating/callback/general call extension without separate proof.

## Scope and discipline
One owner per source surface; strong independent correctness review, parallel test authoring; central serial builds/timings. New source modules aim<500lines. Preserve unrelated dirty studies/root plans and all prior evidence. On-demand external C compilation/cache remains a design proposal, not authorization for JIT or a new deployment subsystem in this work. Commit scoped verified milestones, no push. Broader whole-language unboxing/SBCL parity is not completed by a subset.
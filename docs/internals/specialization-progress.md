# Whole-program specialization: plan and progress

User-directed priorities, AI-authored implementation log by OpenAI GPT-6.3 Astra.
Base: `5b392edbd` on `perf/aot-backend`. Check items only after verification.
This tracks compiler work alongside the frontend roadmap. It does not change defaults.

## Phase 1 — P0: shared inference and representation

- [x] Locate the semantic SSA solver (`early-inter-flow.ben`, `early-inter-worklist.ben`)
  and separate it from the native ABI inference in `callgraph-inference.ben`.
- [ ] Extend interprocedural facts; test recursion, mixed callers, unknown edges and budgets.
- [ ] Carry unboxed arguments, results and captures across proven calls; test invalidation.
- [ ] Specialize by argument types with bounded variants and a generic fallback.

## Phase 2 — P0: arrays and loops

- [ ] Infer homogeneous element types, tracking mutation and aliases.
- [ ] Hoist redundant guards using induction and range proofs; retain zero-trip behavior.
- [ ] Compare Fannkuch, spectral norm and matrix loops against VM output and optimized assembly.

## Phase 3 — P1: allocation and calls

- [ ] Extend escape and alias summaries through calls and mutable captures.
- [ ] Scalar-replace eligible tuples, records and closures; preserve identity and GC roots.
- [ ] Cost inlining using body size, loops and register pressure.
- [ ] Evaluate pure constant calls under a budget, preserving exceptions and binary64 behavior.
- [ ] Specialize hash and string operations; verify mutation and equality semantics.

## Phase 4 — P2: profitability and backend verification

- [ ] Expose safe vectorization opportunities; preserve rounding and alias constraints.
- [ ] Use profile feedback to rank proven candidates. Measure misses, code size and compile time.
- [ ] Compare generated C, direct AOT and JIT separately, confirming actual entry and fallback.

## Verification and log

Keep proofs shared and target lowering separate. Preserve suspension, poll positions,
deoptimization and exact VM results. Before performance changes capture bytecode
and optimized SBCL assembly. Use clean, version-checked builds, focused regressions,
full tests, then matched repeated timings with checksums. Keep raw captures private.
Record failures and regressions before considering default changes.

2027-01-01: Started Phase 1. The existing solver already propagates facts through
known fixed-arity calls and widens escaping parameters. Inspect transfer functions next.

# Whole-program specialization: plan and progress

User-directed priorities, AI-authored implementation log by OpenAI GPT-6.3 Astra.
Base: `5b392edbd` on `perf/aot-backend`. Check items only after verification.
This tracks compiler work alongside the frontend roadmap. It does not change defaults.

## Phase 1 — P0: shared inference and representation

- [x] Locate the semantic SSA solver (`early-inter-flow.ben`, `early-inter-worklist.ben`)
  and separate it from the native ABI inference in `callgraph-inference.ben`.
- [x] Propagate nonnegative bitmask bounds across calls with merged numeric inputs.
- [ ] Extend interprocedural facts further; test recursion, mixed callers, unknown edges and budgets.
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

2027-01-01: `084009a46` extends `early-facts.ben` for `band` with a proven
nonnegative integer constant on either side. Bounds describe normal returns only.
The existing finite grid rounds 255 outward to 256; no change to throw behavior.
Clean `NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1` build reported `1.0.0-084009a46`.
`BENDER_NO_PROFILE=1 build/bender test/suite-wpo-inter-flow.ben`: 143/143 passed,
including reversed graph order, two callers, forwarding, zero and negative masks.
Full `make test` passed with the same flags and `BENDER_NO_PROFILE=1`.
The GC barrier test caught the deliberately broken `NO_OVERFLOW_MAJOR` mutant
as expected. No timing or native entry claim.

2027-01-01: Recorded clean `bf45af2d5` bytecode and optimized SBCL ARM64
listings for all nine Game sources and three vector variants. Six balanced
baseline rounds checked every output. Six Bender builds accepted shared
training; the three stdin programs used static ranking. An initial profile
reuse experiment changed options and was rejected; retraining isolated
the full-writer regression with `GLOBAL_ARRAYS`. Keep one compiler
configuration across programs and separate source variants.

2027-01-01: `83dce8025` adds [explicit byte operations](string-bulk.md)
with separate workload variants. `93079528d` adds [PEG scanning](peg-scan.md)
for existing calls. The shared array selection now retains the existing
full-writer optimization only after checking both representations.
Initial shared-array suite: 215/215 after correcting the fixture to return
an ordinary array read instead of a tail call. Clean qualification pending.

2027-01-01: `137c85009` retains integer full writes in the shared planner.
`2af8b86da` carries [signed bitwise values](bitwise-inference.md) across
guarded private calls in the optional C machine path. `GLOBAL_ARRAYS=1`
also lets the strip planner consider a captured result of a local sequence
factory. A final symbol bound directly to a sequence constructor is only
a hint. Live receiver, element, index, capacity and poll guards still apply.
In the reverse-complement listing this admits PCs 3–22. The outer input
loop still has multiple latches and calls outside this strip.

Next: clean combined qualification, linked fallback tests and fresh timing.

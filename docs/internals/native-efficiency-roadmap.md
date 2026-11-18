# Native efficiency roadmap beyond the verified private ABI

AI-authored roadmap, incorporating the user's requested priorities and supplied subagent observations. This update extends the standing plan; it does not start implementation or new benchmark trials.

## Target and constraints

Target comparable machine work under matched semantics on explicitly specified workloads—not an undefined universal SBCL performance level. Preserve C as the backend and original bytecode as Bender's sole IR; no JIT or separate Bender IR. Preserve agreed floating-point semantics: no implicit reassociation, FMA contraction or changed rounding behavior. Profiles may select candidates, never supply unchecked semantic facts.

Existing frame, root, poll, GC, original-PC fallback, debugging, tracing, profiling and exception contracts remain in force. Materialization may be reduced only through independently checked proofs. Lazy frame reconstruction requires a separate architecture decision; this roadmap does not authorize silently relaxing exact-frame requirements.

## Completed baseline — retain evidence, not performance claims

1. `ffa8efde`: verified scalar-check removal; no established elapsed-time win; default off.
2. `ed653337`: successful-write-tag specialization; root executor minus 120 bytes; no established elapsed-time win; default off.
3. `7bc2ed56`: separately verified native return-GC saved-PC parity correction.
4. `0ac9bd02`: bounded real private numeric-call ABI, independently verified with original-bytecode proofs, adversarial tests and linked raw transport evidence. Frozen same-binary experiment measured 3.75–3.78 times slower elapsed execution on tiny calls. Keep default off and experimental. The mechanism milestone is complete; the efficiency objective remains open.

Do not rerun or retune these frozen studies to manufacture a favorable result. New hypotheses require separate predeclared experiments.

## Phase 4 — Find the dominant residual costs on meaningful call workloads

- Design ordinary-source callers with meaningful arithmetic before and after calls, loop-carried values, branches/merges and consecutive calls. Include multiple arithmetic intensities rather than only tiny leaf demonstrations.
- Separate native coverage expansion from private ABI effects using matched controls. Establish exact oracles, workload boundaries, compiler/CPU policies and matched SBCL settings where a cross-runtime comparison is justified.
- Inspect actual linked code for repeated structural validation, type/finite checks, frame work, polls/GC checks, spills/reloads, memory round trips and dispatch. Distinguish static code size from dynamic executed work and startup-inclusive counters from the timed region.
- Freeze a new correctness-first measurement protocol and rank supported optimization targets. Do not assume numeric wrapping is expensive: NaN-box wrapping can already be effectively free.

Exit gate: independently reviewed evidence identifies the dominant avoidable costs and a bounded next change. No speedup is promised.

## Phase 5 — Amortize independently verified facts over valid lifetimes

- Represent separate facts for numeric type, finiteness, integer-valuedness, range, callee identity, nonallocation and absence of callbacks; add element-type/bounds facts alongside specialized data work.
- Specify invalidation and revalidation separately for calls, collections, mutations/redefinition, debugger/trace/profile changes and control-flow merges. Epochs are sufficient only where their mutation coverage is proved.
- Reuse a justified entry guard across substantial work. Avoid repeatedly re-running full structural proofs at each operation or call when a sound lifetime contract can replace them.
- Implement one bounded amortization candidate selected by Phase 4; preserve authoritative boxed state and precise fallback.

Exit gate: adversarial invalidation tests, actual linked check removal and a fresh matched experiment; retain default-off or reject the change on regressions.

## Phase 6 — Extend raw residency across larger native regions

- Maintain raw values through loop iterations, consecutive native calls, branches, joins and caller continuations.
- Verify def/use, aliasing, liveness and representation joins directly on original bytecode. Keep boxed mirrors correct wherever observability requires them; numerical deadness alone does not authorize deleting observable state.
- Emit larger, simpler C regions with clear scalar locals, explicit control flow, proven type-specific operations and narrow aliasing/runtime boundaries. Let Clang construct SSA and allocate registers; do not add another Bender IR.
- Reload or invalidate facts at actual runtime boundaries; preserve polls, collector roots, retirement and original-PC exits.

Exit gate: independent residency/materialization proof, exact-state tests, machine evidence for fewer reloads/spills/checks and a separately frozen representative experiment.

## Phase 7 — Inline small, proven callees safely

- Select small callees by verified bytecode semantics and live identity, not source names or profile assumptions.
- Preserve required logical/real frames, trace/profile/debug observations, call/return polls, collection behavior, exceptions and fallback frontiers. Existing frameless precedents do not prove the stricter contract.
- Expose constants, scalar locals and control flow to Clang for propagation and redundant-check/store elimination without changing FP semantics.
- Compare safe inlining with the same non-inlined native coverage and with retained private-call controls.

Exit gate: independent call-boundary review, adversarial GC/debug/redefinition/budget tests, linked call-removal evidence and matched measurements. If current frame semantics prevent the intended gain, document that limit rather than eliding frames implicitly.

## Phase 8 — Specialize numeric data access and allocation

- Audit the cost and compatibility of unboxed numeric array representations, known element types and specialized indexing.
- Independently verify bounds and alias/mutation lifetimes before eliminating checks. Preserve dynamic fallback and GC write/root/barrier semantics.
- Reduce generic container lookups and pointer indirections, improve locality and avoid proven-unnecessary temporary aggregates.
- Evaluate array-heavy and allocation-heavy workloads, not only scalar arithmetic; keep representation/API changes separately scoped.

Exit gate: structural and mutation/GC proofs, adversarial bounds/alias tests, allocation and machine-work evidence, and fresh matched measurements.

## Phase 9 — Separate feasibility decision for lazy frames/materialization

- First quantify frame and boxed-mirror overhead remaining after earlier phases.
- Design reconstruction metadata and ownership for stack walking, debugger/trace/profile observations, GC scanning, exceptions, reentry, interrupts and exact original PCs.
- Determine whether observable equivalence can satisfy the existing contract. If the design needs a contract change, obtain explicit user approval before implementation.
- Only after independent architecture approval, implement a bounded opt-in prototype and test reconstruction/deoptimization at every required boundary.

Exit gate: an explicit go/no-go architecture decision. This is a major runtime feature, not an assumed small emitter optimization or a mandatory performance win.

## Phase 10 — Integrate demonstrated wins and reassess matched-runtime gaps

- After each bounded change, run full native/default compatibility and golden gates plus independent source, linked-machine and raw/statistical review.
- Preserve complete negative/null results. Keep experimental or losing paths off; do not accumulate complexity merely because a mechanism can be implemented.
- Compare Bender and SBCL only on matched workload semantics, numeric types/representations, optimization settings, allocation, timing boundaries and instrumentation. Report per-workload gaps rather than a universal efficiency claim.
- Promote defaults only when evidence and compatibility justify them; document residual costs and remaining coverage. Commit scoped milestones, preserve unrelated work and do not push without authorization.

## Current scheduling status

The bounded Phases 4–10 execution is complete; see the [results and remaining gaps](native-efficiency-roadmap-results.md). Phases 7 and 9 ended with reviewed no-go decisions, not new runtime implementations. Private-route proof reuse, pure-tail residency, and one immutable tuple fold remain opt-in. Broader efficiency, mutable and unboxed data, and any change to observable frames remain open.
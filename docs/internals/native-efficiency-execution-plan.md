# Native efficiency execution plan

AI-authored, user-directed. The standing roadmap is `docs/internals/native-efficiency-roadmap.md`. Keep its completed baseline and pending phases. First execute Phase 4; carry the evidence forward through later phases in order. A negative measurement is acceptable, not a reason to retune. No JIT or new Bender IR, no implicit FP transformations, no weakening real frame, root, poll, GC, or observable-PC guarantees, no push.

## Active Phase 4
1. Inspect the current checkout, tools and frozen private-call evidence. Design meaningful ordinary-source call workloads (arithmetic around calls, loop-carried state, branches/joins, consecutive calls), and identify controls that distinguish native coverage from enabling the private ABI. Check actual emitted coverage; do not assume the narrow verified caller generalizes.
2. Build and verify the workload/oracles using current code. Inspect exact linked paths and, where possible, collect separate work attribution without instrumenting timed binaries. Prefer a reproducible, bounded before/after protocol, sealed before timing; disclose host/tool limits and distinguish process counters from inner work.
3. Review raw results and machine evidence, report a supported next optimization target (or a specific evidence gap), and retain negative results. No production fast-path or eligibility changes mixed into measurement. If meaningful workloads cannot activate the current ABI, treat that as a coverage finding and report separately from supported inner-call comparisons.

## Later phases remain gated
5. Amortize independently proven checks with explicit lifetimes.
6. Extend residency across larger, simpler native C regions with exact fallback.
7. Inline small proven callees with required observation semantics.
8. Specialize numeric data access with bounds, aliasing, mutation and GC proofs.
9. Assess lazy frames separately; ask before changing any observability contract.
10. Integrate demonstrated wins and reassess matched per-workload SBCL gaps.

Keep prior studies frozen, preserve unrelated changes, keep experimental defaults off unless evidence supports rollout, and do not call a phase complete without its stated gates.
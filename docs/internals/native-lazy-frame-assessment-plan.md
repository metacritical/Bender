# Phases 9–10: assess frame observability and matched comparison limits

AI-authored, user-directed. Phase 8 paired experiment is sealed and running; wait for its audit before its result/commit. Do not alter any frozen study. Phase 9 is a feasibility decision, not approval to change frame observability.

## Phase 9
1. Use actual source to identify frame creation/ownership, interpreter/trampoline entry, original saved PCs, root scanning, exact collector callbacks, debugging/tracing/profiling/serialization and panic/reentry observers. Separate language API commitments from unsupported direct C mutation, but do not silently exclude any demonstrated observer.
2. Quantify the available frame and boxed-slot evidence without treating samples or counts as exclusive time. State remaining unknowns. Compare keeping the real header while delaying reducible stores in a pure frame versus deferring headers through a boundary. A reconstruction scheme would need publication/ownership, precise root mapping, handler/continuation/GC integration and an explicit compatible API contract.
3. Record a reviewed go/no-go decision and exact conditions to reopen; no lazy frame prototype without explicit user approval if a contract change is needed.

## Phase 10
4. Consolidate phase gates, independently verified work deltas and workload-specific results. Maintain default-off for selected research paths; no production switch or historical-study rerun to seek a win.
5. Audit the existing SBCL comparisons for matched semantics/representations and optimization policies, report only supported per-workload claims. If making a new comparison, require a fresh preregistered matched workload and preserve exact same constraints, especially that boxed Bender tuple scans are not comparable to specialized SBCL unboxed f64 arrays without separately accounting for representation. If coverage or calibration is incomplete, document it as a gap rather than report a ratio.
6. Commit scoped evidence, preserve unrelated changes, no push. Complete the bounded roadmap only after final verification and explicit residual gaps.
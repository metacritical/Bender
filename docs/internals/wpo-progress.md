# Whole-program optimization: integration ledger

AI-authored implementation record under user direction. Preserve [the original plan](wpo-plan.md) verbatim. Its 17 sections describe the architecture; section 13 orders the work. Only one phase may be active. Every worker owns a separate branch and worktree, commits tests with changes, and reports its base, tip, scope, validation and status. Review and test each branch before merging into `wpo/integration`, then test the combined result before proceeding. Keep local `master` at the integration boundary until all phases pass; retest on master before a fresh full benchmark.

## Phase 0 — baseline and existing native work (active)

- [x] Archive the original proposal; base `000b7f623238663f07a9f07325dc670dfbc48c24`.
- [ ] Record and review the separate hotpaths delta through `63d620748`. Exclude unrelated documentation changes.
  - [ ] Worker A: deterministic typed-vector numerical parity fixture and regression tests.
  - [ ] Worker B: table and byte-buffer semantic parity fixture and regression tests.
  - [ ] Coordinator: compare VM and native outputs, verify positive native execution and review existing native tests.
- [ ] Validate scoped branches, merge qualified changes locally, verify generated Linalg and run integrated tests.
- [ ] Record evidence and disposition before activating phase 1. Existing timing run on `000b7f623` is separate; flag any concurrent build/test interference.

## Pending, in order

1. SSA identities and def-use diagnostics.
2. Interprocedural function and effect summaries.
3. Constructor provenance and typed vectors.
4. Guard hoisting and nested-loop scalarization.
5. Direct closure calls and captured state.
6. Shared unboxed internal calls.
7. Escape analysis and scalar replacement.
8. Profile-guided specialization budgets.
9. Cached summaries and selective import.

For each phase expand its task tree before implementation. Apply sections 14–16 throughout. Require positive optimization evidence, fallback and differential tests, disabled-mode identity and full integration tests. Record refusal or blockers explicitly; a diagnostic alone cannot qualify an optimization.

# Historical worktree recovery methodology

This is the study plan, not a live worktree inventory. See the [completed audit](recent-worktree-optimization-audit.md) and [Bender–SBCL comparative study](bender-sbcl-comparative-study.md) for recorded findings.

## Objective

Recover only independently reviewed Janet/Bender optimizations, while establishing a rigorous comparison of Chez FASL, Bender bytecode/native execution, and SBCL machine code. Separate static code size, dynamic language-level operations, host instructions, calls, allocation, and GC so no misleading one-bytecode/one-machine-instruction claim drives compiler design.

## Operating Rule

The orchestrator does not implement candidate code. Separate Codex agents own discovery, safety review, implementation, adversarial verification, and benchmarking. Historical branches are never merged wholesale; approved features are narrowly reauthored against current master.

## Phase 1 — Exhaustive Worktree Discovery and Triage

1. Enumerate sibling `../janet*` paths, nested worktrees, `git worktree list`, all branch tips, and non-Git archives.
2. Record path, branch, HEAD, timestamp, dirty state, commits not reachable from master, and last-48-hour activity.
3. Check ancestry, patch equivalence, later renamed/split equivalents, tests, sanitizer evidence, benchmark results, and known failures.
4. Classify each candidate as integrated/superseded, diagnostic-only, unmeasured, unsafe, or actionable.

## Phase 2 — Safety Review and Agent-Only Recovery

1. Give each actionable candidate an independent semantic/GC/fiber/poll/error-PC review.
2. Assign current-tree implementation to a dedicated agent only after review GO.
3. Assign a separate verifier for focused differential, portable/no-interrupt/native-disabled/sanitizer/GC tests.
4. Assign an independent benchmark agent using immutable snapshots, randomized paired trials, hashes, activation proof, and exact output.
5. Promote only when correctness, activation, independent-workload gain, code-size/startup controls, and a kill switch all pass.

## Phase 3 — Current Array Optimization Decision

1. Finish immediate array-overwrite barrier policy tests in enabled/disabled, modular/amalgamated, strict-owner and growth configurations.
2. Finish guarded callable-array read tests for fused/ordinary calls, exact returned values, aliases, wrong arity/type, mutation/growth, interrupts, pending stack, and artifact generation identity.
3. Independently benchmark the frozen 2x2 barrier/read matrix on Fannkuch, n-body, and an unrelated control.
4. Keep guarded reads default-off until final promotion review.

## Phase 4 — Chez FASL and Compilation-Pipeline Explanation

1. Inspect the installed Chez version and the TTFX Scheme build path.
2. Explain what FASL stores, how Chez compiles source/libraries into native relocatable code/data, how loading/relocation works, and which costs it removes.
3. Distinguish startup/load gains from steady-state generated-code quality and GC/runtime behavior.

## Phase 5 — Static Instruction Comparison

For each matched benchmark where artifacts are available:

1. Count Bender source functions, bytecode words, hot-loop words, generated native-C operations, linked native instructions, and cold fallback/helper calls.
2. Count SBCL hot-function machine instructions, loop-body instructions, inlined operations, calls, slow paths, and code bytes.
3. Report static whole-function counts separately from hot-loop counts; do not equate either with executed work.
4. Annotate representation differences such as boxed numbers versus fixnums, generic arrays versus specialized arrays, and cons versus Bender arrays.

## Phase 6 — Dynamic Instruction Economics

1. Collect Bender interpreted dispatches, native-executor operations, boundaries/exits, calls, barriers, allocations, collections, and wall time at matched inputs.
2. Collect SBCL retired machine instructions if a trustworthy platform counter is available; otherwise report samples/disassembly only and mark exact dynamic counts unavailable.
3. Derive dynamic operations per result unit and, where measurable, host instructions per Bender bytecode/native operation.
4. Distinguish interpreter expansion, native-executor expansion, runtime-helper work, allocation/GC, and application I/O.
5. Never infer machine-instruction parity from static bytecode count.

## Phase 7 — Bytecode Optimizer Audit

1. Inventory Bender compile passes: control lowering, superinstructions, liveness, move elimination, LVN, DCE, type/range inference, region selection, and native specialization.
2. Measure bytecode before/after each available generation/pass on representative functions.
3. Identify missed fusions, unnecessary materialization, redundant tag/bounds checks, call boundaries, and frame publication—not merely bytecode count.
4. Rank improvements by dynamic work removed and independent-workload benefit.

## Phase 8 — Next Compiler Stages

After the array decision:

1. Implement Stage-0 root-publication auditing before broader raw residency.
2. Implement a strict captured numeric-state leaf for FASTA only after environment/setu/remainder safety review.
3. Recover Track U U1 module-by-module with independent verification; keep U2 typed raw calls quarantined.
4. Revisit `JOP_IN_IMMEDIATE` only after measured interpreter hit coverage and a current-tree semantic test.

## Completion Deliverables

1. Exhaustive worktree/branch/archive manifest and verdict table.
2. Chez FASL explanation tied to the actual TTFX build.
3. Per-benchmark static Bender-bytecode/generated-native/SBCL-machine-code table.
4. Per-benchmark dynamic work table with exact provenance and explicit unavailable fields.
5. Bytecode optimizer assessment and next three evidence-backed compiler changes.
6. Agent-authored implementations, independent verification, paired benchmark reports, and promotion decisions for approved recoveries.
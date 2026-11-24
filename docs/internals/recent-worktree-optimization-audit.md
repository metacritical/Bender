# Recent worktree optimization audit (AI-authored)

**Snapshot:** 2026-11-23 17:00 UTC (local checkout time); repository `/Users/pankajdoharey/Development/Projects/janet`; main `HEAD` `f42bc2a24e8ca6ec3c4de4e04c5f97a9449056ae` (`master`). This is an AI-authored evidence manifest, not an implementation plan. It records what can be proved from worktree metadata, branch tips, dirty diffs, and the existing result documents. No source or test code is changed by this audit.

## Scope and method

The audit inspected `git worktree list --porcelain`, branch tips, sibling `../janet*` directories, nested `janet/tmp` worktrees, dirty status, and current `docs/internals` result/protocol files. “Integrated” means the relevant change is present in the current main history or has an explicit integration/result record; a branch name or a plausible patch is not integration evidence. “Unmeasured” means no reproducible, current evidence was found. “Unsafe” means a correctness or semantic counterexample is recorded. Paths and object IDs below are exact observations from this snapshot.

## Exact last-48-hour linked-worktree table

Tip timestamps are commit author/committer timestamps as reported by `git show -s --format=%cI`; the cutoff is 2026-11-21 17:00 UTC. The table is intentionally limited to linked worktrees whose tip is within that interval (many older linked worktrees exist).

| path | branch | HEAD | tip timestamp | audit disposition |
|---|---|---|---|---|
| `/Users/pankajdoharey/Development/Projects/janet` | `refs/heads/master` | `f42bc2a24e8ca6ec3c4de4e04c5f97a9449056ae` | 2026-11-22T12:13:33+05:30 | current dirty main; do not conflate with recovered candidates |
| `/private/tmp/bender-g2-gc` | `refs/heads/g2-gc` | `5dd6402631645d9a7ddb106667ba9dacaa8559d4` | 2026-11-22T12:30:25+05:30 | G2 no-go; rooted-under-construction hazard unresolved |
| `/private/tmp/bender-g2-native` | detached | `c5a7b4edd65889489f755aaeaef4f9b9c690c6b9` | 2026-11-22T10:59:13+05:30 | G2 review/native evidence; no promotion |
| `/private/tmp/bender-g2-review` | detached | `8987c5dfbf95be1cc60e6a370c7059ca91b6b2e1` | 2026-11-22T12:00:24+05:30 | G2 review evidence; no promotion |
| `/private/tmp/bender-g4-native` | detached | `95e94084e66aa49c6f4c5ba91f1a7e2eef28d24d` | 2026-11-22T16:37:01+05:30 | G4 native candidate; superseded by regression finding |
| `/private/tmp/bender-g4-tables` | `refs/heads/g4-tables` | `6f90ff5a4e9a36dcbf4a3f85e84e5adb62446e84` | 2026-11-22T23:09:19+05:30 | G4 table timing exists, but unsafe |
| `/private/tmp/bender-phase3-round16-integration` | `refs/heads/phase3-round16-integration` | `26b69a22a31802febf4c150cbaa264edc1281beb` | 2026-11-22T23:10:03+05:30 | phase-3/G4 evidence branch; not an ancestor of current master |
| `/private/tmp/bender-track-u` | `refs/heads/track-u` | `2fa5159c81b2d5dc6d71fb5ce3760deec85394c3` | 2026-11-23T00:51:31+05:30 | Track U candidate; U1 recoverable, U2 WIP/broken |
| `/private/tmp/bender-track-u-review` | detached | `d8577ab7888b7e3342c0d55d0161af5d42c8e84d` | 2026-11-22T16:27:16+05:30 | review snapshot |
| `/private/tmp/bender-track-u-review-r2` | detached | `d8577ab7888b7e3342c0d55d0161af5d42c8e84d` | 2026-11-22T16:27:16+05:30 | duplicate review snapshot |
| `/private/tmp/bender-track-u-review-r2b` | detached | `d8577ab7888b7e3342c0d55d0161af5d42c8e84d` | 2026-11-22T16:27:16+05:30 | duplicate review snapshot |
| `/private/tmp/bender-track-u-review2` | detached | `d5551b9d22dd50e7d456f02a5fe2ef4e02e246b3` | 2026-11-21T22:36:23+05:30 | review snapshot |
| `/private/tmp/janet-track-u-bac32-MX8GHHpT` | detached | `bac32bf45c77b966ed51031d011044df66578da4` | 2026-11-22T11:12:19+05:30 | evaluation snapshot |
| `/private/tmp/janet-track-u-eval-hzdrcgAt` | detached | `8ff2679b28cb09a236385046b3a7d9a0f6aa27cc` | 2026-11-23T17:38:26+05:30 | evaluation snapshot; tip is future relative to displayed wall clock, retain exact metadata |

## Dirty sibling experiment table

| sibling path | branch / HEAD | dirty evidence | verdict |
|---|---|---|---|
| `../janet-compact-capture-slowpath` | `experiment/compact-capture-slowpath` / `936307c8` | `fiber.c`, `fiber.h`, `vm.c`, plus compact-capture test/review files | **no-go pending evidence**; compact capture instrumentation is not a result |
| `../janet-compact-capture-successor` | `experiment/compact-capture-successor` / `936307c8` | same compact-capture dirty set | **no-go pending evidence**; successor is not independently validated |
| `../janet-push3-address-cache` | `experiment/push3-address-cache` / `936307c8` | `fiber.c` and push3 tests/runner/protocol; scratch protocol executed: correctness, sanitizers, and lazy gates passed; disassembly improved by 4 instructions; every timing arm was below the 10 ms threshold | **INCONCLUSIVE / HOLD**; timing signal is below resolution, not absent performance evidence |
| `../janet-wt-compile-cost-836e376e` | `agent/compile-cost-836e376e` / `9f383ed8` | clean at inspection | **unmeasured**; branch tip alone is not compile-cost evidence |
| `../janet-wt-compile-cost-instr` | detached / `836e376e` | dirty compiler/fiber/GC/state/VM plus `ci_instr.h` | **no-go pending evidence**; instrumentation is not provenance or a measurement |
| `../janet-wt-native-combined` | `agent/native-combined-263b9cd6` / `7a77ebb8` | clean | **already integrated/superseded** by combined-native history |
| `../janet-native-combined-archive` | archive checkout | no git metadata usable as a branch proof; captured-loop evidence is already represented in current master | **evidence-only**; no archive-only optimization and no non-git branch/merge proof |
| `../janet.worktrees/wt-table-field-provenance` | `ttfx-table-field-provenance` / `28ad738f` | dirty `src/core/gc.c` | **unmeasured/unsafe to promote** until provenance and GC review are rerun |

## Nested `janet/tmp` findings

The nested worktrees include the current array-growth and array-inline experiments, compiler and stream experiments, and many historical GC/proc lanes. The only clearly unmerged optimization candidate found in the relevant VM set is `/Users/pankajdoharey/Development/Projects/janet/tmp/wt-vm-inim-array-936307c8` (`agent/vm-inim-array-936307c8`, `936307c8`, dirty `src/core/vm.c` and `test/c/test-vm-in-immediate-array.c`): **JOP_IN_IMMEDIATE array read**, still unmerged. The callable-array sibling (`wt-vm-callable-array-936307c8`, dirty `vm.c` and `test/c/test-vm-callable-array.c`) is not a promotion decision by itself; callable-array work is already represented in the integrated history. Do not treat every `tmp/wt-*` directory as a live proposal: most are measurement, review, or historical snapshots.

## Classification of optimization tracks

### Already integrated or superseded

* Buffer, callable-array, and gen3 work are already integrated in the current lineage or have explicit integrated-result records; do not recover their dirty snapshots as new patches.
* Joint-PGO/native combined work is already represented in current master; `../janet-native-combined-archive` contributes captured-loop evidence only, with no archive-only optimization. It is non-git and cannot be used as a branch or merge proof.
* The phase-3 round-16 and G4 branches are **not ancestors of current master**. Their records are historical evidence, not current-lineage integration. G4 remains definitively unsafe because strict-export regresses distinct-but-equal tuple/struct incoming keys.

### Unsafe / rejected

* **G2: no-go.** Pause/RSS evidence exists, but runtime recovery remains blocked by the unresolved incremental-GC hazard: a tuple/struct can be rooted while still under construction. Until root publication and construction-state invariants are proved, timing, pause, RSS, or native evidence cannot justify promotion.
* **G4 table barrier: unsafe.** The strict-export path has a confirmed regression for distinct-but-equal tuple/struct keys. Any speedup table must remain rejected unless this equality/identity behavior is fixed and re-tested across the full export matrix.

### Unmeasured or evidence-incomplete

* **Track U U1:** the recoverable chain is `5ff7e206` (S7b typed read-only env loads) → `d8577ab7` (S7b review R2) → `54d1c01f` (U2 S1 typed raw calls, gates verified); it remains a module-level recovery candidate, actionable only after replaying exact module-level evidence and checking clean integration boundaries.
* **Track U U2:** WIP/broken NONNANBOX evidence. The `7d64472a` anomaly and follow-up chain (`c7d09869`, `43101090`, `6de167e0`, `f511eb8b`, `2e9d437a`, `2fa5159c`) narrow the broken `mode_count`/forged-environment evidence but do not validate the mode; no U2 timing exists. It is not safe to merge.
* Compact-capture, compile-cost instrumentation, and table-field provenance remain no-go/pending evidence. Push3 has scratch correctness/sanitizer/lazy passes and a four-instruction disassembly improvement, but all timing arms are below the 10 ms threshold: verdict **INCONCLUSIVE / HOLD**, not “performance absent.” Instrumentation, a dirty diff, or an archive does not substitute for reproducible before/after results, semantic regression tests, and provenance.

### Actionable next work

1. Recover U1 as a clean, isolated candidate and rerun its module-level protocol; record exact baseline, variant, semantic suite, and benchmark outputs.
2. Keep U2 quarantined until NONNANBOX builds and adversarial cases are complete and independently reviewed.
3. For JOP_IN_IMMEDIATE array read, compare the dirty patch against current VM semantics, add/retain focused tests, and run the full VM/regression gate before considering integration.
4. Treat G2 and G4 as blocked by correctness, not by missing benchmark polish.
5. For compact capture, compile-cost, and table provenance, first produce immutable evidence artifacts and clean-tree diffs; for push3, repeat with a timing protocol whose arms exceed the 10 ms resolution threshold before making a performance decision.

## Main dirty checkout versus recovered changes

The current main worktree is substantially dirty (VM, state, native registry, build files, benchmark scripts, and many new plans/evidence artifacts). That dirty state is **current main array optimization and adjacent ongoing work**, not proof that any recovered worktree candidate has landed. In particular, do not infer that the nested JOP_IN_IMMEDIATE patch, Track U, compact-capture, push3, compile instrumentation, or table provenance changes are present merely because main has related VM/native files modified. Conversely, recovered worktrees are historical or experimental snapshots and must not be described as current-main behavior without a patch-equivalence check.

## Evidence ledger and verdict rule

Evidence used: exact linked-worktree metadata and tip IDs; dirty-status inspection of named sibling experiments; branch-tip summaries; ancestry checks against current `master`; existing `docs/internals` protocols/results; scratch push3 protocol outcomes; and the recorded G2/G4/Track-U conclusions above. No benchmark was re-run for this documentation-only audit. Therefore the verdicts are conservative: integrated/superseded only where current-master representation or an explicit integration record supports it; actionable only where a bounded next experiment is identified; unmeasured where artifacts are incomplete; unsafe where a semantic counterexample or unresolved memory-safety hazard exists; and inconclusive where timing resolution prevents a performance claim.

**Bottom line:** preserve the current dirty main array optimization as a separate workstream; do not merge recovered snapshots by proximity or branch name. The only unmerged optimization candidate worth a focused VM review is JOP_IN_IMMEDIATE array read. G2 and G4 are correctness-blocked, U1 is a recovery candidate, U2 is broken evidence, and compact-capture/push3/compile/table-provenance remain evidence-gated.

# Bender delivery handoff (AI-authored)

Historical record. Branch state, commands and proposed work below apply to the recorded revisions. See the [architecture](../architecture.md) and [build guide](../building.md) for current behavior.

## Integration scope

The qualified runtime and source changes are the 117 commits from local `master` at `583b0452835d80ce46fdbf451fc611aedeccf70d` through `delivery/metal-f32` at `78c7bb13917f405eb067060a446b98e035dfaafa`. The follow-up handoff adds repository instructions and this note only. This pass does not reconcile other branches or worktrees, import their dirty files, promote experiments, or publish to a remote.

## Verified on the delivery tip

- The full native Make gate passed on macOS arm64 with `NATIVE_EXECUTORS=1 BENDER_ANE=0`, Clang, and an isolated Git export: 206 suite files and 48 example compile checks. This includes quantum dormancy (63/63), native linalg identity (74/74), and linalg autodiff (208/208). The earlier failed full run on `e9f94373f` is separate; successful replays did not erase that receipt. The final fixture-only fix waits for thread completion before testing dormancy and does not weaken the assertion.
- Current Bender output checks cover all 28 panel rows: eight stock microbenchmark bodies in VM/native AOT with a clock-free wrapper, nine Game and eleven extended performance inputs in native AOT. This is not cross-language work parity or speed evidence.
- Separate current-delivery tests passed for fixed inline8 ownership and promotion, nursery page reuse and extent verification, three nursery policy experiments, and bounded tree-root lifetime. The alternate policy root-lifetime replay was VM-only; the stock gate also included native AOT. Neither arena settings nor proof-only counters are independent performance replicates.

## Intentionally not promoted

- The parked variable-width compact-array candidate is distinct from the checked-in fixed-inline8 experiment. Its prior opt-in no-major-during-churn assertion failed; keep it parked pending separate diagnosis and qualification.
- Cached quicksort, nbody, LRU, and alternate nursery thresholds have bounded correctness or preparation evidence, not accepted performance wins. Keep their existing gates: pin equivalent work and artifacts, verify exact outputs, use an authorized quiet protocol, and independently check the raw results. Missing and inequivalent comparators are not wins. The full interpreter JIT is still deferred until the last phase.
- Existing dirty tracked files, untracked notes and local build outputs were left in the original worktree. They are not part of this delivery. Do not remove or stage them as cleanup.

## Local evidence and recovery

The working checkout retains the sealed evidence under its ignored `build/metal-delivery/` directory. These paths are local references, not artifacts replicated by Git. Verify each available packet with its `SHA256SUMS` (for example, `cd build/metal-delivery/round237-full-native && shasum -a 256 -c SHA256SUMS`):

| Evidence | Packet directory relative to `build/metal-delivery/` |
|---|---|
| Final native regression; prior failure preserved separately | `round237-full-native/`, `round234-current-full-native/` |
| Current panel output checks | `round243-game-perf-oracle/`, `round244-extended-perf-oracle/`, `round245-stock-micro-no-clock/` |
| Quicksort pair, offline receipt controls, clock calibration | `round254-quicksort-pair/`, `round255-quicksort-receipt/`, `round256-sort-clock-v3/` |
| Fixed inline8, nursery reuse and extent gates | `round257-inline8-gate/`, `round258-nursery-sweep/`, `round259-nursery-extent/` |
| Policy checks, tree collection counts and lifetime | `round260-nursery-pacing/`, `round261-natural-policy/`, `round262-tree-roots/` |
| Parked variable-width compact candidate | `round225-compact-recovery/` (source recovery), `round17-compact/` (failed opt-in status) |

The later branch/worktree audit must inventory ancestry, patch-equivalent commits, and uncommitted work independently. Record which changes were integrated, were already equivalent, were intentionally preserved, or are blocked. An agent finishing, a quiet-looking branch name, or a clean tracked status is not proof that a worktree can be removed.

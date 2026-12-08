# Compact-record footprint experiment: Stage 1 semantics only

This AI-authored comparator establishes matched graph semantics before any
memory accounting. It does not measure requested bytes, allocator footprint,
RSS, resident/committed memory, or performance. No production runtime,
collector, allocation policy, or public API changes are needed for this stage.

From the isolated worktree on macOS/Apple Clang, use default arena and external
array-cell settings (do not set GC or backend tuning overrides):

```sh
make BENDER_ANE=0 test-compact-record-footprint
```

The target links the ordinary `build/bender.o`; assertions and the runtime's
optional heap and GC verifiers are enabled. The experiment is not in `make test` and
does not boot the core language environment in its embedding process. A
separate unmeasured language smoke uses normal constructors, roots, and GC.
A small standalone check is `BENDER_LANES=0 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
build/compact-record-footprint/semantic array dag populated` (one shell line).

- DAG (CRA, Bender tuple, Bender array): live counts `1, 858, 426, 210, 6, 0`;
  nonempty weak slots `1, 4, 3, 2, 1, 0`; survivors are spaced by six *logical*
  cohorts, not by the Bender allocator's pages.
- Deep mutable cycle (CRA and Bender array; tuples not applicable): live
  counts `20000, 20000, 0`, strong multiplicity `2, 1, 0`, and a weak-only
  two-node cycle dies at the first checkpoint. The collector traverses a
  real depth of 20,000 using its normal deferred-root path.
- Empty controls run in fresh processes and mirror the checkpoint schedule.
  Each Bender full collection advances the VM visit cycle once and returns
  with the major live block count synchronized. Exact native root multiset,
  weak slots, all fields and IDs are checked against the independent integer
  BFS and nonallocating three-list census. No fibers/core environment, roots
  in observer storage, post-finalization tuple mutation, or extra GC polling.

For an optional **harness-only** sanitizer run:

```sh
make BENDER_ANE=0 test-compact-record-footprint \
  COMPACT_FOOTPRINT_CFLAGS='-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer'
```

This instruments the driver, test backend and standalone CRA, not the linked
ordinary Bender object. In particular it is not an ASan qualification of the
Bender slab arena or VM internals. The allocator-ledger implementation is not
part of Stage 1; these rows cannot support a memory-win claim.

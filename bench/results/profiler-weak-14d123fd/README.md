# PGO profiler GC root: a319ce98 (before) vs 14d123fd (after)

## The fix

**Cause.** `bender_collect_fiber_minor` (gc.c, the profile_table root) marks
`bender_vm.profile_table` in every fiber-scoped minor. Each entry's `:func`
was the first closure seen for its def. That closure's env sits on the
driver's live stack, so every actor's minor walked the driver's stack, then
the handle array, then every parked proc. The defs of all profiled functions
were walked on top of that, so each minor cost O(live fibers + profiled code).

**What changed.**
- **Entries (vm.c `bender_profile_entry`).** An entry now records its
  identity as data: `:id-source`, `:id-line` and `:id-name`, which is all
  `bender_profile_rows` reports. The closure is kept only in a weak-valued
  side table, `:funcref {:f func}`. The table no longer reaches any function,
  env, def or stack, and nothing in gc.c changes.
- **`debug/profile-stop`.** It runs one full collection, which judges weak
  entries, then copies every still-live `:funcref` back into `:func`. The
  returned table therefore looks the same as before for every live function.
- **Address reuse.** A dead def's address can be reused by a new def. An
  entry whose identity differs from the new def is then replaced. If the
  identity matches, it is the same source location and the entry is merged,
  as the rows already merge such entries.
- **Kill switch.** `BENDER_PROFILE_WEAK_FUNC=0` restores the strong `:func`.
- **Verifier fix (5f986f79).** `BENDER_GC_VERIFY` treated weak table edges
  as strong and reported weakly held young closures as "young unmarked". The
  verifier now skips weak keys and weak values, as `bender_mark_table` does.

**Soundness.**
- The profile table is still marked by every collection, and it now holds
  only its own tables, integer arrays, observed values and identity strings.
- The weak `:f` value follows the collector's existing weak-table contract:
  - a minor may quarantine the referent, but the block stays intact;
  - weak entries are judged at majors, before the quarantine drains;
  - the only readers are pointer comparison (`bender_profile_entry`) and
    copy-back after a full collection (`debug/profile-stop`).

**Alternatives tried and rejected.**
- **Skip `:func` in scoped collections when it isn't owner-owned.** Unsound:
  `suite-proc` crashed under `BENDER_GC_VERIFY=1`. A function on a
  mixed or host page can hold a def whose strings are on the owner's pages.
- **Skip only foreign-stack envs.** Sound, but each minor still costs
  O(profiled code), about 200 µs.
- **Pin the defs shared, as the code cache does.** Pinning flips whole pages
  to mixed, which changed the escape semantics of unrelated objects on those
  pages: suite-proc #30 lost its "strict proc value escaping" panic.

## Method

`run.py` reuses `bench/results/p2-f944b761/run.py`'s `run()`:
- inherited env is cleared, and arm order alternates per repetition;
- there are 3 reps, each with a load1 gate; load1 was 4.21–4.40;
- no trial was flagged, and none failed.

`prof-probe.ben` parks N procs in recv on lane 0, then sends to each. It reads
`proc/lanes-stats` GC counters (counts, not wall time), and starts or stops
the profiler itself. Times below are cm-ms-work / cm-work over the send loop.

| binary | sha256 |
|---|---|
| base a319ce98 (tmp/p2-base-a319ce98/bender) | see run.json |
| head 14d123fd (tmp/p2-head-14d123fd/bender) | see run.json |

## Results (medians of 3)

**Cost of a completion minor that does work** (each minor's time ÷ N gives
the per-send figure):

| N | profiler | before | after |
|---|---|---|---|
| 5000 | on | 804 µs (64.3 µs/send) | **33.2 µs (2.65 µs/send)** |
| 5000 | off | 0.38 µs | 0.38 µs |
| 10000 | on | 1345 µs (109 µs/send) | **33.4 µs (2.70 µs/send)** |
| 10000 | off | 0.36 µs | 0.38 µs |

With the profiler on, the cost no longer grows with live procs: ×1.00 from
5K to 10K, against ×1.67 before. The remaining ~33 µs per minor is
O(profile entries): the scoped minor still marks every entry table and its
arrays.

**lanes-comms 20000 200, same-lane:**

| | profiler on | profiler off | gap |
|---|---|---|---|
| before | 4.95M msgs/s | 5.65M msgs/s | −12% |
| after | 4.81M msgs/s | 5.56M msgs/s | −13% |

The ping-pong gap is unchanged, as expected. It has only 2 procs, so the GC
root was never its cost. The gap comes from:
- the per-call profiler hooks, `bender_profile_call` / `_return` (vm.c);
- profiling turning off the native-continuation and FFI-alias fast paths
  (vm.c `NULL != bender_vm.profile_table` guards).

Each range includes one slow first trial (about 2.2M) in both arms.

## Open

- **~33 µs per scoped minor, flat in N.** This comes from marking the entry
  tables. The arrays are old and clean after a few collections, but tables
  are never minor-skipped.
- **The −13% same-lane cost with the profiler on.** This is hook cost, not
  GC.

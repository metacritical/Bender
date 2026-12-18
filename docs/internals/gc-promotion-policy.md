# GC policy for medium-lived data: minors that reclaim (work item 1)

AI-authored note (agent-implemented change and measurements, 2026-12-08),
done at the user's direction for work item 1 of
[tree-gc-memory-phase.md](tree-gc-memory-phase.md). Branch
`perf/gc-promotion-policy`, based on master `c4e86f1c3`.

## Diagnosis

The plan's hypothesis was premature promotion: trees survive a minor, are
promoted, die, and wait for rare old-generation collections. Measurement
(`gcstats`, below, and a per-collection trace on binarytrees N=16) showed a
simpler cause:

- **Minors freed no memory at all.** A minor unlinks its dead young blocks
  into the sweep quarantine, and only a major drained it. The cap drain
  (`bender_quarantine_maybe_drain`) never had a caller. At the third major of
  binarytrees the quarantine held 8.66M dead blocks; the heap had grown to
  72,183 pages (282 MiB of slab pages plus the malloc'd array storage).
- **Majors are rare by design.** The major trigger is `gc_interval + 1024
  bytes x live blocks`. After the second major binarytrees has 402,757 live
  blocks (the stretch tree stays reachable through a stale frame slot), so the
  next major waited for 422 MB of allocation.
- Promotion was not the mechanism: binarytrees promoted 0 bytes (its minors
  are the root fiber's scoped minors, which never age pages). Raising the
  promotion age changed nothing.
- `gcsetinterval` did not help because the interval is a small addend to the
  live-block term.

Also found: the generational skip in `bender_gc_minor_skip` can never fire in
default builds (every page turns old with its promotion dirty bit, which only
the major reset clears), yet it paid a page lookup for every array a minor
marked.

## Fix

1. **`gcstats`** ([gc_stats.c](../../src/core/gc_stats.c)): per-kind collection
   counts and times, a log2 pause histogram with p50/p99/max, promoted bytes,
   a heap census and peak RSS. No switch; a few counter updates per
   collection.
2. **Minor reclamation** ([gc_minor_reclaim.c](../../src/core/gc_minor_reclaim.c)):
   before each minor-mode sweep, weak entries whose referents the sweep will
   free are cleared (the sweep's own predicate, over a registry of the VM's
   weak containers, not the fiber census); the sweep then releases dead
   blocks immediately, except abstracts, which stay quarantined until the
   major (threaded-abstract pass and finalizer timing unchanged); pages the
   releases emptied go back to the arena for the bump allocator.
3. **Promotion pacing**: once global minors have promoted more bytes than were
   live after the last major (at least `gc_interval`), the next global minor
   runs as a major.
4. **Skip check**: `bender_gc_minor_skip` returns before the page lookup unless
   an old clean page can exist (`gc_old_clean`, set only by the nursery-pages
   cursor drop, cleared by the major reset).
5. **Plain-fiber nursery trigger**: originally 256 KiB + 8 MiB + 96 bytes per
   live block (was 256 KiB + 256 bytes per block). Still proportional to the
   live set; proc fibers and the global minor keep 256. A later wave sweep
   raised the plain-fiber charge to 128 (see the follow-up below).
6. **Teardown fix** (pre-existing bug): `bender_clear_memory` now splices
   `sweep_pending` (lists parked by fibers freed in a quarantine drain); with no
   later collection those objects were never finalized or freed.

Weak tables and arrays now lose entries to unreachable objects at minors as
well as majors (allowed timing change). Return of pages to the OS was not
needed: the arena trim at majors already does it, and the peaks were made of
live dead blocks, not retained free pages.

## Results

Native AOT images (`--native --no-auto-pgo`, `BENDER_NO_PROFILE=1
BENDER_LANES=0 BENDER_ROOT_TURN_REUSE=1 BENDER_JIT=off BENDER_NUM_THREADS=1`),
median of 3 alternating runs (binarytrees and merkletrees: 5), outputs equal
to the expected files, load average 2.7-4.1 with another agent running.

| Program | Time before | Time after | Peak RSS before | Peak RSS after |
|---|---:|---:|---:|---:|
| binarytrees | 1.64 s | 1.65 s | 437.8 MiB | 109.4 MiB |
| merkletrees | 1.79 s | 1.89 s (+5.6%) | 738.0 MiB | 150.0 MiB |
| nbody | 4.96 s | 4.84 s | 5.7 | 5.8 |
| spectral-norm | 0.69 s | 0.67 s | 5.7 | 5.8 |
| fannkuch-redux | 1.19 s | 1.17 s | 5.6 | 5.7 |
| nsieve | 0.95 s | 0.95 s | 74.0 | 74.1 |
| lru | 7.45 s | 7.34 s | 23.7 | 27.6 |
| coro-prime-sieve | 0.19 s | 0.19 s | 31.1 | 31.0 |
| json-serde | 0.84 s | 0.84 s | 96.0 | 79.3 |
| sha256 | 5.05 s | 5.06 s | 32.5 | 34.3 |
| opensimplex | 0.99 s | 0.99 s | 8.0 | 8.1 |

perf.ben (8 rows plus the loops row): all within ±2.1% (mandelbrot's 0.048
vs 0.049 ms is one timer step); print_to_file -12%.

GC behavior after the change (interpreter, `gcstats`):

| Program | Majors | Global minors | Fiber minors | Pause p50 / p99 / max | Max pause before |
|---|---:|---:|---:|---|---:|
| binarytrees | 3 | 2 | 10 | 33 / 33 / 33 ms | 142 ms |
| merkletrees | 2 | 2 | 10 | 42 / 42 / 42 ms | 83 ms |
| lru | 57 | 10 | 29 | 4.1 / 8.3 / 8.3 ms | 5.8 ms |
| json-serde | 2 | 0 | 4 | 16 / 45 / 45 ms | 34 ms |

**merkletrees is 5.6% slower.** The old policy never freed about two thirds
of its garbage before the process exited; it now frees every dead node, and
the cost is `free()` of each node's separately malloc'd array storage
(`_xzm_free` rose from 23 to 66 samples). Work item 3 (inline small-array
storage) removes that cost. The RSS targets (below Java's 149/162 MiB) are met
for binarytrees and nearly for merkletrees; below 100 MiB needs either a
smaller nursery (measured: 64 bytes per block + 16 MiB gives 101/130 MiB at
+3% time) or smaller nodes (items 2 and 3).

## Follow-up: million-fiber spawn regression and the 128-byte pace

AI-run on 18 December 2026. A same-host comparison of the December 3
`6e798421f` fiber wave against current Bender reproduced the regression
(the old runtime won all five paired blocks). Narrowing by revision showed
the loss appeared at `a9779b5d7`, the commit that changed the plain-fiber
trigger from 256 bytes/block to the 96-byte pace above: in one paired run,
spawn rose from 1,141 ms to 1,636 ms and retired instructions from
13.57B to 17.92B. Scheduler toggles (`BENDER_SCHED_RUNNEXT=0`,
`BENDER_SCHED_FAIRTICK=0`, `BENDER_TIMESLICE=0`) did not explain it.

Sweeping the plain-fiber charge upward (8 MiB base retained) against the
96-byte baseline, five paired blocks each:

| Scale | Total ratio | Spawn ratio | Tree RSS vs 96 (binarytrees / merkletrees) |
|---:|---:|---:|---:|
| 112 | unreliable (1.039 in rerun, 2/5 wins) | 1.023 | +10% / +3% |
| 128 | 0.875 (5/5 wins) | 0.802 | +22% / +16% |
| 160 | 0.803 (5/5) | 0.750 | +48% / +37% |
| 192 | 0.867 (4/5) | 0.838 | +34% / +43% |
| 224 | 0.720 (5/5) | 0.637 | +54% / +63% |
| 256 | 0.840 (5/5, separate run) | 0.755 | +66% / +80% |

128 bytes/block is the lowest tested value with a reliable paired win.
It recovers most of the spawn loss (retired instructions −13% in its sweep)
while keeping tree RSS far below the 256-byte pace. The full fresh wave and
extended-panel rerun at the integrated commit are reported in
[Benchmarks](../benchmarks.md) and
[`bench/results/wave-refresh-ccdb102e0`](../../bench/results/wave-refresh-ccdb102e0/README.md).
The earlier [`wave-refresh-534d1a714`](../../bench/results/wave-refresh-534d1a714/README.md)
is the 96-byte baseline.

## Gates run

`make test`; every `test/suite-gc-*.ben` and `suite-process-heaps` under
`BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1`; all 11 extended programs at check
size under both verifiers (outputs match); `test-native-helper`,
`test-native-inline-helpers`, `test-native-strip-calls`. New
`test/suite-gc-stats.ben` covers `gcstats`, churn reclaimed without a major,
and weak entries across scoped minors (with the weak clear disabled it reports
5,997 entries aliased to reused slots).

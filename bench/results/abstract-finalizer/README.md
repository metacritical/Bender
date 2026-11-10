# Plain abstract finalizer investigation

Base: `19a1501e`; regression: `63d7ceef`; fix: `60bb1830`.
Originally tested as `08e35dff` / `80b3bd73`; parent rebased the identical
patches onto master (the only extra change was an unrelated G1c README note).
The lane-checker provenance retains the original pre-rebase fix revision.
Branch: `fix/abstract-finalizer`, worktree `tmp/wt-fin`.

## Semantics and root cause

Memory kinds are an enum, not independent bits. Every value evaluated against
13 (`0b1101`), in enum order:

```
NONE 0&13=0; STRING 1&13=1; SYMBOL 2&13=0; ARRAY 3&13=1;
TUPLE 4&13=4; TABLE 5&13=5; STRUCT 6&13=4; FIBER 7&13=5;
BUFFER 8&13=8; FUNCTION 9&13=9; ABSTRACT 10&13=8;
FUNCENV 11&13=9; FUNCDEF 12&13=12; THREADED_ABSTRACT 13&13=13;
TABLE_WEAKK 14&13=12; TABLE_WEAKV 15&13=13;
TABLE_WEAKKV 16&13=0; ARRAY_WEAK 17&13=1.
```

Only 13 should pass; every nonzero result except 13's own row is a false
positive. In the sweep switch these checks are inside the ABSTRACT case, so
other false-positive kinds do not actually run the abstract hooks there.

`bender_gcalloc(NONE, ...)` assigns the flags (with a possible isolated bit),
then `bender_gc_settype` **ORs** the low-byte type. Plain abstract construction
therefore produces exactly kind 10, not 13. Nonetheless `10 & 13 == 8` enters
both guards. The first does `table_put(key, nil)`, which calls table_remove:
plain abstracts were never registered, so this does not grow the registry.
The second increments `teardown_started` and skips BOTH gcperthread and gc
unless the increment returns 1. This is the harmful wrong path. Tombstoning
protects raw registry walks from freed headers; it is not the single-shot
teardown mechanism. Real threaded headers retain their atomic guard and
home-routing behavior after the fix.

The abstract.c guards are an optional ASan debug trace (`ph`, line 329) and
threaded home-routing in decref_maybe_free (`head`, line 347). gc.c lines 1016
and 1027 are the tombstone and atomic finalizer guards. All four now use
`(flags & BENDER_MEM_TYPEBITS) == BENDER_MEMORY_THREADED_ABSTRACT`.
Repo-wide `& BENDER_MEMORY_` and flags/type comparisons found no other defect.

### Initialization guarantees

- Recycled individual slab slots: explicitly memset to zero in slab pop.
- Fresh anonymous arena mapping: initially zero by OS contract; bump allocation
  does not itself initialize the abstract header's threaded control fields.
- Reused arena pages, including after macOS MADV_FREE_REUSABLE/untrim: bump
  does not zero slot bodies; old contents may remain. Not guaranteed zero.
- Fallback posix_memalign slab-page bump: uninitialized, not guaranteed zero.
- malloc-large (>512 bytes): uninitialized, not guaranteed zero.

Production supervisors are **plain** `bender_channel_make(8)` channels
(proc.c:3372), 192-byte payload + 64-byte header = 256-byte slab slots.
A standalone instrumented 400K workload (not shipping code) counted worker
plain-channel births: 3,251 recycled-slot births, zero dirty guards; 396,754
arena-bump births, **184,215 dirty guards**; no fallback or malloc-large births.
This demonstrates the actual production-reachable uninitialized field, not
merely synthetic poisoning. Dirty births are not a finalizer-skip count, and
instrumentation changes scheduling. Raw `probe-init.stderr` preserves counts.

## Failing first and fixed regression

`test/c/test-abstract-finalizers.c` uses internal state/gc headers and the real
channel finalizer hooks. It creates 2,000 plain abstracts, alternating slab and
malloc-large storage, seeds the irrelevant threaded guard to 7, and collects.
On HEAD: gc=0, gcperthread=0, expected 2,000; assertion abort, exit 134.
HEAD genuine threaded channels and threaded shutdown each pass 2,000/2,000.
After fix: plain/slab+large, plain channels, threaded channels and shutdown
channels each run both hooks exactly once per object; repeated collections,
event-loop turns and deinit do not double-finalize. All six plain/threaded/
shutdown × arena 0/1 invocations exit 0.

## 400K short-lived proc leak measurement

Same standalone untimed allocator tracker and unchanged
`bench/results/g1c-lane-pages/residual400k.ben`; arena=1, NO_PROFILE=1.
The tracker wraps requested allocations and aggregates all lanes.

| ev.c:353 queue resize | live allocations | requested live bytes | births |
|---|---:|---:|---:|
| historical G1c report | 352,869 | 11,313,440 | 400,021 |
| reproduced before | 349,892 | 11,218,176 | 400,021 |
| after | **6** | **24,896** | 400,022 |

**349,886 fewer retained allocations and 11,193,280 fewer retained bytes.**
The mass of unfreed 32-byte supervisor payload queues is gone. This closes
this demonstrated scalable leak; it is not a claim of zero runtime retention.

A separate pointer-owner probe still found exactly six blocks (capacity varies
with scheduling): main runqueue 96 B; worker runqueue 18,384 B; worker control
channel reader queue 128 B; shared gc-done reader queue 128 B; shared lane
control-channel items 6,128 B; final collect-near proc's completion payload
32 B, allocated immediately after its snapshot returns. All have live owners.
Raw `probe-final2.stderr` matches QLIVE pointers to QOWNER/RUNQ/QRESIZE records.
The live-owner probe's 6 blocks total 24,896 B in that run as well. There are
**two** reader buffers, two runqueues, an item buffer and a completion payload.
After-deinit diagnostic still sees six blocks (24,832 B); existing shutdown
retention/tracker limitations are not resolved by this patch. No zero-shutdown
allocation claim is made.

Tracker footprint is not valid performance evidence. Separate tracker-free
residual-probe runs (same workload, ordinary -O2 -g amalgam) produced:

| arm | baseline MiB | peak MiB | after MiB | after/base |
|---|---:|---:|---:|---:|
| before | 4.6 | 29.5 | 18.1 | 3.976 |
| after | 4.6 | 18.5 | 7.3 | 1.593 |

Single runs on a busy host, not benchmark medians: clean-host churn measurement
is still required. G1c-2 mailbox/directory conversion should remain deferred
pending that remeasurement, not be justified by now-fixed queue leakage.

## Reproduce

```
make -j8
cc -O2 -g -Isrc/include -Isrc/conf test/c/probe-g1c-allocsites.c \
  -lm -lpthread -ldl -o tmp/probe
BENDER_GC_ARENA=1 BENDER_NO_PROFILE=1 tmp/probe \
  bench/results/g1c-lane-pages/residual400k.ben
```

Before binary was built before the comparison fix. For tracker-free footprint,
use `test/c/probe-g1c-residual.c` with the same command/options/workload.
For birth/owner tracing copy the generated amalgam to
`tmp/fin/instrumented-amalgam.c`, apply the included standalone instrumentation
patch there, and copy the preserved probe-init.c / probe-final.c into tmp/fin
(their relative includes expect that location), then compile identically.
The probes/patch are archival evidence only, never built by make. No production
birth instrumentation was added.

## Verification

- `make`: exit 0 before and after.
- Affected 26 suites (ev/ev2/proc/mailbox/tasklet/chan/p2-mailbox/lane and related)
  × BENDER_LANES unset/0/2: **78/78 passed**, checked exits.
- `make test`, isolated absolute XDG_CACHE_HOME under tmp/fin/full-xdg, clean
  BENDER/JANET environment: exit 0; 135 suite files and 47 example files invoked;
  129 printed suite summaries total **8,612 passed / 0 skipped** assertions.
  Initial attempt with NO_PROFILE=1 failed the expected auto-PGO-dump test;
  corrected clean rerun passed, not hidden.
- All 15 GC suites × arena 0/1 with BENDER_GC_VERIFY=1: **30/30 passed**.
- tools/asan-arena.sh: 14 channel/proc/ev suites × arena off/on:
  **28/28 passed**, no AddressSanitizer errors, exit 0.
- Supplemental C gates: stale-stamp, trace-cache, scratch-buffers and threaded
  raw-mark claim passed. Native-counter major-pressure/budget/proc-minor
  fixtures initially failed against a non-native archive (ABI mismatch);
  rebuilt standalone native amalgam with DBENDER_NATIVE_EXECUTORS, all 3 pass.
- `python3 tools/check-lanes.py --output tmp/fin-lanes-20261011`: exit 0,
  **552/552 passed** (184 per unset/0/2 mode), no timeouts or failures.
  Includes all 135 suite files, 47 examples, lane-stop-straggler and implicit
  exit per mode. Raw per-case exits and provenance are archived alongside.
- Final `make -j8` after the parent integration rebase: exit 0; production
  source/tests/tools/Makefile compare byte-for-byte with the tested fix.

Defence in depth (proposal, not implemented): explicitly initialize the
threaded-only control fields on every abstract birth, a few stores per object
that would make garbage-dependent finalizer suppression impossible even if a
future discriminator regresses; keep the corrected type checks regardless.

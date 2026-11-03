# Routed spawn profile (bbe0563d)

Sampled with /usr/bin/sample during the spawn phase at 500K, default -O2 build,
11 lanes, BENDER_NO_PROFILE=1. Instrumented builds used only for the timing
splits and were fully reverted; working tree is clean at bbe0563d.

## Attribution at 200K (instrumented, reverted)

| measurement | batch=1 | batch=16 |
|---|---|---|
| spawn_ms total | 1429 | 625 |
| closure marshal | 245 (17%) | 227 (36%) |
| periodic poll (impl) | 640 (45%) | 158 (25%) |
| deadline expiry inside poll | 2 | 0.5 |
| capture scan | 4 | 4 |

Marshal is NOT dominant. Raw sample leaves at 500K: kevent dominates because
lanes park; among active work GC marking and bender_dict_find lead, and the
producer thread spends its samples in cfun_proc_spawn.

## Two rejected hypotheses

1. Reduce poll frequency (BENDER_SPAWN_POLL 16/64/256 vs legacy).
   Result: consistently SLOWER, not faster.
   - 200K batch1: legacy 1417/1749 ms vs poll256 1509/1828 ms
   - 500K batch1: legacy 4423-4453 ms vs poll256 4596-4876 ms
   The drain is required work, not wasted syscall time. Reverted.

2. Enable larger batches (BENDER_SPAWN_FLUSH_INTERVAL).
   36-run rotated sweep, no reliable gain; 1M medians 7743/7885/7902/7764 ms
   for baseline/16/32/64 under heavy swap. Reverted earlier.

## Dominant structural finding: the workload is single-lane

Chained closures capture the previous PID, so bender_proc_find_pid_lane pins
every child to the captured PID's lane. Measured directly with a 5000-link
chain: lane distribution = @{1 5000}. Every spawn lands on lane 1.

Corroboration: spawn time is flat in lane count.
- 200K batch1: 1 lane 1480 ms, 4 lanes 1430 ms, 11 lanes 1432 ms
- 200K batch16: 1 lane 602 ms, 4 lanes 701 ms, 11 lanes 733 ms

So extra lanes cannot help this benchmark: one dispatcher serialises all N
spawns, and its serials table grows to N entries and is never pruned
(measured serials_len = 50000/100000/150000/200000 on lane 1 at 200K).

The affinity is deliberate (documented dependency-aware placement for message
locality), so changing it is a semantics decision, not a micro-optimisation.
Erlang's spawn/1 has no such affinity and distributes across schedulers.

## Conclusion

The ~4x gap versus Erlang on this chain is not marshal cost and not poll
frequency. It is single-lane placement: one scheduled reducer performs all
construction, dispatch, delivery and registry insertion for the whole chain.
## Third rejected hypothesis: remove the serials table

Guarded the per-spawn `(put serials serial p)` behind a diagnostic env var.
Removing it SEGFAULTS (exit 139) even at 200K: the table is not redundant
bookkeeping, it is the lane's delivery path, so entries cannot simply be
dropped. A prunable design would need proc completion to unregister and would
have to keep pending sends resolvable across the window. Reverted.

No runtime change was retained from this profile.

## What would actually be worth trying

1. Distribution: decide whether chained closures should stay pinned to the
   captured PID's lane (current, message-local) or spread. This is a semantics
   question and would change the benchmark's meaning, so it needs an explicit
   decision, not a micro-optimisation.
2. Per-spawn bookkeeping on the single lane, if distribution stays: profile the
   dispatcher's `handle-spawn` path (`proc/spawn` + `put`) rather than the
   producer side, and consider a bounded/prunable registry that preserves
   delivery for live procs only.

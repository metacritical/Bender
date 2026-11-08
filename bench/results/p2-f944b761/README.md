# P2 vs pre-P2 baseline (f944b761 vs 7a5a7f84)

## Method

`run.py` (this directory). It follows bench/results/pid-directory-7746a1fd/run.py:
- inherited `BENDER_*`/`JANET_*` are cleared;
- `BENDER_NO_PROFILE=1` except in the profiler arms;
- every trial is a fresh process, run strictly one after another, with no
  build running;
- arm order alternates per repetition;
- load1 is read before every trial: above 6 it waits up to 5 min, then runs
  anyway and flags the trial;
- flagged trials are kept but left out of the medians, and failures are kept
  with their logs.

The wave runs use `BENDER_LANES=11`. Results are in `trials.jsonl` (one line
per trial, metrics parsed) and `logs/`, with `summary.txt`/`summary.json` from
`summarize.py`. Load1 ranged 2.9–5.1. **No trial was flagged.**

| arm | binary | sha256 (prefix) |
|---|---|---|
| base | 7a5a7f84, tmp/p2-base/bender | 954ce4f9561d493c |
| p2 | f944b761 (= df7e82a2 plus the GC mark-order fix), tmp/p2-head-f944b761/bender | 10ca0603bbe78a6b |
| p2-nodrain | f944b761 without the `bender_loop1_poll_now()` in the spawn-loop tick (proc.c `bender_proc_spawn_routed`) | f0ecd1ad2fa6c7cb |

Every cell below is a median of 3 with its [range]; times are in ms.

## Wave (`bench/cross-runtime/wave.ben`)

| N | phase | base | P2 | Δ |
|---|---|---|---|---|
| 100K | spawn | 645 [638..674] | 558 [546..578] | −13% |
| 100K | wave | 68 [65..69] | 48 [47..50] | −29% |
| 100K | total | 714 | 605 | −15% |
| 500K | spawn | 3293 [3215..3466] | 2975 [2896..3095] | −10% |
| 500K | wave | 571 [384..638] | 472 [345..662] | −17% |
| 500K | total | 3931 | 3367 | −14% |
| 1M | spawn | 6432 [6365..6970] | 5099 [5072..5277] | −21% |
| 1M | wave | 1347 [964..1589] | 920 [585..1144] | −32% |
| 1M | total | 7779 | 6197 | −20% |

## Wave-fenced (`wave-fenced.ben`), no spawn batching

| N | phase | base | P2 | Δ |
|---|---|---|---|---|
| 100K | submit | 652 | 570 | −13% |
| 100K | ready wave | 66.0 [65.5..113] | 55.2 [46.4..56.5] | −16% |
| 100K | total | 719 | 621 | −14% |
| 500K | submit | 3314 | 3077 | −7% |
| 500K | ready wave | 698 [631..923] | 314 [291..316] | −55% |
| 500K | total | 4140 | 3393 | −18% |
| 1M | submit | 6504 | 5166 | −21% |
| 1M | ready wave | 1413 [1354..1540] | 1028 [614..1126] | −27% |
| 1M | total | 7857 | 6195 | −21% |

Per hop after construction (ready wave / N), P2: 0.55 µs at 100K, 0.63 µs at
500K and 1.03 µs at 1M; the baseline is 1.41 µs at 1M. **The P2 gate (≤ 0.6
µs/hop) is met only at 100K.**

### Wave-fenced with `BENDER_SPAWN_BATCH=16`

- **Baseline:** exit −11 (SIGSEGV) in **9/9** trials at every size. This is
  the GC bug in the "Fenced SIGSEGV" section below.
- **P2:** 9/9 clean. Medians: 100K total 414; 500K total 2216; 1M submit
  3116, ready wave 1184, total 4355.

## Messaging

| bench | metric | base | P2 | Δ |
|---|---|---|---|---|
| `lanes-comms.ben 200000 2000` | same-lane msgs/s | 4.40M [4.35..4.42] | 5.68M [5.57..5.74] | +29% |
| | "cross-lane" msgs/s (see note 1) | 4.25M | 5.47M | +29% |
| | fan-out msgs/s, 2000 actors (see note 2) | 132K [105..142] | 31.0K [30.8..31.2] | **−77%** |
| `lanes-hop.ben 100000` | same-lane µs/hop | 0.218 | 0.172 | −21% |
| | cross-lane µs/hop | 4.94 | 2.94 | −40% |
| | cross/same ratio | 22.6 | 17.0 | gate ≤ 2: **not met** |

1. lanes-comms' "cross-lane" shape runs at same-lane speed in both arms, so
   it is not really cross-lane. Use lanes-hop for cross-lane latency.
2. The fan-out regression is consistent across all 3 reps (the 8a993c4b
   partial run showed 29.7K). It is **not investigated**: it is an open item.

## Memory

| bench | base | P2 |
|---|---|---|
| 1M density (`test/lanes-1m-regression.ben`, 4 lanes), max RSS | 2.17 GB | 1.91 GB (−12%) |
| 1M density, wall | 16.9 s | 5.59 s (−67%) |
| 1M density, clean exit | 3/3 | 3/3 |
| rss-flat max RSS, 100K | 37.0 MB | 24.5 MB |
| rss-flat max RSS, 200K | 40.2 MB | 24.5 MB |
| rss-flat max RSS, 400K | 37.5 MB | 24.4 MB |

rss-flat is flat in both arms. At 8a993c4b, before df7e82a2, P2 peaked at 220,
418 and 820 MB (see "df7e82a2" below).

## Attribution probes (1M, 2 reps per arm)

`wave-phase-probe.ben` (this directory) is wave.ben plus `proc/lanes-stats`
snapshots at t1 and at the end. Its `drained` mode waits until routed-in ==
procs-spawned before starting the wave.

| | base | P2 |
|---|---|---|
| construction backlog at t1 (routed-in − procs-spawned) | 0 | 0 |
| plain: spawn / wave | 6355 / 1256 | 5126 / 1050 |
| drained: spawn / drain / wave | 6456 / 0 / 1362 | 5091 / 0 / 964 |
| wave phase: completion minors | 1M | 1M |
| wave phase: cm "work" ms | 237–240 | 14.6–16.9 |
| wave phase: majors | 0 | 0 |
| wave phase: handoffs | 0 | 1M |
| spawn phase: worker majors | 4, 489–519 ms | 4, 583–598 ms |
| spawn phase: dispatcher scoped minors | 8, 1152–1222 ms | 0 |
| `wave-stall-probe.ben`: spawn / wave | 6361 / 1321 | 5152 / 756 |

## Drain (1M wave, P2 with vs without the spawn-loop poll)

| phase | with drain | without | Δ |
|---|---|---|---|
| spawn | 5071 [5058..5073] | 3136 [3109..3182] | −38% |
| wave | 1152 | 1321 | within range |
| total | 6223 | 4457 | −28% |

This is measured only. The drain is kept because it paces the spawner behind
the lanes' DEFINE acks (proc.c comment at the poll). Removing it is a
separate change.

## PGO type profiler (P2 binary, on = default vs `BENDER_NO_PROFILE=1`)

| bench | on | off |
|---|---|---|
| lanes-comms 20000 200, same-lane msgs/s | 4.84M | 5.40M (profiler costs −10%) |
| wave 100K total | 630 | 616 (profiler costs +2%) |

These shapes have **few live young-referencing fibers**, so they don't show
the large cost. The large cost scales with live procs.

`prof-probe.ben` (in this directory) parks N procs in recv on lane 0 and then
sends one message to each. It reads lanes-stats GC counters; it is not a
wall-clock run.

| N | profiler | minors with work | time in those minors | per minor | per send |
|---|---|---|---|---|---|
| 5000 | off | 407 | 0.16 ms | ≈ 0.4 µs | — |
| 5000 | on | 399 | 339 ms | ≈ 850 µs | ≈ 68 µs |
| 10000 | on | 794 | 1165 ms | ≈ 1.47 ms | ≈ 116 µs |

Cause, at gc.c:3218-3220:
- `bender_collect_fiber_minor` marks `bender_vm.profile_table` as a root of
  every fiber-scoped minor.
- Each entry's `:func` (vm.c:1136, `bender_profile_entry`) is the first
  closure seen for that def.
- That closure's env is often still on the driver's live stack. Marking goes
  `bender_mark_funcenv` gc.c:450 → `bender_mark_fiber` of the driver → its
  frames (gc.c:692-708) → the array of proc handles → `bender_procat_mark`
  (proc.c:3110-3113) → every parked proc's fiber.

So each minor is O(live fibers), and that undoes the narrow-scope fix
documented at gc.c:3183-3195. The per-call profiler hooks (vm.c:1265,
1497-1617) are O(1).

Possible fixes:
- don't root the table in scoped minors (barrier/xfb for its young stores, or
  owner-0 entries);
- or don't hold the closure: pin the def, or mark `:func` shallowly.

## Findings

### Fenced SIGSEGV (baseline)

This bug predates P2. Triggering it needs `BENDER_SPAWN_BATCH>1`; without
batching the baseline passes (as shown above). The cause is a GC mark-order
use-after-free in `bender_collect_fiber_minor`:

1. `bender_ev_mark_shallow` stamped every queued fiber with the epoch mark
   *before* `bender_xfb_mark_owned`.
2. `bender_mark_fiber` stops at a stamped fiber. So the path from the lane
   registry (reached only through the owner's xfb bucket) to the proc and its
   fiber never walked that fiber's frames.
3. The Bender dispatcher's `:spawn-batch` unmarshals each entry's closure on
   the dispatcher's own heap. When its nursery filled mid-batch, the closures
   of still-queued procs were swept into quarantine.
4. Once the quarantine slots were reused, a later minor that marked the
   registry read garbage: SEGV in `bender_mark_function`, sometimes SIGBUS or a
   hang. It shows up from N ≈ 2000. Below that the quarantine keeps the freed
   memory intact.

**P2 hid the bug; it did not fix it.**
- df7e82a2 with `BENDER_P2_INBOX=0` (the Bender dispatcher) crashed the same
  way.
- In the default path the C inbox decodes with no fiber running, so the
  entries are owner-0 and are never swept.

Fixed in f944b761: the shallow mark now runs as the last marking step. Its
test is test/suite-gc-shallow-mark-order.ben (74c4ac52), which fails 4/6
before the fix.

### Fan-in abort (baseline)

`fanin-40k.ben 40000 local` with `BENDER_LANES=2` sends 40K routed senders to
one collector on lane 0.

| binary | exit | output |
|---|---|---|
| baseline | 134 | `bender abort at src/core/ev.c:3582: failed to write event to self-pipe` |
| P2 | 0 | pipe-writes=0, event-posts=1152 (in-memory event queue) |

### Wave-phase slowdown at 8a993c4b (2.4–2.5 s vs about 1.2–1.5 s)

This is not a runnext or C-inbox hop cost. The 8a993c4b C inbox never ran
maybe_collect's global checks. So the workers ran **0 majors during
construction**, and then one deferred major of **1917 ms** landed in the wave
phase on the chain's lane (probe on tmp/p2-bin: wave 2589 ms, `majors=1
major_ms=1917`; log `logs/phase-attrib-p2-bin.stderr`).

df7e82a2 fixed it. The 4 majors (582 ms) now run during construction, and the
wave drops to 631 ms in the same probe. That is also why P2's spawn phase grew
from about 4.5 s to about 5.1 s.

The construction backlog at t1 is 0 in both arms, so the wave is not absorbing
construction.

### Cross-lane hop

The cross-lane hop is 2.94 µs, against 0.17 µs same-lane, because both lanes
sleep in the poller between hops. This is P4's "spin-before-park" item.

### Broadcast wake

`bender_ev_mark_shallow` walks the whole run queue in every completion minor.
So a broadcast wake that queues N procs costs O(N²). The C inbox's `:stop`
wakes in chunks of 256 (`BENDER_INBOX_STOP_CHUNK`) as a workaround.

## Open

- **Hop gates not met.** 1.03 µs/hop at 1M after construction (gate 0.6), and
  a cross/same ratio of 17 (gate 2).
- **lanes-comms fan-out −77%.** Not investigated.
- The profiler's scoped-minor root (above).

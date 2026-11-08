# lanes-comms fan-out regression: C-inbox lost wakeup (fixed in 2bc93208)

An addendum to [p2-f944b761](../p2-f944b761/README.md), which listed
"lanes-comms fan-out −77% (132K → 31K msgs/s)" as an open item.

## Bisect

`fanout.ben` (this directory) is lanes-comms section 3 on its own, repeated:
2000 routed senders each send one message to a spawn-local collector on the
main VM. Each row is 7 inner reps at HEAD a319ce98 with one P2 kill switch
set (`=0`).

| arm | msgs/s |
|---|---|
| pre-P2 7a5a7f84 | 102–131K |
| P2 (all switches on) | 27–31K |
| `BENDER_P2_WAKE=0` | 25–29K |
| **`BENDER_P2_INBOX=0`** | **105–144K** |
| `BENDER_P2_MAILBOX=0` | 26–31K |
| `BENDER_SCHED_RUNNEXT=0` | 25–29K |
| `BENDER_P2_RECVFAST=0` | 24–31K |
| `BENDER_P2_PARKROOT=0` | 24–28K |

Only the C inbox matters, so no commit bisect was needed: the inbox step is
3de78dca.

## Root cause

- **Constant tail.** Delivery adds about 50 ms whatever the size: 2000 and
  20000 actors both showed a 51 ms tail.
- **Latency histogram.** Each sender sent `(os/clock)` and the collector
  measured the gap. 1990 messages took 0 ms; **10 took 51 ms**, in every rep.
  51 ms is the main VM's root-fiber poll bound (ev.c, `ts_delta(now, 0.05)`).
- **The main VM slept on a non-empty ctl.** Instrumented run:
  - a drain on lane 0 ended with `drained 12, 3 left`;
  - every later notify to main read `prev=1`, i.e. drain_signal was already
    set, so no wakeup was posted;
  - then `main slept 51.0 ms may_block=1 status=0`.
  An experiment that made the notify always post removed the tail entirely:
  110–119K msgs/s, all latencies 0 ms.
- **The mechanism.** The inbox coalesces wakeups:
  1. a push posts an event only when the ctl's `drain_signal` flips 0 → 1;
  2. the drain clears the flag when it starts.

  Any poll can consume that event. That includes `bender_loop1_poll_now`
  inside a running task, such as the spawn loop's every-4/16 poll on the
  main VM, which cannot drain while a fiber is running. That poll leaves the
  flag at 1 with no event pending. Every later push then stays silent, and
  the VM sleeps on a non-empty ctl until an unrelated wakeup.

## Fix

- **53719406 test(lanes):** `test/suite-p2-inbox-wakeup.ben`. Five fan-out
  rounds; it fails when more than 2 rounds have a worst send→recv latency of
  40 ms or more. Before the fix: 51.1 ms in all 5 rounds.
- **27a5b13a fix(lanes):** a drain that empties the ctl clears the flag and
  checks once more, and `bender_loop1` drains again right before a wait that
  may block.
- **e89ccf17 fix(lanes):** 27a5b13a skipped the poll whenever the run queue
  was non-empty. That hung suite-ev/ev2 after an auto-suspend break, which
  must still poll. The poll is now skipped only when this drain queued work.
- **2bc93208 perf(lanes):** e89ccf17's extra checks cost cross-lane hop
  latency, 2.97 → 3.61 µs (the first run, kept in `first-run-e89ccf17/`).
  - The pre-sleep drain now runs only while a slot's flag is still set
    (`bender_proc_inbox_pending`, one atomic load per slot).
  - The drain-end recheck is dropped, because the pre-sleep check alone
    restores the invariant: after a drain the flag is 0 and the ctl is
    empty, so any later push flips the flag and posts a wakeup the wait will
    see.
  - Kill switch: `BENDER_P2_INBOX_RECHECK=0`.

## Results

`run.py` reuses p2-f944b761's `run()`: inherited env cleared,
`BENDER_NO_PROFILE=1`, load gate, failures kept. The three arms are pre-P2
7a5a7f84, a319ce98 (before) and 2bc93208 (after), with arm order rotating
over 3 reps. Load1 ranged 5.1–10.9; one trial was flagged (comms-base-r2).
`ab.py` is a focused 5-rep A/B of hop and 1M wave, run afterwards at load
4.9–5.9 with nothing flagged. All values are medians.

| bench | pre-P2 | before | after | gate |
|---|---|---|---|---|
| fanout.ben 2000, msgs/s (15 inner reps) | 117.9K | 30.0K | **121.2K** | ≥ baseline: met |
| fanout.ben 20000, msgs/s | 91.8K | 95.9K | **131.7K** | |
| lanes-comms fan-out, msgs/s | 113.0K | 29.2K | **115.5K** | ≥ baseline: met |
| lanes-comms same-lane, msgs/s | 4.14M | 5.12M | 5.13M | no regression |
| hop same / cross, µs (ab.py) | — | 0.173 / 2.995 | 0.175 / 3.044 | no regression (+1.6%, ranges overlap) |
| wave 1M, wave / total ms (ab.py) | — | 1216 / 6511 | 884 / 6182 | no regression |
| wave-fenced 1M, ready wave / total ms | — | 1133 / 6449 | 1261 / 6820 | within range (high-load run) |
| 1M density, max RSS | — | 1907 MB | 1759 MB | no regression; 3/3 clean exits in both |

The p2-f944b761 run measured the fan-out baseline at 132K. In this run, under
higher load, the same 7a5a7f84 binary gave 113–118K, and P2 now matches it.

## Open: density shutdown is bimodal (pre-existing)

`test/lanes-1m-regression.ben` wall time is either about 6 s or about 60 s,
in both arms:
- before: 6.14 / 6.48 / 67.46 s;
- after: 5.94 / 63.87 / 90.37 s;
- the f944b761 binary, rerun today, gave 57–59 s, against 5.6 s three times
  this morning.

The density phase itself ends at about 5.4 s. The rest is shutdown with about
4 cores busy (205 s user time), and a fresh `XDG_CACHE_HOME` doesn't change
it. This is not related to these fixes. Suspects:
- the worker `:stop` wake of 1M parked procs in chunks of 256 (each chunk's
  completion minors walk the whole run queue, O(N²));
- the lanes-stop join grace.

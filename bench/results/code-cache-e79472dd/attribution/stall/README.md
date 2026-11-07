# The ~800 ms spawn stall is the lane dispatcher's scoped minor

Follow-up to [../README.md](../README.md), reading item 4. In every 1M probe
run, one ~800 ms stall in the spawn phase had no major, global minor or
completion minor behind it:
* CC-on: in the 500–700K step;
* CC-off: in the 300–400K step.

The P0 probe could not attribute it. This run adds the scoped-collection
probes (`proc/lanes-stats` `:scoped-minors*`, `:proc-collects`,
`:*-max-ms`) and snapshots every 20K spawns.

**Answer.** The stall is **one allocation-driven scoped minor of a non-proc
fiber on the hot worker lane**: the lane dispatcher, the only non-proc fiber
running there.
* **CC-on:** 933.6 ms in the 540–560K step. The step took 1017 ms against
  about 100 ms for a normal step.
* **CC-off:** 618.5 ms in the 440–460K step. The step took 709 ms against
  about 113 ms.

These are the largest of the dispatcher's 8 scoped minors per run, and each
one costs several times the previous:

| arm | dispatcher scoped minors in the spawn phase: step → ms | total |
|---|---|---|
| CC-on | ≤20K: 4 minors, 10.0 ms; 40K: 25.0; 80K: 73.4; 200K: 270.3; **560K: 933.6** | 8 minors, 1312.3 ms |
| CC-off | ≤20K: 4 minors, 7.3 ms; 40K: 20.7; 80K: 69.2; 180K: 211.2; **460K: 618.5** | 8 minors, 926.9 ms |

Other collections in the same runs:
* **Workers:** no scoped minors of proc fibers (`w_sm` = 0), no strict process
  collects, no global minors.
* **Main VM:** 140–141 scoped minors of the root fiber, 51.7–57.9 ms in total,
  each under 0.8 ms.
* **Lane majors in this CC-on run:**
  * 10.9 ms at 20K;
  * 68.6 ms at 60K;
  * 364.2 ms at 220K;
  * **2040.6 ms at 940–960K** — the 5th major from ../README.md.
* **Lane majors in the CC-off run:** 9.9, 81.0 and 476.0 ms, with the last at
  260K.

### Why each dispatcher minor is larger (from the code, not measured)

A scoped fiber minor marks what the collecting fiber reaches.
* The dispatcher reaches the lane's registry of every live proc it built: the
  `serials` table in the boot.ben dispatcher, plus `bender_lane_local`.
* Its next trigger is `gc_minor_threshold + gc_minor_blocks * 256`
  (vm.c:357-361), proportional to what the previous minor found.

So each dispatcher minor walks the whole live chain built so far, and the gap
between minors grows with it. This is the "dispatcher `serials` fan-out is
breadth" item in gmp-scheduler-design.md section 14. P2 removes it: a C-level
dispatcher with no Bender `serials` table.

Why the stall comes later and is larger under CC-on: CC-on allocates less per
spawn on the lane (no unmarshalled funcdef copy per proc). The dispatcher's
nursery therefore reaches the scaled trigger after more spawns, when the live
set it walks is larger: 560K procs vs 460K.

## Files

* [wave-stall-probe.ben](wave-stall-probe.ben):
  [../wave-probe.ben](../wave-probe.ben) with the scoped fields and a 20K
  step.
* [analyze.py](analyze.py): per-step deltas by collection kind
  (`python3 analyze.py CC-on.stderr`).
* `CC-on.stderr`, `CC-off.stderr`: raw snapshots. `*.load` holds load1 before
  the run (2.45 and 2.30, not flagged).
* [binary.sha256](binary.sha256): binary hash and the HEAD it was built on.
  That HEAD plus the uncommitted probe (committed next as
  `feat(lanes): scoped and dispatcher minor probes`).

Method: one run per arm, n = 1,000,000, `BENDER_LANES=11`,
`BENDER_NO_PROFILE=1`, batch 1, inherited BENDER_*/JANET_* cleared, run
sequentially. CC-off = `BENDER_CODE_CACHE=0`. Timings: CC-on spawn 8750 ms /
wave 616 ms; CC-off 7064 / 1526 ms. These are probe runs, not benchmark
samples.

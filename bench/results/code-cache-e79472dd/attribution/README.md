# 1M code-cache spawn attribution (CC-on vs CC-off)

Question from [../README.md](../README.md): at 1M on `wave.ben`
(`BENDER_LANES=11`, batch 1), CC-on had a **slower and noisier spawn phase**
(9289 ms median, 8454–11310) than CC-off (7546 ms) but a wave phase about half
as long (771 vs 1510 ms). Possible causes: (a) CC-on moves construction work into
the wave phase (a larger lane backlog at the end of spawn), (b) CC-on adds GC
work, or (c) it costs more on the producer side.

**Answer (numbers below):** the cause is (b), and the GC work runs on the lane,
not on the producer.

* **No shift into the wave (rules out a).** At the end of spawn the backlog was
  **0 in 3/3 CC-on runs**: `routed-in` = `procs-spawned` = 1,000,001 and
  `inbox` = 0. CC-off was 0, 611 and 0.
* **Extra lane major (b).** In every CC-on run the hot worker lane took a
  **5th major collection between 900K and 1M spawns, costing 1.82–1.94 s**:
  `w_major_ms` went from 439 to 2340, 440 to 2384, and 412 to 2235. That 100K
  step took 2307–2433 ms; the other steps took about 500 ms.
  * CC-off did **4 majors in total (638–689 ms)** and none after 300K.
  * The producer parked on the full lane ctl during that step: `spawn-parked`
    went 10→17, 11→27 and 13→15.
* **Producer side is cheaper with CC-on (rules out c).**
  * Steady-state 100K steps take about 500 ms with CC-on and about 570 ms with
    CC-off.
  * The main VM does 39 majors (74–77 ms) with CC-on and 53 majors (81–86 ms)
    with CC-off.
  * Main-VM global minors take under 1 ms in both arms.
* **The wave gain is completion-minor work.** The lane's completion minors
  total **64–68 ms with CC-on and 267–648 ms with CC-off**. The minor counts
  are the same in both arms (about 923K find nothing, about 77K do work); only
  the time per minor differs.

## Binary, workloads, method

* Binary: `tmp/attr-98569d95/bender`, a `make -j12` build at 98569d95 (P0.3
  occupancy stats) with BENDER*/JANET* cleared. Its sha256 is in
  [run.json](run.json). Code-cache behaviour is unchanged from e79472dd.
* Arms: CC-on (default) and CC-off (`BENDER_CODE_CACHE=0`), same binary.
* Workloads, n = 1,000,000:
  * `timed`: [`bench/cross-runtime/wave.ben`](../../../cross-runtime/wave.ben)
    with no changes. Its sha256 `55086e87…` is the same as in the 47a076b7 run.
    **The timing numbers come from these runs.**
  * `probe`: [wave-probe.ben](wave-probe.ben). It has the same actors, spawn
    loop and wave, and adds:
    * a `proc/lanes-stats` snapshot every 100K spawns;
    * one snapshot after t1, plus `proc/code-cache-stats`;
    * one snapshot after the wave.
  * `fenced`: [`bench/cross-runtime/wave-fenced.ben`](../../../cross-runtime/wave-fenced.ben)
    with no changes.
* Runner: [run-attribution.py](run-attribution.py). It uses the same rules as
  `bench/code-cache-run.py`:
  * inherited BENDER_*/JANET_* cleared;
  * `BENDER_LANES=11`, `BENDER_NO_PROFILE=1`, `BENDER_SPAWN_BATCH` unset;
  * a fresh process per trial, 600 s timeout, strictly sequential;
  * 3 repetitions, with arm order alternating per repetition;
  * a load1 gate before every trial (above 6: wait up to 5 min, otherwise run
    and flag the trial).
* Result: **18/18 trials passed (exit 0, result == n). 0 were flagged.**
  load1 before trials was 2.68–3.57.
* Raw data: [trials.jsonl](trials.jsonl) (every trial with parsed probes),
  [summary.json](summary.json) (medians), [logs/](logs) (raw stdout/stderr).

**How much the probes perturb timing.**
* The snapshots inside the spawn loop take 0.16–0.19 ms in total per run
  (`snap_ms`), plus one `(% i step)` test per iteration.
* The post-t1 snapshots take 0.1 ms (`post_t1_ms`) and are outside both
  phases.
* Probe-run spawn medians compared with the timed runs: CC-on 8547 vs 8237
  (+3.8%), CC-off 7124 vs 7529 (−5.4%). The differences go in opposite
  directions and are the same size as the run-to-run spread, so the probe
  timings are not separated from the timed ones beyond that noise.

## Timings (ms): median (min–max), 3 runs each

| workload | arm | spawn / submit | wave / ready_wave | total |
|---|---|---|---|---|
| wave.ben (timed) | CC-on | 8237 (8219–9316) | 743 (631–1184) | 8980 (8849–10499) |
| wave.ben (timed) | CC-off | 7529 (7489–7611) | 1492 (1412–1652) | 9023 (9021–9140) |
| wave-fenced.ben | CC-on | 8340 (8301–8962) | 632 (631–1026) | 8972 (8932–9988) |
| wave-fenced.ben | CC-off | 7579 (7392–7678) | 1471 (1255–1571) | 9149 (8647–9150) |
| wave-probe.ben | CC-on | 8547 (8295–8612) | 669 (645–713) | 9216 (8940–9324) |
| wave-probe.ben | CC-off | 7124 (7085–7273) | 1921 (1443–3556) | 9194 (8527–10680) |

This run reproduces the 47a076b7 shape: CC-on spawn is +708 ms (+9.4%) and
CC-on wave is −749 ms (−50%). The totals are now equal within noise
(8980 vs 9023). In 47a076b7 they were 10060 vs 8996, and that CC-on median
included its 11310 ms outlier range.

## Probe snapshots (probe runs; trial index from trials.jsonl)

### End of the spawn phase (snapshot right after t1)

The `w_` values are summed over the 11 workers. All procs sit on one lane
because each spawn captures `downstream`, so the affinity rule places it with
the sink.

| run | arm | backlog (routed-in − procs-spawned) | inbox | live-procs | spawn-parked | lane majors (ms) | lane global minors | main majors (ms) | main global minors (ms) |
|---|---|---|---|---|---|---|---|---|---|
| 3 | CC-on | 0 | 0 | 1,000,001 | 17 | 5 (2340.2) | 0 | 39 (77.3) | 2 (0.7) |
| 10 | CC-on | 0 | 0 | 1,000,001 | 27 | 5 (2383.5) | 0 | 39 (73.9) | 2 (0.7) |
| 15 | CC-on | 0 | 0 | 1,000,001 | 15 | 5 (2235.1) | 0 | 39 (73.7) | 2 (0.7) |
| 4 | CC-off | 0 | 0 | 1,000,001 | 15 | 4 (638.2) | 0 | 53 (83.5) | 1 (0.3) |
| 9 | CC-off | 611 | 611 | 999,390 | 16 | 4 (648.9) | 0 | 53 (86.1) | 1 (0.3) |
| 16 | CC-off | 0 | 0 | 1,000,001 | 14 | 4 (688.9) | 0 | 53 (81.2) | 1 (0.3) |

Completion minors at the end of spawn: 0 in every run (no proc has finished
yet).

### End of the run (after the wave)

| run | arm | lane majors (ms) | completion minors nothing / work / global | cm ms nothing / work / global | live-procs |
|---|---|---|---|---|---|
| 3 | CC-on | 5 (2340.2) | 922,957 / 77,044 / 0 | 33.6 / 34.7 / 0 | 0 |
| 10 | CC-on | 5 (2383.5) | 922,914 / 77,087 / 0 | 33.6 / 33.3 / 0 | 0 |
| 15 | CC-on | 5 (2235.1) | 922,803 / 77,198 / 0 | 31.6 / 32.5 / 0 | 0 |
| 4 | CC-off | 4 (638.2) | 922,702 / 77,299 / 0 | 343.9 / 304.3 / 0 | 0 |
| 9 | CC-off | 4 (648.9) | 922,687 / 77,314 / 0 | 33.9 / 232.9 / 0 | 0 |
| 16 | CC-off | 4 (688.9) | 922,745 / 77,256 / 0 | 217.8 / 251.5 / 0 | 0 |

No majors or global minors ran during the wave in either arm (the counts at
the end equal the counts at the end of spawn).

### Spawn time per 100K step (ms)

| run | arm | 0–100K | –200K | –300K | –400K | –500K | –600K | –700K | –800K | –900K | –1M |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 3 | CC-on | 693 | 508 | 1147 | 516 | 506 | 1341 | 500 | 501 | 507 | **2392** |
| 10 | CC-on | 620 | 493 | 1115 | 508 | 499 | 532 | 1345 | 499 | 503 | **2433** |
| 15 | CC-on | 609 | 479 | 1072 | 503 | 500 | 525 | 1281 | 501 | 517 | **2307** |
| 4 | CC-off | 725 | 741 | 1060 | 1202 | 572 | 618 | 571 | 613 | 593 | 579 |
| 9 | CC-off | 697 | 784 | 1102 | 1112 | 556 | 579 | 597 | 557 | 558 | 583 |
| 16 | CC-off | 727 | 746 | 1104 | 1100 | 562 | 584 | 571 | 558 | 568 | 564 |

Lane majors by step:
* Both arms take their 4th major in the 200–300K step. It costs 338–362 ms with
  CC-on and 516–555 ms with CC-off.
* CC-on takes a 5th major in the 900K–1M step, costing 1823–1944 ms.

Code cache at the end of spawn (CC-on): 1,000,013–1,000,025 REFs, 3 DEFINEs,
2 defs registered, 0 fallbacks, about 207 MB of funcdef bytes not sent.

## Reading

1. **The cause is lane GC, not producer cost.** The CC-on spawn penalty
   (+708 ms timed median) is smaller than its 5th lane major (1.82–1.94 s).
   CC-on is cheaper everywhere else:
   * steady 100K steps: about 500 vs 570 ms;
   * the 4th major: 338–362 vs 516–555 ms;
   * main-VM majors: 74–77 vs 81–86 ms.

   That major stops the only lane that consumes spawns. The 4096-entry ctl
   fills and the producer parks (`spawn-parked` +2 to +16 within that step), so
   the producer's spawn phase absorbs the lane's major.
2. **The noise.** CC-on's spread in 47a076b7 (8454–11310) and its 9316 ms
   outlier here fit the 5th major's timing relative to t1. If it starts late,
   more of it falls inside the spawn phase, or the run gets another stall like
   the one at 600–700K. This is an inference: no run captured a major
   straddling t1.
3. **The wave gain** (−749 ms) is the per-completion minor cost: 64–68 ms with
   CC-on vs 267–648 ms with CC-off for the same ~1M completion minors. The rest
   is per-hop. With CC-off, every proc owns an unmarshalled copy of its
   funcdef; with CC-on, all procs share one cached def.
4. **Not attributed by these probes:**
   * one ~800 ms stall per run with no major, global minor or completion minor
     recorded: CC-on in the 500–700K step, CC-off in the 300–400K step;
   * CC-off's slower first 200K.

   `proc/lanes-stats` does not count scoped (per-fiber) minors driven by
   `maybe_collect` (vm.c:304) or the dispatcher fiber's own collections. These
   are the next probe to add if the stall matters.
5. **Why CC-on triggers a 5th major (hypothesis, not measured).** The major
   trigger is
   `next_collection >= gc_interval + gc_major_live_blocks * 1024` (vm.c:307).
   It is set from the block count at the previous major (gc.c:3650-3656).
   CC-on's live set has fewer blocks per proc because the funcdef is shared,
   so its post-300K threshold is lower relative to its per-spawn allocation,
   and it is crossed at about 950K. CC-off's threshold is not crossed before
   1M. To test this, record `block_count` and `next_collection` at each lane
   major.

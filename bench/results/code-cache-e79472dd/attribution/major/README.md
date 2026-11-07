# Why CC-on takes a 5th lane major at 1M

Follow-up to [../README.md](../README.md), reading item 5. Under CC-on the
hot worker lane takes a 5th major collection between 900K and 1M spawns
(1.8–2.0 s). CC-off takes 4 majors and none after ~260K.

Question: does code-cache page pinning (aabda7c8) keep garbage alive on mixed
pages until a global collection, so the heap reaches the trigger again sooner?
Or is the cause something else?

**Answer: it is not pinning.** Pinning flipped **3 pages (12 KiB)** to mixed on
the lane (`pin_flipped=3`), against a trigger allowance of **1.70 GB** at the
point the 5th major was armed.

The cause is the major trigger's **live-block scaling**. That rule is
`next_collection >= gc_interval + gc_major_live_blocks * 1024` (vm.c:307).
Its parts are set at the previous major (gc.c:3650-3656). It grants each live
block 1 KiB of allocation allowance regardless of the block's size.
* **Fewer live blocks per proc under CC-on.** A live parked proc holds
  **8.00 blocks** under CC-on and **10.00** under CC-off, because there is no
  per-proc funcdef copy.
* **Allocation per spawn barely changes.** Bytes counted toward the trigger
  per spawn are **2,278–2,480** under CC-on and **2,534–2,759** under CC-off,
  only about 10% lower.
* **The allowance therefore grows more slowly.** Each major's allowance grows
  by about `1 + 1024 * blocks_per_proc / bytes_per_proc`: **×4.6** per major
  under CC-on vs **×5.1** under CC-off.
* **Where the majors land.** CC-on's majors fall at 45K, 204K and **949K**
  procs. CC-off's fall at 47K and 240K, and the next projects to **~1.23M**.
  At n = 1M only CC-on's falls inside the run.

The 5th major costs 1.78 s because it marks the whole live chain: 9.46M blocks
on the lane, with 949K live procs.

## Per-major log, hot lane (`BENDER_GC_MAJOR_LOG=1`, one 1M run per arm)

`thr_after` = `interval_after + blocks_after * 1024`, the allowance before the
next major. `bytes/proc` = `next_collection / procs_since_last`. Mixed pages
are 4 KiB slab pages.

| arm | major | at procs | dur ms | blocks before → after | blocks/live proc | bytes/proc since last | thr_after | mixed pages (of total) | pin-flipped |
|---|---|---|---|---|---|---|---|---|---|
| CC-on | 1 | 1,824 | 0.8 | 18,613 → 14,731 | 8.08 | 2,300 | 19.3 MB | 37 / 769 | 3 |
| CC-on | 2 | 9,597 | 7.4 | 86,125 → 76,916 | 8.01 | 2,480 | 83.0 MB | 284 / 3,901 | 3 |
| CC-on | 3 | 44,644 | 62.1 | 455,508 → 357,291 | 8.00 | 2,367 | 370 MB | 1,259 / 18,045 | 3 |
| CC-on | 4 | 203,871 | 366.2 | 1,730,459 → 1,631,109 | 8.00 | 2,324 | 1.698 GB | 5,904 / 82,316 | 3 |
| CC-on | **5** | **949,198** | **1782.8** | 9,455,631 → 7,593,726 | 8.00 | 2,278 | 7.93 GB | 28,250 / 383,432 | 3 |
| CC-off | 1 | 1,611 | 1.0 | 19,862 → 16,248 | 10.09 | 2,604 | 20.8 MB | 30 / 812 | 0 |
| CC-off | 2 | 9,162 | 7.6 | 103,868 → 91,755 | 10.01 | 2,759 | 98.2 MB | 255 / 4,463 | 0 |
| CC-off | 3 | 46,808 | 79.0 | 589,244 → 468,215 | 10.00 | 2,607 | 489 MB | 1,261 / 22,707 | 0 |
| CC-off | 4 | 239,746 | 455.6 | 2,791,797 → 2,397,599 | 10.00 | 2,534 | 2.500 GB | 6,382 / 116,266 | 0 |

Where the majors land:
* Every major is triggered by allocation (overshoot 25–995 bytes past the
  threshold). The `who` field shows the lane dispatcher (a non-proc fiber),
  except for the last major in each arm, which a proc's allocation triggered.
* Projection: with CC-on's 4th-major allowance (1.698 GB) at its 3→4 rate
  (2,324 B/proc), the 5th lands at 203,871 + 730,600 ≈ **934K**; it was
  measured at 949K. The same rule gives CC-off 239,746 + 986,500 ≈ **1.226M**,
  outside a 1M run.

**Mixed pages are not code-cache specific.** Both arms have about 27–30 mixed
pages per 1,000 live procs: 28,250 pages (116 MB) at CC-on's 5th major, and
6,382 (26 MB) at CC-off's 4th. These come from cross-owner slot reuse (the
step 1.2 rule), not from pinning: CC-off pins nothing and has the same rate.
Garbage on those pages waits for a global collection, but that holds equally
in both arms, so it does not explain the extra CC-on major.

## Proposed fixes (not applied; for the user's decision)

The two fixes suggested in the request don't apply: pinned def pages are 3
pages, so excluding them from the trigger, or giving defs dedicated pages,
changes nothing measurable.

What the data does support:

1. **No code-cache change.** The extra major is threshold aliasing at
   n = 1M. Both arms follow the same geometric major schedule, with ratios
   4.6 vs 5.1. **Confirmed:** a CC-off run at n = 1.3M
   (`CC-off-1300K.stderr`) takes its **5th major at 1,133,683 procs**, with
   11.34M blocks live after it. That is earlier than the 1.226M projection,
   because this run counted 2,798 B/proc rather than 2,534.
   * The run started at load1 **11.32** (FLAGGED, above the gate), so its
     durations (spawn 16,896 ms; this major 4,679 ms) are not usable.
   * The major's position is allocation-driven and does not depend on load.
   So CC-off pays the same O(live) major, only later and over a larger live
   set (10 blocks per proc).
2. **If the 1M point matters, size the major allowance by bytes.** Base it on
   live bytes (bytes surviving the previous major) instead of
   `live_blocks * 1024`. That removes the bias against heaps of small blocks:
   the code cache shrinks the block count more than the bytes. It is a GC
   policy change (vm.c:307, gc.c:3650-3656), needs live-byte accounting at
   sweep time, and shifts every arm's schedule, so it needs its own
   benchmark run.
3. **The real cost is an O(live) major on a lane that holds a 1M-proc chain.**
   This is P3 territory (§16 lazy attachment and pools; old-space handling).
   It is the same breadth problem behind the dispatcher's scoped minors
   ([../stall/README.md](../stall/README.md)).

## Files and method

* `CC-off-1300K.stderr`: the n = 1.3M CC-off confirmation (100K step;
  load-flagged, see above).
* `CC-on.stderr` / `CC-off.stderr`: raw `[gc-major]` lines for every lane plus
  the 20K-step probe snapshots from
  [../stall/wave-stall-probe.ben](../stall/wave-stall-probe.ben). `*.load`
  holds load1 before each run: 5.12 and 4.72, under the gate of 6.
* [binary.sha256](binary.sha256): binary hash and base commit. The diagnostic
  itself is committed as `feat(gc): BENDER_GC_MAJOR_LOG major-collection log`.
* One run per arm, n = 1,000,000, `BENDER_LANES=11`, `BENDER_NO_PROFILE=1`,
  batch 1, inherited BENDER_*/JANET_* cleared, run sequentially.
  CC-off = `BENDER_CODE_CACHE=0`. Timings (probe runs, not benchmark samples):
  CC-on spawn 8855 / wave 602 ms; CC-off 7139 / 1439 ms.

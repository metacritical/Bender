# P1 review gate 3: flat RSS for short-lived procs

Gate (3) of P1 in `docs/internals/gmp-scheduler-design.md`: spawn 200K
short-lived procs on a lane, then run 2 majors; the registry count must equal
the live count and RSS must stay flat as n grows.

- `rss-flat.ben <n>` spawns n procs onto worker lane 1 (affinity through a
  captured handle), waits for all of them to finish, runs 2 majors **on the
  worker lane** (a proc placed there calls `gccollect` twice) and 2 on the main
  VM, and prints the lane's `:registered`, the directory's `:pid-live` and
  how many majors the lane recorded (`lane_majors`).
- `run-rss-flat.sh <label> <binary>` runs n = 100K, 200K and 400K under
  `/usr/bin/time -l` and records load1 before each row.
- `rss-flat.txt` holds the rows. pre-P1 is 21641f8a. Pre-P1 builds have no
  `:registered` or `:pid-live` stats, so those fields are empty there.

## Result

| n    | pre-P1 peak RSS | HEAD peak RSS | HEAD registered / pid_live |
|------|-----------------|---------------|----------------------------|
| 100K | 274 MB          | 38 MB         | 1 / 1                      |
| 200K | 523 MB          | 37 MB         | 1 / 1                      |
| 400K | 951 MB          | 34 MB         | 1 / 1                      |

(run 2.) Before P1 a dead proc stayed in its lane registry, so peak RSS grows
linearly (275 MB to 1046 MB in run 1). With the P1 directory, deregistration
happens at completion, so RSS is flat at about 35 MB, and only the anchor proc
stays registered and live.

The majors do not change these figures. Peak RSS is reached during the spawn
loop, before any collection. Deregistration happens in the completion hook,
not the GC, so `registered` and `pid_live` are already at 1 before the majors
run. Run 1 collected on the main VM only. That did not satisfy the gate's "2
majors" on the lane, where the registry lives, so the script now collects on
the lane too. `lane_majors=2` confirms both majors ran there. Both runs agree.

## Load caveat

Run 1 ran at load1 15–21. Its RSS figures are valid, because peak RSS does
not depend on CPU contention, but its `spawn_all_ms` timings are not and must
not be cited. Run 2 ran at load1 4.6–5.0, one sample per row, so its timings
are only indicative. Gate 3 is about memory, and no timing claim is made here.

## Final check after the review fixes (8a4580ed vs 8be80eed)

[final-check.sh](final-check.sh) runs 1M `wave.ben` with `BENDER_LANES=11`
(BENDER*/JANET* cleared, `BENDER_NO_PROFILE=1`), 2 repetitions with the arm
order alternating, and a load1 gate before each trial. It then runs the 1M
density gate at HEAD. load1 was 4.71–5.44; no trial was flagged. Hashes are
in [final-check.binaries](final-check.binaries) and the raw lines in
[final-check.txt](final-check.txt).

Times in ms:

| arm | rep 1 spawn / wave / total | rep 2 spawn / wave / total | mean total |
|---|---|---|---|
| 8be80eed | 7632 / 1148 / 8780 | 6767 / 1216 / 7983 | 8382 |
| 8a4580ed | 6777 / 1221 / 7998 | 6657 / 1764 / 8421 | 8210 |

There is no regression: mean total is −2%, within run-to-run noise. Rep 2's
1764 ms HEAD wave phase is that noise. Density (4 lanes, 1M parked procs)
at HEAD: exit 0 in 19 s, "clean shutdown reached".

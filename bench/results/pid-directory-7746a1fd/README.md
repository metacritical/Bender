# P1 pid directory: regression check (7746a1fd vs 21641f8a)

The P1 work is `ba57d0bf` (directory pids and O(1) deregistration) plus
`7746a1fd` (waking a straggler lane's procs after the pid sweep).

| arm | binary | built from |
|---|---|---|
| pre-P1 | `tmp/pre-p1-bin/bender` | 21641f8a, in a worktree, `make -j12`, BENDER*/JANET* cleared |
| P1 | `tmp/p1-bin-7746a1fd/bender` | 7746a1fd, same build |

The hashes are in [run.json](run.json).

## ctl reference claims (the lanes NO-GO probe)

[ctl-refcount-probe.c](ctl-refcount-probe.c) is a verbatim copy of the probe
in `bench/results/lanes-rel…-ea372ca2/`. It is linked against each tree's
`build/libbender.a` and run with `BENDER_NO_PROFILE=1 BENDER_LANES=0`.

| arm | handle through a thread-chan, x1000 | unsafe handle copies, x1000 | exit |
|---|---|---|---|
| pre-P1 | +1 claim | **+1000 claims** | 1 (assert) |
| P1 | +0 | **+0** | 0 |

Raw outputs: [ctl-refcount-before.txt](ctl-refcount-before.txt) and
[ctl-refcount-after.txt](ctl-refcount-after.txt).

## 1M wave and 1M density

Runner: [run.py](run.py).
* Settings: BENDER*/JANET* cleared, `BENDER_LANES=11`, `BENDER_NO_PROFILE=1`,
  batch 1, a fresh process per trial, strictly sequential.
* 3 repetitions, with arm order alternating per repetition.
* A load1 gate before every trial; load1 was 4.66–5.75, so no trial was
  flagged.
* All 8 trials passed.

Wave (`bench/cross-runtime/wave.ben 1000000`), median (min–max) in ms:

| arm | spawn | wave | total |
|---|---|---|---|
| pre-P1 | 8647 (8420–9488) | 703 (689–902) | 9351 (9322–10176) |
| P1 | **6262** (6178–7222) | 1095 (1092–1328) | **7357** (7270–8550) |

Total is −21%: spawn is −28%, while the wave phase is +56%.

Density (`test/lanes-1m-regression.ben`: 4 lanes, 1M parked procs, then
stop): both arms reach "clean shutdown reached" and exit 0. P1 takes
16.3 s and pre-P1 takes 17.3 s.

The first P1 run of this script (binary ba57d0bf) **timed out on density**.
`lanes-stop` swept the directory after the 2 s join grace, while each lane was
still waking 250K parked procs. Those wakeups were then dropped as sends to
dead pids, so the lanes never exited. 7746a1fd fixes this, and
`test/suite-pid-directory.ben` now covers it in a child process. The
superseded logs are in `tmp/p1-bench-run1-prefix/` and are not committed.

## Why the wave phase is slower at 1M: the major schedule, not P1's hop cost

[attribution/summary.txt](attribution/summary.txt) holds one
[wave-probe.ben](../code-cache-e79472dd/attribution/wave-probe.ben) run per
arm at 1M and at 500K:

| n | arm | spawn | wave | lane majors (ms) | completion minors nothing / work (ms) |
|---|---|---|---|---|---|
| 1M | pre-P1 | 9151 | 789 | **5** (2881.5) | 64.2 / 37.9 |
| 1M | P1 | 6433 | 1176 | **4** (489.2) | 114.6 / 197.3 |
| 500K | pre-P1 | 3366 | 372 | 4 (474.9) | 22.4 / 69.2 |
| 500K | P1 | 3126 | 321 | 4 (483.1) | 21.4 / 43.7 |

What the table shows:
* **The two arms differ only at 1M.** At 500K, where both take 4 lane majors,
  the wave phase is no slower with P1 (321 vs 372 ms), and spawn is slightly
  faster.
* **Pre-P1 takes a 5th major at 1M.** This is the same trigger aliasing as
  `../code-cache-e79472dd/attribution/major/`, and it costs about 2.4 s inside
  spawn.
* **P1 allocates less per routed spawn.** There is no per-spawn wrapper
  closure (`setdyn :proc-cross-pid`) and no `serials` entry. So P1 takes no
  5th major, and spawn is about 2.7 s faster.
* **The wave phase then pays the completion-minor work instead.** That
  collection would otherwise have done it: P1's minors take 312 ms vs 102 ms,
  and the rest of the wave-phase gap is the same young heap.

## Gates from gmp-scheduler-design.md P1

| gate | result |
|---|---|
| wave ≤ +5% | total −21% at 1M. The wave phase alone is +56% at 1M, but even at 500K, where both arms take 4 lane majors (explained above) |
| footprint ≤ before | 1M parked procs over 4 lanes (density run, `/usr/bin/time -l`): peak RSS 2.20 GB vs 2.33 GB (−5.5%), [footprint.txt](footprint.txt). `bench/proc-footprint.ben` itself could not run in this sandbox (`ps` is not permitted) |
| 1,000 handle copies → 0 extra claims | yes: +1000 → +0 |

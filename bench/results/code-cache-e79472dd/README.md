# Code cache on/off vs saved baseline (e79472dd)

Per-lane funcdef code cache (929d50fe + review fixes 10c58a9c..0ca493f4)
measured on the routed trampoline wave, against the same binary with
`BENDER_CODE_CACHE=0` and against the saved pre-cache baseline binary.

## Binaries and sources

| arm | binary | sha256 | env beyond the common set |
|---|---|---|---|
| CC-on | `tmp/cc-bench/bender-cc` (`make -j12` at e79472dd, BENDER*/JANET* cleared) | `25729ca2cc1c89a4260df1451caa0f62b44cb54904430dc7d99383d99156459d` | — |
| CC-off | same binary | same | `BENDER_CODE_CACHE=0` |
| BASE | `tmp/batch-experiments/bender-baseline` (saved binary of the lanes audit) | `3fbd66c68d2774068d31576b12507a33c3d8cda5fdfc2944f89964c08aaf8aed` | — |

Workloads (hashes in `run.json`):

* `bench/cross-runtime/wave.ben` — all three arms;
* `bench/cross-runtime/wave-fenced.ben` — CC arms; BASE runs the audit's
  tuple-compatible `bench/results/lanes-<audit>-ea372ca2/baseline-wave-fenced.ben`
  (the saved revision predates the uniform-handle accessors; actor bodies and
  timed statements are the same, see that audit's README);
* `bench/cross-runtime/wave-defproc.ben` — CC arms only (BASE has no `defproc`).

## Method

Runner: [`bench/code-cache-run.py`](../../code-cache-run.py), following the
audit's controlled-wave method (`bench/wave-controlled-run.py`).

* Common environment: inherited `BENDER_*`/`JANET_*` cleared,
  `BENDER_LANES=11`, `BENDER_NO_PROFILE=1`, `BENDER_SPAWN_BATCH` unset (batch 1).
* Fresh process per trial, timeout 600 s, strictly sequential.
* Sizes 100K, 500K, 1M; 3 repetitions per cell; size order, workload order and
  arm order rotate by one position each repetition (72 trials).
* Load gate: `load1` read before every trial; above 6.0 the runner waits up to
  5 min and otherwise runs the trial flagged. Flagged trials are excluded from
  medians but kept in `trials.jsonl`.
* Phase timings are the workloads' own stderr lines (`spawn_ms`/`wave_ms`/
  `total_ms`, fenced: `submit_ms`/`fence_ms`/`ready_wave_ms`/`total_ms`);
  `external_wall_ms` is the runner's process wall time (startup + teardown).
* Machine: 12 CPUs (macOS, Apple silicon); other workloads were present
  (load1 before trials ranged 2.51–5.35).

Result: **72/72 trials passed** (exit 0, `result == n`), **0 flagged**,
0 timeouts. Medians below therefore use 3 samples per cell.

## Medians (ms), min–max over 3 repetitions

### wave

| n | arm | pass | spawn_ms median (min–max) | wave_ms median (min–max) | total_ms median (min–max) | external_wall_ms median (min–max) |
|---|---|---|---|---|---|---|
| 100K | CC-on | 3/3 | 655 (643–672) | 70 (65–74) | 725 (708–746) | 835 (793–1404) |
| 100K | CC-off | 3/3 | 724 (708–732) | 67 (62–73) | 791 (781–794) | 893 (892–895) |
| 100K | BASE | 3/3 | 811 (798–840) | 128 (125–135) | 938 (923–975) | 1031 (1016–1083) |
| 500K | CC-on | 3/3 | 3261 (3229–3290) | 433 (408–441) | 3694 (3637–3731) | 4101 (4074–4170) |
| 500K | CC-off | 3/3 | 3788 (3754–3882) | 421 (374–679) | 4175 (4162–4561) | 4676 (4667–5058) |
| 500K | BASE | 3/3 | 4303 (4165–4498) | 712 (682–1163) | 4985 (4877–5661) | 5441 (5341–6290) |
| 1000K | CC-on | 3/3 | 9289 (8454–11310) | 771 (680–873) | 10060 (9134–12183) | 10995 (9889–13009) |
| 1000K | CC-off | 3/3 | 7546 (7486–7559) | 1510 (1312–1573) | 8996 (8871–9119) | 10227 (10169–10441) |
| 1000K | BASE | 3/3 | 9190 (8622–9318) | 1915 (1727–2245) | 11045 (10867–11105) | 12352 (12335–12485) |

### wave-fenced

| n | arm | pass | submit_ms median (min–max) | ready_wave_ms median (min–max) | total_ms median (min–max) | external_wall_ms median (min–max) |
|---|---|---|---|---|---|---|
| 100K | CC-on | 3/3 | 628 (621–666) | 70 (66–72) | 699 (687–738) | 797 (786–828) |
| 100K | CC-off | 3/3 | 739 (709–740) | 72 (70–76) | 810 (781–815) | 917 (885–921) |
| 100K | BASE | 3/3 | 782 (774–788) | 135 (127–136) | 909 (909–923) | 1001 (996–1014) |
| 500K | CC-on | 3/3 | 3272 (3207–3476) | 419 (411–484) | 3692 (3619–3961) | 4156 (4071–4405) |
| 500K | CC-off | 3/3 | 3934 (3683–4030) | 501 (416–659) | 4435 (4100–4689) | 4946 (4594–5225) |
| 500K | BASE | 3/3 | 4284 (4149–4437) | 783 (752–819) | 5066 (4902–5256) | 5507 (5377–5699) |
| 1000K | CC-on | 3/3 | 9229 (8643–9424) | 719 (651–757) | 9986 (9294–10144) | 10706 (9974–10874) |
| 1000K | CC-off | 3/3 | 7659 (7595–7754) | 1485 (1351–1641) | 9144 (8946–9395) | 10731 (10179–10748) |
| 1000K | BASE | 3/3 | 8338 (8253–8456) | 1878 (1661–2085) | 10217 (10117–10338) | 11433 (11240–11470) |

### wave-defproc

| n | arm | pass | spawn_ms median (min–max) | wave_ms median (min–max) | total_ms median (min–max) | external_wall_ms median (min–max) |
|---|---|---|---|---|---|---|
| 100K | CC-on | 3/3 | 603 (558–616) | 66 (64–72) | 667 (624–688) | 762 (712–779) |
| 100K | CC-off | 3/3 | 829 (819–830) | 78 (67–82) | 907 (886–912) | 1027 (998–1031) |
| 500K | CC-on | 3/3 | 3323 (3312–3383) | 418 (391–426) | 3741 (3702–3809) | 4232 (4150–4304) |
| 500K | CC-off | 3/3 | 4765 (4607–4869) | 493 (467–553) | 5318 (5101–5336) | 5980 (5759–6024) |
| 1000K | CC-on | 3/3 | 8349 (8019–9293) | 1042 (826–1507) | 9391 (8845–10800) | 10510 (9690–12132) |
| 1000K | CC-off | 3/3 | 11447 (10078–12305) | 1086 (888–1606) | 12533 (10967–13912) | 13883 (12004–15371) |

## Observations (from the medians above; no causes established)

* **100K and 500K:** CC-on has the lowest total in every workload.
  * wave total: 725 vs 791 (CC-off) vs 938 (BASE) at 100K, and 3694 / 4175 /
    4985 at 500K.
  * The spawn phase carries most of the difference: 655 / 724 / 811 at 100K.
* **wave and wave-fenced at 1M:** CC-on has the faster wave phase but the
  slower spawn phase, and the slower total.
  * wave: spawn 9289 vs 7546 (CC-off), wave 771 vs 1510, total 10060 vs 8996.
  * wave-fenced: submit 9229 vs 7659, ready_wave 719 vs 1485, total 9986 vs
    9144.
  * CC-on's 1M spawn range (8454–11310 on wave) is wider than CC-off's
    (7486–7559).
  * These runs do not identify the cause of the slower 1M spawn phase.
* **wave-defproc:** CC-on has the lower total at every size: 667 vs 907, 3741
  vs 5318 and 9391 vs 12533 ms.
* **CC-off vs BASE:** the current build with the cache off has a lower total
  than the saved baseline in every wave and wave-fenced cell. The largest gap
  is 11045 vs 8996 for wave at 1M.

## Code-cache counters (untimed, one instrumented run per workload at 1M, CC-on)

Run separately from the timed trials with
`instrumented-<workload>.ben` (the workload source plus two stats prints
after its final `proc/lanes-stop`; outputs in `instrumented-*.std*`).

| workload | defines | refs | redefines | registered | cached | rejected | uncacheable | fallbacks | bytes-saved | spawn-parked |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| wave | 3 | 1000012 | 1 | 2 | 2 | 0 | 0 | 0 | 154001848 | 14 |
| wave-fenced | 4 | 1000046 | 1 | 3 | 3 | 0 | 0 | 0 | 161007406 | 48 |
| wave-defproc | 5 | 2000028 | 2 | 3 | 3 | 0 | 0 | 0 | 239003346 | 16 |

## Files

| file | content |
|---|---|
| `run.json` | start/finish time, binary and source hashes, parameters |
| `trials.jsonl` | one record per trial: argv, env overrides, load1, flag, exit, timeout, parsed metrics, external wall |
| `summary.json` | per-cell medians/min/max/pass counts (generated by the runner) |
| `logs/` | stdout and stderr of every trial |
| `runner-console.log` | the runner's console stream |
| `instrumented-*.ben`, `instrumented-*.stdout/.stderr` | untimed counter runs |

Reproduce from the repository root (select a new output directory):

```sh
make -j12 && cp build/bender tmp/cc-bench/bender-cc
python3 bench/code-cache-run.py --out bench/results/code-cache-new
```

# G1b: returning arena pages to the OS

The plan is [g1-arena-implementation-plan.md](../../../docs/internals/g1-arena-implementation-plan.md) §3.
Measured on macOS arm64 (16 KiB OS pages) with the arena on
(`BENDER_GC_ARENA=1`).

**Note:** after these results the user made the arena the default on macOS
only. It stays off by default elsewhere and under ASan.

## macOS trim method (G1b-4, plan §3.5)

Runner: [bench-gc-arena-trim.c](../../../test/c/bench-gc-arena-trim.c),
built with `cc -O2` and run as `bench-gc-arena-trim 1024 5 100`, at a load
average of about 5. Each method commits and touches 1 GiB, trims all of it,
re-touches it, then runs 100 trim/reuse cycles over 64 MiB trimming every
other 16 KiB unit (a fragmented heap).

| method | trim 1 GiB | footprint after trim / +5 s | resident after trim / +5 s | re-touch 1 GiB | 100 cycles | VM map entries |
|---|---|---|---|---|---|---|
| (a) `MADV_FREE_REUSABLE` + `MADV_FREE_REUSE` | 33.8 ms | 0 / 0 MiB | 415 / 16 MiB | 402.9 ms | 333.7 ms | 8 |
| (b) `MAP_FIXED` replace | 26.2 ms | 0 / 0 MiB | 0 / 0 MiB | 291.1 ms | 865.1 ms | 2056 |

The raw output is in [trim-method.txt](trim-method.txt).

### Decision: (a) `MADV_FREE_REUSABLE` is the macOS default

The plan picks (b) only if its footprint drop is immediate **and** its entry
count stays bounded after 100 cycles.

- Both methods drop `phys_footprint` immediately. That is the number
  `:os-resident` reports, and the one the kernel's memory pressure and
  Activity Monitor use. (a) gives the resident pages back lazily: 16 MiB
  were left after 5 s.
- (b) does not stay bounded. Every trimmed run becomes its own VM map entry
  (2056 after 100 fragmented cycles, against 8 for (a)), and a 64 GiB lane
  reservation can fragment much further.
- (a) cycles 2.6× faster. It re-touches about 38% slower, but only for
  units brought back from a trim, beyond the hot reserve.

`BENDER_GC_ARENA_TRIM_METHOD=fixed` selects (b). Linux always uses
`MADV_DONTNEED` and Windows `MEM_DECOMMIT`.

## RSS after a peak (suite-gc-arena-rss)

The child builds ~256 MiB of small tables, drops them and runs 2 majors.

| mode | peak resident | resident after | trimmed | hw before → after rebuild |
|---|---|---|---|---|
| trim, (a) reusable | 380 MiB | 20 MiB | 256 of 257 MiB | 257 → 257 MiB |
| trim, (b) fixed | 380 MiB | 20 MiB | 256 of 257 MiB | 257 → 257 MiB |
| `BENDER_GC_ARENA_TRIM=0` | 380 MiB | 276 MiB | 0 | 257 → 257 MiB |

## Master vs G1b, both with the arena on

Runner: [run-bench.py](run-bench.py), master 137bb952 against this branch,
both with `BENDER_GC_ARENA=1`. Each trial is a fresh process, the arms
alternate, and every trial was load-gated (load1 < 6; none were noisy).
Medians are in [summary.md](summary.md) and the raw trials in
[trials.jsonl](trials.jsonl).

| case | master | G1b | G1b/master |
|---|---|---|---|
| 1M single-VM wave, total ms (`BENDER_LANES=0`, 7 pairs) | 1714 | 1751 | 1.022 |
| density 100K parked, resident bytes after | 177.4 MB | 177.3 MB | 0.999 |
| density 300K parked, resident bytes after | 530.5 MB | 530.5 MB | 1.000 |
| churn 100K, footprint after / post-boot baseline | 5.22× | 2.47× | 0.47 |
| churn 200K, footprint after / baseline | 5.16× | 3.18× | 0.62 |
| churn 400K, footprint after / baseline | 5.25× | 4.60× | 0.88 |
| RSS after a 256 MiB peak, resident after / peak | 0.726 | 0.052 | 0.07 |

- **Wave:** the paired ratios were 0.983, 0.995, 1.023, 1.006, 1.024, 1.026
  and 1.023. A second interleaved run of 5 reps gave master 1820 ms, G1b
  1818 ms and G1b with `BENDER_GC_ARENA_TRIM=0` 1814 ms, so the difference
  is within run-to-run noise.
- **Density:** unchanged. The parked heap is live, so there is nothing to
  free.
- **Churn** ([rss-after-churn.ben](rss-after-churn.ben), the rss-flat
  workload measured after the churn instead of at its peak): G1b roughly
  halves what is left at 100K, but does **not** meet the plan's
  "baseline + 10%". The per-VM arena stats at 100K show why: the main VM
  trims 661 of its 16 KiB units (10.3 MiB) and keeps 176 live pages plus
  its 64-page hot reserve, and the lane trims 224 units (3.5 MiB). The
  remaining ~6.4 MiB above the 3.9 MiB baseline, which grows with n, is
  memory outside the slab arena: malloc'd fiber stacks, table and array
  buffers, and registries, which the system allocator keeps. Bringing those
  under the arena is G1c (pool refills from the lane page provider).

Reproduce:

```sh
make -j4
python3 bench/results/g1b-trim/run-bench.py OUTDIR MASTER/build/bender
```

# G1a go/no-go gate: per-VM slab arena vs hash directory

The gate is from [g1-arena-implementation-plan.md](../../../docs/internals/g1-arena-implementation-plan.md) §2.5.
Both arms use the same binary, built from `feat/g1a-arena` at `f2170477`
plus the default-off flip. Arm **off** sets `BENDER_GC_ARENA=0`, so slab
pages come from `posix_memalign` and are found through the hash directory.
Arm **on** sets `BENDER_GC_ARENA=1`, so pages are carved from the reserved
arena and found by a range check.

## Method

- **Runner:** [run-gate.py](run-gate.py). Each trial is a fresh process. The
  arms are interleaved and alternate order between pairs.
- **Microbenchmark:** [test/c/bench-gc-page-for.c](../../../test/c/bench-gc-page-for.c).
  Each trial reports the median of 7 timed rounds, after one warm-up round.
- **Load gate:** load1 is read before every trial. Above 6 the runner waits,
  up to 5 minutes, and flags the sample if load stays high.
  - 0 samples were flagged.
  - load1 ranged 1.8–5.8 across all 210 trials.
- **Machine and environment:** Apple M2 Pro (12 cores), 16 GiB RAM.
  `BENDER_NO_PROFILE=1`, and every other `BENDER_*` variable was cleared.
- **Raw data:** every trial is in [trials.jsonl](trials.jsonl).
  - The 12 non-zero exits are a first density attempt. It used
    `bench/proc-footprint.ben`, which reads RSS with `ps`, and the sandbox
    blocks `ps`.
  - Those trials were superseded by [density.ben](density.ben), which reads
    `:os-resident` (the macOS phys footprint) from `debug/arena-stats`.

## Results

L, B and M are ns per operation (M is ns per array); S is ns per store; the
wave is total ms; ttfx is frames per second; density is resident bytes.
Each cell is the median, with min–max and sample count. "on/off" is the
median ratio: below 1 means arena-on is faster, or smaller for density. For
ttfx it is fps, where above 1 is better.

| case | off | on | on/off | gate | verdict |
|---|---|---|---:|---|---|
| L 1K pages (4 MiB) | 5.53 (5.34–5.66, 9) | 2.81 (2.79–2.87, 9) | 0.509 | — | |
| **L 16K pages (64 MiB)** | 15.24 (14.79–16.94, 9) | 11.98 (11.66–12.25, 9) | **0.786** | ≥25% faster (≤0.75) | **miss (21%)** |
| L 128K pages (512 MiB) | 16.46 (16.00–16.73, 9) | 11.93 (11.75–12.19, 9) | 0.725 | ≥25% | pass (27.5%) |
| L 512K pages (2 GiB) | 40.61 (39.74–44.03, 9) | 25.25 (24.71–26.02, 9) | 0.622 | ≥25% | pass (38%) |
| B 1K pages | 9.14 (8.95–9.44, 9) | 5.95 (5.91–6.14, 9) | 0.651 | ≥10% | pass |
| B 16K pages | 29.84 (29.68–30.44, 9) | 23.46 (23.07–24.87, 9) | 0.786 | ≥10% | pass |
| B 128K pages | 62.35 (61.52–63.91, 9) | 49.96 (49.66–53.27, 9) | 0.801 | ≥10% | pass |
| **M 1M old arrays** | 17.29 (17.28–17.34, 9) | 16.24 (16.22–16.25, 9) | **0.939** | ≥10% (≤0.90) | **miss (6%)** |
| S `bench/gc-barrier.ben` 10M stores | 34.91 (34.61–35.43, 9) | 32.75 (32.64–33.66, 9) | 0.938 | not slower | pass |
| 1M single-VM wave (`BENDER_LANES=0`), 7 pairs | 1774 (1756–2196) | 1705 (1691–2075) | 0.961 (paired median) | within +2% | pass, **3.9% faster** |
| ttfx decrypt 22×78 seed 42 (fps), 5 pairs | 1649 (1640–1652) | 1658 (1647–1668) | 1.005 | noise | pass |
| density 100K parked procs (resident bytes) | 178.19 MB | 177.14 MB | 0.994 | noise | pass |
| density 300K parked procs | 534.30 MB | 530.40 MB | 0.993 | noise | pass |
| density marginal B/proc | 1,781 | 1,766 | 0.99 | ≤ before | pass |

Wave detail:

| arm | spawn ms | wave ms | peak RSS (MiB) |
|---|---:|---:|---:|
| off | 1,461 | 329 | 1,770 |
| on | 1,392 | 313 | 1,753 |

- Paired per-rep ratios: 0.854, 0.963, 0.953, 1.006, 0.960, 0.945, 0.963.
- The post-fix arena-off baseline of 1,774 ms sits between the tagged
  1,687 ms and today's quoted 1.86–1.90 s.

## Verdict: ACCEPTED by user with relaxed micro thresholds; default off

Two of the plan's micro thresholds were missed; the user accepted G1a
regardless, on the strength of the end-to-end results below:

- **L at 16K pages:** 21% faster against the required 25%. The required
  threshold is met from 128K pages up (27.5%, then 38% at 512K).
- **M:** 6% faster against the required 10%.
  - A minor collection over 1M old arrays is dominated by marking, not by
    page lookup.
  - The lookup is one `bender_gc_minor_skip` per array, plus one
    `bender_slab_obj_old` per unmarked block.
  - Making the lookup about 4 ns cheaper therefore moves the per-array cost
    only from 17.3 to 16.2 ns.

Every end-to-end criterion passed:

- the barrier is 20–35% faster;
- the Bender-level store loop is 6% faster;
- the 1M single-VM wave is 3.9% faster;
- ttfx and density did not change beyond noise.

The arena ships **default off**: `BENDER_GC_ARENA=1` enables it. The user
accepted G1a with the L16K and M thresholds relaxed; making the arena the
default is a separate later decision, and G1b proceeds from here.

## Reproduce

```sh
make -j12
python3 bench/results/g1a-arena/run-gate.py OUTDIR --ttfx ../ML/ttfx/janet-port
```

The runner rebuilds `build/bench-gc-page-for` against `build/libbender.a` itself.

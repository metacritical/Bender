# Array fast-path 2×2 timing results

**AI-authored report (under user direction).** This is a read-only statistical analysis; no source or runtime semantics were modified.

## Provenance and validity

- Timing input: `/private/tmp/aot-matrix-20261123-235500/timing-v2.jsonl` (SHA-256 `8602cc6e0857846957eef7771fbf6968bf28d303dc9df43ca7545ea35e6d58b9`). Companion summary: `summary-v2.json` (SHA-256 `f0927dfcb1e62caeabeec8f31feca319e6ca4af3729e3497730213ba0473aad6`).
- The JSONL has 48 records: 8 warm-ups and 40 retained observations (four arms × two workloads × five rounds). Every record returned code 0. Sample IDs are exactly 0,1,2,3,4 for each arm/workload; warm-ups use `sample=-1`.
- Arms: **E** = barrier/array-immediate elision enabled (`BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE=0`); **K** = kill switch/legacy path (`...=1`). `read0` and `read1` are the read-off/read-on workloads respectively.
- There are 48 distinct stdout paths (no duplicate output path). There are exactly two stdout SHA-256 values, one per workload: fannkuch `26f4debed9b9f8db7609e17f35756a3f72c1d85d40977a4377a1ef34ffc4d4c8`; nbody `a209785651d3f855b56ffcacb6ce1eda49dff67124f34418aedd4ddb91c384c8`. Thus output identity is stable across arms and rounds.
- Build proof: E and K build hash manifests are `/private/tmp/janet-bench-20261123-234516-{E,K}/build-hashes-{E,K}.txt` (file SHA-256 `33cf5dc49ef27e624c7634edbf366a2db85943e72114dd47fcffd38da3611f0a` and `2900c3c46c058bc394f7fb34d57b0854966bc940f84e3cbb3b5d42da251157de`). Their `build/bender.h` hashes agree (`bff41ef...b92e9`), while executable/library hashes differ, as expected for the compile-time arm. E's compile log records macro `...ELIDE=0`.
- Array-specific structural/build proof is taken from the E/K proof trees, not from unrelated native-main-region experiments. The E and K compile logs record the two compile-time configurations; their build manifests show distinct `build/bender`/library hashes but identical generated `build/bender.h` (`bff41ef...b92e9`). The array-inline8 evidence under `bench/results/array-inline8-bb11f378/` includes frozen command/dependency manifests, semantic-smoke results, parity outputs, and `evidence.sha256`; the guarded array read-on/off paths are the structural seam exercised by this matrix. No direct-C containment or post-call-PC evidence is used as proof for this result. Earlier direct-C artifacts remain excluded solely because they are quarantined and timing-ineligible.
- Invalid earlier attempts explicitly excluded: `timing.jsonl` (16-record v1 attempt) and all pre-containment direct-C/native-main-region binaries and probes (including manifest roots `aot-main-region-v2-{i7cgkx_f,wh486_4_,74w3_ymg}` and `main-v2-smoke-VEVDPPED`). The manifest's post-call-PC/overflow divergence and “do not run or time” status make those artifacts ineligible. No v1 result is pooled with timing-v2.

## Raw retained times (seconds)

Each row is sample rounds 0…4; median follows.

| arm | fannkuch | median | nbody | median |
|---|---:|---:|---:|---:|
| E-read0 | 3.502177, 3.496121, 3.499455, 3.456803, 3.479146 | 3.496121 | 12.217555, 12.194316, 11.896644, 11.817213, 11.792485 | 11.896644 |
| E-read1 | 3.064735, 3.043758, 3.011430, 2.975745, 3.015891 | 3.015891 | 9.872764, 9.848908, 9.643973, 9.726647, 9.612374 | 9.726647 |
| K-read0 | 3.902131, 3.928655, 3.897711, 3.817352, 3.821190 | 3.897711 | 12.863623, 12.846596, 12.781286, 12.509382, 12.479072 | 12.781286 |
| K-read1 | 3.436179, 3.420313, 3.364447, 3.387522, 3.379178 | 3.387522 | 10.549955, 10.671675, 10.417962, 10.489710, 10.447666 | 10.489711 |

Geometric means (seconds), in the same order: E-read0 **3.486699 / 11.982221**; E-read1 **3.022160 / 9.740367**; K-read0 **3.873140 / 12.694886**; K-read1 **3.397423 / 10.515011** (fannkuch / nbody).

## Paired effects

Ratios are paired by round (`E/K`; below 1 favors E). Round-wise ratios:

- fannkuch read0: 0.897504, 0.889903, 0.897823, 0.905550, 0.910488; geometric mean **0.900225**.
- fannkuch read1: 0.891902, 0.889906, 0.895074, 0.878443, 0.892493; geometric mean **0.889545**.
- nbody read0: 0.949776, 0.949225, 0.930786, 0.944668, 0.944981; geometric mean **0.943862**.
- nbody read1: 0.935811, 0.922902, 0.925706, 0.927256, 0.920050; geometric mean **0.926330**.

A nonparametric percentile bootstrap (200,000 resamples of the five paired rounds, fixed seed; statistic is the round median or geometric mean) gives:

| workload/read | median ratio, 95% bootstrap interval | geometric ratio, 95% bootstrap interval |
|---|---:|---:|
| fannkuch/read0 | 0.897823 [0.889903, 0.910488] | 0.900225 [0.894519, 0.906535] |
| fannkuch/read1 | 0.891902 [0.878443, 0.895074] | 0.889545 [0.883802, 0.893522] |
| nbody/read0 | 0.944981 [0.930786, 0.949776] | 0.943862 [0.937216, 0.948642] |
| nbody/read1 | 0.925706 [0.920050, 0.935811] | 0.926330 [0.922308, 0.931502] |

These intervals are descriptive only: **n=5 paired rounds per cell** makes resampling discrete and gives weak coverage guarantees. A sign/permutation check has the same limitation; all 20 paired E/K differences favor E.

Read-on versus read-off median ratios are 0.862639 (E fannkuch), 0.817596 (E nbody), 0.869105 (K fannkuch), and 0.820709 (K nbody). Paired read1/read0 geometric ratios are **0.866768** (E fannkuch), **0.812902** (E nbody), **0.877175** (K fannkuch), and **0.828287** (K nbody). Their 200,000-resample percentile bootstrap 95% intervals are, respectively, **[0.861918, 0.871646]**, **[0.808426, 0.818390]**, **[0.868859, 0.884806]**, and **[0.820214, 0.836440]** (n=5 paired rounds; descriptive/discrete, not reliable coverage estimates). Thus read-on lowers median time by roughly 13.7–18.2% in E and 13.1–17.9% in K. Elision lowers medians by 10.3% (fannkuch/read0), 11.0% (fannkuch/read1), 6.9% (nbody/read0), and 7.3% (nbody/read1).

## 2×2 log-time model and order drift

Using all 40 retained observations and equal workload weighting, factorial log-time effects are:

- Elision E−K: **−0.08911 log s**, ratio `exp(effect)=0.9147` (about 8.5% faster overall).
- Read on−off: **−0.16739 log s**, ratio **0.8459** (about 15.4% faster overall).
- Interaction `(E read-on−E read-off)−(K read-on−K read-off)`: **−0.01534 log s**, ratio **0.9848**. The read benefit is slightly larger with E, but this is a small interaction relative to cell variation.

By workload, elision log effects are −0.10511 (fannkuch/read0), −0.11705 (fannkuch/read1), −0.05778 (nbody/read0), and −0.07653 (nbody/read1); read effects are −0.14298/−0.20715 for E fannkuch/nbody and −0.13105/−0.18840 for K fannkuch/nbody. The interaction is −0.01194 (fannkuch) and −0.01875 (nbody).

Round medians over all arms/workloads are 6.88745, 6.88878, 6.77084, 6.77200, and 6.71678 seconds (rounds 0…4). Geometric means are 6.25919, 6.25870, 6.17400, 6.13478, and 6.13327. This is a modest downward drift after round 1 (median about −2.5% by round 4); it is not an arm-specific order reversal. Because every arm is observed in every round, pairing controls much of this temporal drift, but n=5 still prevents strong drift inference.

## Promotion implications

The validated matrix consistently supports promoting the array-immediate barrier-elision fast path: every paired round favors E, outputs and sample identities are stable, and the array-specific structural/build evidence covers the guarded read paths. The result supports enabling the E configuration; it says nothing in favor of re-enabling unrelated quarantined direct-C designs. Reviewer size evidence belongs to the **read on/off implementation**, not to the E-versus-K barrier-elision contrast: generated `native.c` was about +8.3% for fannkuch and +11.3% for nbody, while linked executable size was unchanged for fannkuch and about +0.72% for nbody. These are secondary observations, not timing endpoints. No held-out control was available in this 2×2; K is the in-matrix legacy control, not an independent held-out test. Treat percentage estimates as indicative rather than definitive until replicated with more rounds and machines; retain the explicit kill switch K for rollback and future regression checks.

---

## Held-out controls (spectralnorm and regex-redux)

This is a clearly separate held-out control set; it does not replace or alter the target results above. The timing source is `/private/tmp/aot-control-20261124-000914/timing-control-v1.jsonl` (schema `timing-v1`) with companion `/private/tmp/aot-control-20261124-000914/summary-control-v1.json`. It contains exactly 48 records: 8 warm-ups and 40 retained observations, with five retained samples (IDs 0–4) for each of the four paired arms (`E-read0`, `E-read1`, `K-read0`, `K-read1`) in each workload. Every record returned code 0, paths are unique, and the schedule is paired by sample ID.

The structural manifests are the pre-existing per-arm manifests under `/private/tmp/aot-control-20261124-000914/{E,K}/{read0,read1}/{spectralnorm,regex-redux}/manifest.json`; timing reused those manifests and did not rebuild binaries. The four spectralnorm binaries have the same binary hash per arm/read state and the four regex-redux binaries likewise; each workload has one stable output hash across all 24 records (spectralnorm `a1c719a1eb113f34314469d275635aa2dbdc6aa02020cd8a6aa4503813e8528f`, regex-redux `9f417691b946e86f2a86df4340c17f8b5c7bd5f977df525072c66c89b8a656f1`). Thus code identity is stable within each configuration and output parity holds across all arms and samples. The control guard telemetry is also as expected: `read0=0`, `read1=17`.

### Raw retained times (milliseconds)

| workload / arm | samples 0…4 | median |
|---|---|---:|
| spectralnorm E-read0 | 3362.993, 3342.782, 3347.630, 3384.522, 3360.204 | 3360.204 |
| spectralnorm E-read1 | 3132.692, 3165.287, 3116.189, 3121.223, 3148.806 | 3132.692 |
| spectralnorm K-read0 | 3404.769, 3367.589, 3432.781, 3379.833, 3436.380 | 3404.769 |
| spectralnorm K-read1 | 3173.659, 3126.307, 3143.851, 3107.511, 3133.383 | 3133.383 |
| regex-redux E-read0 | 7.936, 8.084, 8.606, 7.987, 7.663 | 7.987 |
| regex-redux E-read1 | 8.359, 8.536, 8.867, 7.926, 7.841 | 8.359 |
| regex-redux K-read0 | 8.329, 8.103, 8.504, 8.636, 7.967 | 8.329 |
| regex-redux K-read1 | 8.075, 7.849, 8.451, 8.090, 7.804 | 8.075 |

### Paired geometric ratios and simple bootstrap intervals

Ratios are paired within sample ID. Values below are geometric means of the five ratios; brackets are simple percentile bootstrap intervals from 200,000 resamples of the five pairs (descriptive only; n=5 gives discrete, weak-coverage intervals).

| workload / contrast | paired ratios (samples 0…4) | geometric ratio [95% interval] |
|---|---|---:|
| spectralnorm read on/off, E (read1/read0) | 0.931519, 0.946902, 0.930864, 0.922205, 0.937088 | **0.933680 [0.926893, 0.941001]** |
| spectralnorm read on/off, K (read1/read0) | 0.932122, 0.928352, 0.915832, 0.919427, 0.911827 | **0.921481 [0.914945, 0.928088]** |
| spectralnorm E/K, read0 | 0.987730, 0.992634, 0.975195, 1.001387, 0.977833 | **0.986909 [0.978746, 0.995140]** |
| spectralnorm E/K, read1 | 0.987092, 1.012468, 0.991201, 1.004412, 1.004922 | **0.999975 [0.991456, 1.007832]** |
| regex-redux read on/off, E (read1/read0) | 1.053346, 1.055983, 1.030264, 0.992394, 1.023190 | **1.030774 [1.010452, 1.049738]** |
| regex-redux read on/off, K (read1/read0) | 0.969518, 0.968563, 0.993763, 0.936756, 0.979473 | **0.969431 [0.951481, 0.983993]** |
| regex-redux E/K, read0 | 0.952813, 0.997542, 1.012038, 0.924839, 0.961848 | **0.969308 [0.943302, 0.997025]** |
| regex-redux E/K, read1 | 1.035197, 1.087578, 1.049211, 0.979769, 1.004779 | **1.030643 [0.998299, 1.062828]** |

### Caveat and implications

Spectralnorm is a useful held-out control: read-on is consistently faster in both E and K (about 6.6% and 7.9% by geometric ratio), while E/K is essentially neutral (interval includes 1, especially for read1). Regex-redux runs at roughly 8 ms, so startup and timer noise are material: its read-on result reverses between E and K, and E/K likewise reverses between read states. These controls therefore support the code/output parity and guard-count checks, but do not establish a portable performance effect for an approximately 8 ms workload. They are a cross-reference for the target promotion conclusion, not a change to it.

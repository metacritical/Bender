# SBCL parity baseline (Phase 0.4)

**AI-authored measurement and report.** This is an implementation comparison, not an isolated VM/compiler comparison. The primary ratio is wall-to-wall; Bender startup has not been independently shown negligible. All times are seconds; ratios greater than 1 mean Bender is slower.

## Method and provenance

- Git HEAD `067ec92017259bd48c7f5004a98ba1b8dfe0bef6`; Apple M2 Pro; macOS-26.6.2-arm64-arm-64bit-Mach-O.
- Compiler: `Apple clang version 21.0.0 (clang-2100.4.1.1)`; `SBCL 2.6.10`; SBCL options `--dynamic-space-size 2048 --control-stack-size 8 --noinform --no-sysinit --no-userinit --non-interactive`.
- AC power attached, battery 79% (observed after measurements). Other interactive processes were active; no other builds or test suites were intentionally run during the measurement window. Load average is not CPU utilization and includes unrelated activity.
- Each compiled case uses 10 sequential pairs and one warmup, alternating arm order; source uses 10 separate runs and one warmup, not paired contemporaneously with SBCL. Every run was checked against the frozen perf oracle. The source run took less than the 45-minute threshold.
- `source`: VM executes .ben; `plain`: --aot; `native`: --aot --native --no-auto-pgo with `make NATIVE_EXECUTORS=1` and BENDER_NATIVE_EXECUTORS=1. Legacy `default` uses native AOT; `off` additionally disables tuple READ/DOT. Neither alone proves activation.
- Repeat triggered if any arm’s 95% bootstrap median-wall CI half-width exceeded 5% of its median (3,000 resamples, seed 123). Compiled binary-trees, mandelbrot, revcomp and fannkuch and source k-nucleotide and regex-redux were repeated once. Tables below use the first attempt, avoiding selection by speed; repeat data are retained.
- Ratio intervals use 10,000 bootstrap resamples of the ratio of medians. Compiled comparisons resample pair indices together; source comparisons resample independently because measurements are separate. These are not guaranteed to cover systematic noise, drift, or algorithm differences.
- Manifests, individual trial JSON records and output symlinks are retained in the evidence directory. Raw stdout remains in `/private/tmp`; audit requires these symlink targets and the original absolute manifest paths to remain available.

### Load averages by attempt

| Attempt | Range of recorded 1-minute load averages before/after pairs |
|---|---:|
| perf | 2.78–7.93 |
| source | 3.13–5.95 |
| repeat | 2.80–4.04 |
| source-repeat | 2.99–3.90 |

## Median wall times

| Program | source | plain | native | sbcl | sbcl-core | sbcl-best |
|---|---:|---:|---:|---:|---:|---:|
| fasta | 1.3703 | 1.3345 | 2.3801 | 0.1839 | 0.1848 | 0.1318 |
| binary-trees | 2.2562 | 2.2484 | 5.2604 | 0.1316 | 0.1319 | 0.1324 |
| mandelbrot | 2.0904 | 2.1613 | 1.4471 | 0.2353 | 0.2363 | 0.2242 |
| revcomp | 0.3432 | 0.3376 | 0.3877 | 0.3294 | 0.3209 | 0.1007 |
| k-nucleotide | 2.1686 | 2.2007 | 3.2703 | 1.0626 | 1.0321 | 2.0961 |
| regex-redux | 1.1443 | 1.0993 | 1.0983 | 1.8041 | 1.7912 | 0.6279 |
| nbody | 12.1757 | 12.1434 | 10.8545 | 9.5951 | 9.5682 | 0.2917 |
| spectralnorm | 70.2471 | 72.7546 | 24.0414 | 7.2696 | 7.2505 | 1.5484 |
| fannkuch | 3.8722 | 3.9390 | 3.2040 | 0.2427 | 0.2402 | 0.2399 |

## SBCL kernel medians and startup view

Kernel is in-process timed work, while wall includes process startup, loading and driver overhead. The wall-minus-kernel column is an approximate SBCL overhead, not a measured Bender startup cost; Bender-wall/SBCL-kernel is a secondary mixed-boundary view, not a startup-adjusted Bender measurement.

| Program | sbcl kernel | sbcl wall−kernel | core kernel | core wall−kernel | best kernel | best wall−kernel | native wall / best kernel |
|---|---:|---:|---:|---:|---:|---:|---:|
| fasta | 0.1143 | 0.0696 | 0.1131 | 0.0717 | 0.0914 | 0.0404 | 26.05 |
| binary-trees | 0.0875 | 0.0442 | 0.0883 | 0.0436 | 0.0916 | 0.0408 | 57.45 |
| mandelbrot | 0.1749 | 0.0604 | 0.1752 | 0.0611 | 0.1610 | 0.0632 | 8.99 |
| revcomp | 0.2674 | 0.0621 | 0.2625 | 0.0584 | 0.0519 | 0.0488 | 7.47 |
| k-nucleotide | 0.9868 | 0.0758 | 0.9760 | 0.0562 | 2.0478 | 0.0483 | 1.60 |
| regex-redux | 1.7434 | 0.0608 | 1.7369 | 0.0543 | 0.5764 | 0.0515 | 1.91 |
| nbody | 9.5368 | 0.0583 | 9.5118 | 0.0565 | 0.2417 | 0.0500 | 44.91 |
| spectralnorm | 7.1707 | 0.0988 | 7.1763 | 0.0742 | 1.5012 | 0.0472 | 16.01 |
| fannkuch | 0.1928 | 0.0498 | 0.1931 | 0.0471 | 0.1927 | 0.0472 | 16.63 |

## Bender wall / SBCL wall ratios and 95% bootstrap intervals

| Program | source / best | source / shipped | plain / best | plain / shipped | native / best | native / shipped |
|---|---:|---:|---:|---:|---:|---:|
| fasta | 10.40 [10.12–10.84] | 7.45 [7.13–7.68] | 10.13 [9.86–10.59] | 7.26 [6.95–7.50] | 18.06 [17.37–18.70] | 12.94 [12.31–13.24] |
| binary-trees | 17.05 [16.75–17.64] | 17.14 [14.52–17.86] | 16.99 [16.67–17.44] | 17.08 [14.46–17.47] | 39.74 [39.42–41.22] | 39.96 [33.58–41.71] |
| mandelbrot | 9.32 [8.97–11.25] | 8.88 [8.55–9.29] | 9.64 [9.30–11.64] | 9.18 [8.91–9.54] | 6.45 [6.22–7.72] | 6.15 [5.90–6.51] |
| revcomp | 3.41 [2.65–4.37] | 1.04 [1.00–1.15] | 3.35 [2.59–4.39] | 1.02 [0.98–1.14] | 3.85 [2.97–4.98] | 1.18 [1.09–1.23] |
| k-nucleotide | 1.03 [0.99–1.11] | 2.04 [1.96–2.19] | 1.05 [0.98–1.08] | 2.07 [1.95–2.14] | 1.56 [1.50–1.63] | 3.08 [2.97–3.22] |
| regex-redux | 1.82 [1.76–1.99] | 0.63 [0.61–0.69] | 1.75 [1.72–1.79] | 0.61 [0.60–0.62] | 1.75 [1.70–1.76] | 0.61 [0.61–0.61] |
| nbody | 41.74 [41.13–44.35] | 1.27 [1.25–1.29] | 41.63 [41.18–44.30] | 1.27 [1.25–1.30] | 37.21 [36.73–39.28] | 1.13 [1.12–1.14] |
| spectralnorm | 45.37 [44.78–45.51] | 9.66 [9.52–9.71] | 46.99 [46.80–47.42] | 10.01 [9.93–10.15] | 15.53 [15.44–15.68] | 3.31 [3.27–3.35] |
| fannkuch | 16.14 [15.94–16.30] | 15.96 [13.31–16.39] | 16.42 [15.98–16.85] | 16.23 [13.57–16.73] | 13.36 [13.19–13.63] | 13.20 [10.97–13.75] |

## Ranked gap table

Sorted by native Bender / SBCL-best wall ratio, largest first. Binary-trees native registration is refused; its native-labelled image did not activate executors.

| Rank | Program | Native / SBCL-best wall [95% CI] |
|---:|---|---:|
| 1 | binary-trees | 39.74 [39.42–41.22] |
| 2 | nbody | 37.21 [36.73–39.28] |
| 3 | fasta | 18.06 [17.37–18.70] |
| 4 | spectralnorm | 15.53 [15.44–15.68] |
| 5 | fannkuch | 13.36 [13.19–13.63] |
| 6 | mandelbrot | 6.45 [6.22–7.72] |
| 7 | revcomp | 3.85 [2.97–4.98] |
| 8 | regex-redux | 1.75 [1.70–1.76] |
| 9 | k-nucleotide | 1.56 [1.50–1.63] |

## Activation proof

Telemetry-enabled native images were run at small size with BENDER_NO_PROFILE=1, with byte-exact output checks. JSON profiles list top native executors (and their entries); the complete generated executor inventories are retained alongside the profiles as `*-executors.json`. Small-input counts establish activation only, not performance-size coverage.

| Program | Native entries | Profile |
|---|---:|---|
| fasta | 59642 | [fasta](sbcl-parity-baseline-evidence/profiles/fasta.json) |
| binary-trees | 0 | [binary-trees](sbcl-parity-baseline-evidence/profiles/binary-trees.json) |
| mandelbrot | 44779 | [mandelbrot](sbcl-parity-baseline-evidence/profiles/mandelbrot.json) |
| revcomp | 20441 | [revcomp](sbcl-parity-baseline-evidence/profiles/revcomp.json) |
| k-nucleotide | 40218 | [k-nucleotide](sbcl-parity-baseline-evidence/profiles/k-nucleotide.json) |
| regex-redux | 33 | [regex-redux](sbcl-parity-baseline-evidence/profiles/regex-redux.json) |
| nbody | 13102 | [nbody](sbcl-parity-baseline-evidence/profiles/nbody.json) |
| spectralnorm | 6118 | [spectralnorm](sbcl-parity-baseline-evidence/profiles/spectralnorm.json) |
| fannkuch | 25246 | [fannkuch](sbcl-parity-baseline-evidence/profiles/fannkuch.json) |

## Fairness and limitations

- Fannkuch n=10 and nbody n=5,000,000 are below CLBG sizes. Input-based workloads use the 400000 fixture.
- As documented in the [fairness table](../../bench/benchmarksgame/README.md#fairness-stance-per-program): binary-trees uses cons cells versus Bender two-slot arrays; fasta uses slab buffering versus a single big array; nbody and spectralnorm differ in array representation; as-shipped revcomp and k-nucleotide use character streams versus Bender byte buffers; regex-redux uses a hand matcher versus PEG. No documented algorithm mismatch for fannkuch or mandelbrot. SBCL-best also changes declarations, safety and/or I/O; see the table for each program.
- Builds, profile and timed trials were performed on the same native-enabled runtime. Native telemetry is enabled, so instrumentation may affect timings. Native executors are not equivalent to full native compilation.
- All four measurement roots pass `audit-tuple-comparison.py`; preflight covered all 54 program/arm combinations. Small smoke covered 162 checked runs. `git diff --check` passed. Evidence is machine-local and is not a self-contained portable audit archive.

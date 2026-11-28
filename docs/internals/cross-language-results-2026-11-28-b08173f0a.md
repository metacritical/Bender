# Cross-language benchmark refresh, 2026-11-28 (HEAD b08173f0a)

**AI-authored measurement and report.** Isolated `git archive HEAD` build with native executors, 7 arms (bender-plain, bender-native, sbcl-best, sbcl, C, Rust, Node), all nine perf workloads. All outputs passed frozen perf oracles. The gitignored input was copied and SHA-256 matched `expected/perf/input.400000.fa.sha256` (`e625b0d3c6a3a83de6a9ba2b38c31010494539375c09096359e4286f56beaee0`). Five paired alternating trials plus warm-up, one retry per flagged pair, 1 Hz sampling. Runner reports original attempts, not retries. Artifacts: `/private/tmp/janet-bench.H6zCPP4e/results`; detached runner PID 16534.

Ratios are paired median wall-time ratios, smaller is faster; best Bender arm is chosen per program. Historical references are d3ad955ad (Nov 25) and 7b2708b18 (Nov 28); results from different sessions are not controlled comparisons.

| Program | Best now | / SBCL-best Nov 25 | Nov 28 prior | Now | / C Nov 25 | Nov 28 prior | Now |
|---|---|---:|---:|---:|---:|---:|---:|
| fasta | bender-plain | 10.35 | 9.80 | 10.78 | 10.44 | 9.79 | 14.40 |
| binary-trees | bender-plain | 16.72 | 15.40 | 16.41 | 7.43 | 7.91 | 8.06 |
| mandelbrot | bender-native | 9.28 | 3.93 | 4.70 | 11.56 | 5.08 | 6.29 |
| revcomp | bender-plain | 2.70 | 2.59 | 3.96 | 1.85 | 1.85 | 2.12 |
| k-nucleotide | bender-plain | 1.13 | 1.11 | 1.01 | 10.43 | 10.34 | 10.37 |
| regex-redux | bender-native | 1.72 | 1.77 | 1.77 | 0.79 | 0.82 | 0.80 |
| nbody | bender-native | 40.95 | 37.32 | 39.28 | 49.92 | 44.81 | 48.52 |
| spectralnorm | bender-native | 19.19 | 15.53 | 15.60 | 26.98 | 20.71 | 21.39 |
| fannkuch | bender-native | 13.65 | 13.17 | 14.23 | 20.97 | 17.26 | 19.14 |
| Geometric mean | — | 7.65 | 6.58 | 7.19 | 8.99 | 7.73 | 8.59 |

**Load caveat:** quiet check skipped; all 108 attempts including warm-ups and retries were flagged. One-minute load averaged at pair boundaries ranged 2.78–30.05, with a spike during spectralnorm; one-minute load observed independently reached 30.45. Comparisons, particularly small differences, are load-affected. The runner sampled other processes and recorded per-pair load; all seven arms were output-validated. The faster shipped SBCL arm on some programs does not change the fixed sbcl-best anchor definition.

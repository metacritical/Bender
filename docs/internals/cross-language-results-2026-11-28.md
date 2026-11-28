# Cross-language benchmark refresh, 2026-11-28 (Bender arms)

**AI-authored measurement and report.** Produced by `bench/benchmarksgame/compare-languages.py` at Bender HEAD `7b2708b18` (built from `git archive HEAD` with `make -j4 NATIVE_EXECUTORS=1` in `/private/tmp/xlang-1795856715`). Arms: bender-plain, bender-native, plus sbcl-best and c as same-session anchors; all nine programs at perf size, 5 alternating pairs plus warm-up. Every arm's output was validated against `bench/benchmarksgame/expected/perf`. Compared against the first table (`cross-language-results-2026-11-25.md`, HEAD `d3ad955ad`). Intervening perf commits: native shift lowering (940521506), attach probe at frame transitions (f4a72e90a), GC page-lookup reuse (3c5b8de50), same-page barrier exit (8a69eed96), strict isolation fix (9038e2fb7), inline bump allocation (7b2708b18). Native division is default-off (16518cfbe) and not in these numbers.

## Best Bender arm versus anchors (before → after)

| Program | Best arm (now) | Bender s (now) | Bender / SBCL-best before | Bender / SBCL-best now | Bender / C before | Bender / C now |
|---|---|---:|---:|---:|---:|---:|
| nbody | native | 10.80 | 40.95 | **37.32** | 49.9 | 44.8 |
| spectralnorm | native | 24.08 | 19.19 | **15.53** | 27.0 | 20.7 |
| binary-trees | plain | 2.00 | 16.72 | **15.40** | 7.4 | 7.9 |
| fannkuch | native | 3.18 | 13.65 | **13.17** | 21.0 | 17.3 |
| fasta | plain | 1.35 | 10.35 | **9.80** | 10.4 | 9.8 |
| mandelbrot | native | 0.91 | 9.28 | **3.93** | 11.6 | 5.1 |
| revcomp | plain | 0.35 | 2.70 | **2.59** | 1.9 | 1.9 |
| regex-redux | plain | 1.13 | 1.72 | **1.77** | 0.8 | 0.8 |
| k-nucleotide | plain | 2.50 | 1.13 | **1.11** | 10.4 | 10.3 |

Geometric mean over all nine programs: best Bender / SBCL-best **7.66 → 6.58**; Bender / C **9.00 → 7.73**. Over the five-program subset used in the first table (binary-trees, mandelbrot, nbody, spectralnorm, fannkuch): / SBCL-best **17.5 → 13.6**, / C **18.9 → 14.5** (the first table's published figures were 17.9 and 19.3; these are recomputed from its rounded per-program ratios). The runner's own all-nine summary: bender-plain 8.49 / 9.98, bender-native 6.91 / 8.18 (SBCL-best / C).

Notes: mandelbrot native is the clear win (9.3 → 3.9). Spectralnorm and nbody native improved moderately. Native is slower than plain on fasta, binary-trees, revcomp and k-nucleotide (e.g. fasta 1.63 s native vs 1.35 s plain; binary-trees 2.03 vs 2.00), so the best arm there is plain. Binary-trees did not improve measurably against C despite inline bump allocation (7.4 → 7.9 within noise; CI [6.9, 8.6]). Some changes are within noise: regex-redux, revcomp, fannkuch.

## Load caveat

The machine was not quiet. The quiet pre-check failed, so the run used `--skip-quiet-check` under the user-approved contamination-guard policy (paired alternating arms, 1 Hz sampling, flagged pairs re-run once). Every pair was flagged (other processes above 15% CPU: the c0ntext engine, a browser renderer, Terminal); 1-minute load average was about 4–5 throughout. Treat absolute times and small differences as load-affected; anchors (sbcl-best, c) ran in the same session, so ratios are more trustworthy than medians. The run needed the gitignored `expected/input.400000.fa` copied into the archive (SHA-256 verified against the frozen hash), and a minimal git repo in the archive so the runner could record HEAD.

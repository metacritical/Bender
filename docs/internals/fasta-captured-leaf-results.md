# FASTA captured-leaf benchmark results

**AI-authored results report.** This report synthesizes the validated captured-state leaf artifacts; the user directed the scope and decision. No production source is edited by this report.

## Scope and decision

The implementation under test is the narrowly admitted captured numeric-state FASTA leaf. It remains **opt-in and default-off**. The correctness scope is only the reviewed leaf predicate and its live per-instance state; this is not evidence for arbitrary captured closures, arbitrary `setu` bodies, or a general native-capture promotion.

The predeclared promotion rule was feature-on/feature-off median ratio `<= 0.95` (at least 5% faster), with a favorable paired bootstrap interval. The nine-pair FASTA result has median ratio **0.95655** (about 4.35% faster), so it misses the `<= 0.95` / `>=5%` threshold even though its 95% bootstrap interval is favorable. Therefore retain the implementation as opt-in, but **do not enable it by default**. The temporal and startup controls show no drift signal; because spectralnorm used byte-identical arms, it is not a direct feature-off/on unrelated-workload non-regression test.

## Independent implementation reviews

Two independent reviews were completed before interpreting timings:

* **Stage A (generator/model review):** `test/suite-native-captured-state-stage-a.sh` checks the generated executor model, exact capture-word handling, one state store, before/after capture instrumentation, negative-offset guard, and forced VM-exit shape; it compiles and runs `test/native-captured-state.c`.
* **Stage B (integration review):** `test/suite-native-captured-state.sh` checks unset/off byte identity, on-mode admission, generation-1 exclusion, generated guard/commit structure, differential execution with and without telemetry, retire-census and admission harnesses, and the N=1000 FASTA output plus captured-commit assertion. The strict-FP portable/non-nanbox/sanitizer matrix is `test/suite-native-captured-state-matrix.sh`.

These are separate correctness reviews, not performance evidence. The timed artifacts were produced with telemetry disabled; telemetry was used only for a non-timed assertion run.

## Provenance and validity

The valid, immutable provenance root is:

```
/private/tmp/captured-benchmark-v2-20261123T215502Z
```

The earlier **v1 provenance root is invalid and quarantined**; it must not be used for claims or comparisons. The historical v2 evidence recorded base commit `f42bc2a24e8ca6ec3c4de4e04c5f97a9449056ae` in `source.commit`; it does not describe the current HEAD and is retained only as source-bound benchmark evidence for that snapshot.

Correctness proof artifacts report identical outputs for A and B:

* N=1000: SHA-256 `62d1e8d0df7938d2aefda9a37887e0389231ea72c099c29a51afb6edca1bdc73`, 10,245 bytes.
* N=2000: SHA-256 `f14a5b3846d8a463e4335a5432671df66737f5da6ebd9365b6a6f0e78901ec42`, 20,411 bytes.

The binary proof hashes are A `6671250d9ed90de965596fc7e986fbefbcfa80d23c0224ba8c93f7d5455e839e` and B `c97e4e6f0f002b9eeeda1b08552ab67ca5998770d1282d80986b3b5f7510470c`. Sizes are 2,231,960 bytes (A) and 2,232,104 bytes (B). Generated `native.c` sizes are 133,495 bytes (A) and 141,474 bytes (B); these are artifact diagnostics, not a promotion criterion by themselves. Build logs prove the expected executor difference (`gen-random` is present only in B) and preserve the generated native source.

## Primary FASTA timing (N=700000)

A is feature-off and B is feature-on. Warmups: three per arm. Nine balanced paired rounds used order `AB, BA, BA, AB, AB, BA, AB, BA, AB`. Times below are nanoseconds; ratio is B/A.

| Pair | A (off) | B (on) | B/A |
|---:|---:|---:|---:|
| 1 | 1,352,401,625 | 1,293,984,791 | 0.956805 |
| 2 | 1,352,003,291 | 1,296,730,292 | 0.959118 |
| 3 | 1,350,737,167 | 1,288,841,000 | 0.954176 |
| 4 | 1,350,073,500 | 1,291,419,208 | 0.956555 |
| 5 | 1,350,531,542 | 1,297,311,625 | 0.960593 |
| 6 | 1,382,996,750 | 1,300,434,958 | 0.940302 |
| 7 | 1,370,949,959 | 1,343,989,584 | 0.980335 |
| 8 | 1,370,134,500 | 1,309,455,625 | 0.955713 |
| 9 | 1,380,900,917 | 1,304,212,667 | 0.944465 |

The median of the nine raw ratios is **0.95655**. The paired geometric-mean ratio in `timing/paired-results.json` is **0.9563932574**. The deterministic 10,000-resample paired bootstrap (seed `20261123`, nearest-order-statistic percentile) gives a 95% geometric-mean CI of **[0.949980, 0.963676]**. The timing record is marked `failed_no_control` / `promotion: false` because the primary artifact does not contain a direct unrelated feature-off/on workload. The later identical-binary temporal control characterizes host/order drift but does not fill that requirement; this is not a promotion pass.

## Control-v2 results

`control-v2` is the independent temporal/control artifact. Its spectralnorm arms are an **identical-binary control** (binary SHA-256 `09ef639863015757c5f1e3d49e967addb26c6652d788f3ecec3eec89faa2c480`). With N=2000 and nine paired rounds, the B/A geometric mean is **0.999247**, bootstrap 95% CI **[0.995268, 1.003374]**: no temporal regression signal.

The startup N=1 FASTA table likewise shows no startup regression:

| Measure | A (off) | B (on) | B/A geometric mean | 95% bootstrap CI |
|---|---:|---:|---:|---:|
| Startup wall time (ns) | median 5,638,750 | median 5,601,208 | 0.998766 | [0.993245, 1.004796] |

The retained-all-samples startup median is 5,630,104 ns. Because this is below 20 ms, the control harness explicitly makes no promotion inference from startup. Control-v2 is `control_only` and `promotion: false` by design.

## Tests and limitations

Exact focused tests are the Stage A, Stage B, and matrix scripts named above, plus the generated C harnesses they invoke. The captured implementation also has the repository's ordinary test coverage, but this report does not claim a new full-umbrella run. **Meson was unavailable**, and there is no dedicated CI workflow for this benchmark; those are verification caveats. The benchmark harness is opt-in rather than wired into the default full test umbrella.

Build-time numbers are not a performance conclusion: the recorded A/B build times differ (`real 0.84 s` versus `0.37 s`), and build caching, compiler scheduling, and generated-source volume make them non-comparable to steady-state FASTA execution. Treat them only as provenance diagnostics.

## Final disposition

Keep the AI-authored captured-leaf implementation available behind its explicit opt-in switch and default it off. The implementation and controls are correct within the reviewed scope, outputs and commit evidence are preserved, and startup/control-v2 show no regression. Do not turn it on by default until a valid controlled run meets the predeclared median `<=0.95` criterion and all other promotion gates are rerun under an available build/CI configuration.

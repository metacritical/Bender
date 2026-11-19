# Guarded Mandelbrot AOT residency: independent comparison

AI-authored audit and measurement under user direction. Sol agent implemented the experimental AOT region; this agent independently reviewed source, linked assembly, hashes, parity and measured frozen binaries. [Preregistered protocol](protocol.md), [raw observations](raw.jsonl), [analysis](analysis.json), [builder manifest](../mandel-residency-cohort/manifest.json), [proof](../mandel-residency-proof.md), and [verification](../mandel-residency-cohort/verification.md) contain full evidence. No commits or pushes. This is an exact-bytecode experimental opt-in, not a general Mandelbrot optimization or a default production recommendation.

## Controlled comparisons

60 balanced blocks per workload, five arms, 600 sequential timed full processes, plus one warmup each; each observation checked output SHA-256 and return status, with no build overlap after freeze. macOS `/usr/bin/time -l` provides whole-process retired instructions and cycles; wall clock includes startup, wrapper, output and all scaffolding. Ratios are paired geometric arm/reference, fixed-seed 10,000 block-bootstrap 95% intervals. All native arms use the same image/runtime, strict floating flags and polling/telemetry; Bender guard and resident share identical bounded eligibility and capture guard. SBCL 2.6.10 references were freshly compiled from AI-authored translation; primary noninline disassembly contains explicit `FDEFN MANDEL-ITER` loads and indirect calls in both drivers; inline is secondary.

| N=1600 workload, arm | Median wall ms | Median instructions (billions) | Median cycles (billions) |
|---|---:|---:|---:|
| PBM split | 764.20 | 14.395 | 2.432 |
| PBM guard-only | 742.21 | 11.477 | 2.360 |
| PBM resident | 672.48 | 12.460 | 2.132 |
| PBM SBCL noninline | 231.05 | 1.622 | 0.729 |
| PBM SBCL inline | 208.41 | 1.421 | 0.654 |
| Recurrence split | 707.93 | 13.389 | 2.246 |
| Recurrence guard-only | 681.29 | 10.471 | 2.166 |
| Recurrence resident | 619.02 | 11.457 | 1.962 |
| Recurrence SBCL noninline | 210.57 | 1.374 | 0.658 |
| Recurrence SBCL inline | 188.41 | 1.144 | 0.600 |

| Contrast | PBM wall ratio [95% CI] | Recurrence wall ratio [95% CI] | PBM instructions ratio | PBM cycles ratio |
|---|---:|---:|---:|---:|
| guard / split | 0.976 [0.961, 0.991] | 0.957 [0.941, 0.973] | 0.7975 | 0.9722 |
| resident / split | 0.888 [0.871, 0.906] | 0.877 [0.864, 0.892] | 0.8656 | 0.8785 |
| resident / guard | 0.909 [0.895, 0.925] | 0.916 [0.898, 0.938] | 1.0854 | 0.9036 |
| split / SBCL noninline | 3.235 [3.155, 3.306] | 3.294 [3.185, 3.390] | 8.8581 | 3.3252 |
| resident / SBCL noninline | 2.872 [2.781, 2.957] | 2.889 [2.790, 2.980] | 7.6677 | 2.9211 |

Full counter intervals and recurrence ratios are in analysis.json. The resident arm retired **more** instructions than guard yet used fewer cycles and less wall time here: this cannot be explained by instruction totals alone or by assuming all frame traffic vanished. Median differences are not the same estimator as paired geometric ratios.

Primary gap fraction is ratio of paired mean wall differences `(split - resident)/(split - SBCL noninline)`: PBM **0.162 [0.134, 0.188]**, recurrence **0.175 [0.151, 0.197]**, bootstrap on complete blocks. Split-to-SBCL mean gap denominators were 536.9 ms [527.1, 547.6] and 503.5 ms [492.4, 515.0]. These are local full-process gap reductions under matched inputs, not percentages of runtime mechanisms or general Bender/SBCL gaps. No additive attribution; intervals do not include systematic thermal, compiler, runtime or inter-machine uncertainty. SBCL inline/split is secondary and values are in analysis.json.

## Inputs, scaffold and activation

Full PBM exact N200 and N1600 outputs verified for every Bender/SBCL arm; checked-in N200 SHA `976104...472d5`, prior N1600 SHA `b170aa...e9d1`. Recurrence uses the same source-level y-then-x grid, `(2.0*y)/n - 1.0`, `(2.0*x)/n - 1.5`, identical arithmetic grouping and escape condition; it sums returned counts rather than packing/writing PBM. All arms output `952474\n` for N200 and `60935816\n` for N1600. SBCL uses its compiled Lisp loop and function-call convention; Bender uses its own outer interpreted/native driver and calls. These fresh-process recurrence observations isolate output packing but include grid computation, call/loop scaffolding, runtime and startup, so they are not naked inner-loop timers.

Separate measured-N instrumentation reports 2,560,000 PC0 entries each workload, 306,388/306,323 generic resumes, and 56,594,233/56,597,238 region visits for guard **and** resident. The region does not cover generic resumes after interrupt. Exact bytes and hashes for every measured arm were independently verified; successful per-trial output digests are in raw.jsonl. Instrumentation is not timed.

## Semantics and actual linked code

The exact 23-word bytecode witness and metadata check reject other definitions. PC0 region guard requires numeric finite coordinates in [-2,2]; at every head the live capture is validated/read, with 0..INT32_MAX numeric bound; refusal resumes generic L4 after the original capture read. A continuing iteration's squared magnitude <=4 bounds subsequent arithmetic safely below overflow, while integer index stays exactly representable; arithmetic order and strict FP contraction setting match the original. Resident publishes all 11 slots before environment validation, polling, exits and generic transfer. Arbitrary PCs use generic resume. `bender_native_poll` preserves its original call, quantum semantics and interrupt PC. Review identified no unresolved semantic blocker within the stated assumptions; it is not a proof for arbitrary platform modes or all workloads. The corrected five-mode differential tests cover exact slot payloads, poll snapshots, PCs, counters, census, alias/mutation and exceptional inputs (716 comparisons/mode); prior PC0 portable harness header-layout error was corrected and prior matrix rerun, as documented in verification.

Independent linked ARM64 inspection of uninstrumented PBM resident `_nx_1_pc0`: `0x100001d68..1da4` carries zi/zr/index in FP registers through arithmetic; `1dac..1dc4` publishes frame slots, `1dd0` calls real poll, `1dd4..1de8` shuffles ABI-preserved FP lanes, and `1df4` loops. At `1cb4..1ccc` slots are republished before environment validation; `1d0c` calls `bender_env_valid`, capture is re-read at `1d38`. `ci` is reloaded from C stack at `1d10`; prologue/ABI preserves FP registers. Thus loop-carried state is register-resident across poll, **with mandatory VM-frame stores and ABI spill/reload**, not memory-free. Guard-only linked arithmetic stores intermediates and state to frame at `1d34..1d74`, then calls poll at `1d80`; compiler scheduling/layout and telemetry differ as well, so the resident/guard contrast is not an isolated memory-traffic cost.

Native generated source sizes split/guard/resident PBM 23,438/26,344/26,948 bytes; Mach-O `__text` 688,656/688,940/689,240 bytes. Recurrence `__text` 696,256/696,540/696,840. Growth is static code, not dynamic work. Full logs and proof obligations remain in linked artifacts; no claim that benchmark parity proves arbitrary semantic equivalence.

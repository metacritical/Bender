# Deferred poll-seam publication: experimental PBM contrast

AI-authored measurement under user direction. This is **not a production recommendation**: the opt-in assumes same-thread synchronous observers only and does not establish a general contract for asynchronously inspected running frames. Parent authorized timing after frozen gates. The unchanged [manifest](../aot-deferred-region-evidence/manifest.json) carries `cleared_for_timing:false` from before that authorization. See the predeclared [protocol](protocol.md), [raw trial records](raw.jsonl), [analysis](analysis.json), and [profile analysis](profile-analysis.json). Eager and deferred use the same image/runtime/strict-FP settings; both hashes and native hashes matched, and independent N200/N1600 full PBM parity passed. Separate untimed measured-N probe binaries/logs (not timed) showed identical **2,560,000 PC0 entries, 306,388 resumes, and 56,594,233 region visits**.

24 sequential balanced AB/BA blocks, one warmup per arm; each observation verified executable hash, full output digest, exit status and `/usr/bin/time -l` counters. Parent monotonic wall is fresh-process inclusive. Bootstrap intervals are 10,000 seeded block resamples, conditional on this machine/session.

| Metric | Eager median | Deferred median | Deferred/eager paired geometric ratio [95% CI] |
|---|---:|---:|---:|
| Wall | 664.67 ms | 644.81 ms | **0.9771 [0.9540, 1.0038]** |
| Retired instructions | 12.247 B | 12.199 B | 0.99617 [0.99596, 0.99636] |
| Cycles | 2.108 B | 2.041 B | 0.96758 [0.96375, 0.97122] |

The paired **mean eager-minus-deferred** wall difference is **14.81 ms [−5.46, 32.60]**. The interval includes zero: the observed whole-program wall improvement is **inconclusive** at this resolution, despite a lower cycle count. Median subtraction is not the same estimator. This measures a program-level intervention affecting code shape, register allocation, publication and spill behavior; it does **not** isolate an invariant cost of the removed stores. The prior SBCL inline 212.64 ms is historical context only, not same-session paired data.

## Linked behavior and residual profiles

In eager linked PC0 `0x100001de8..0x100001e00` writes VM-frame slots before the poll call at `1e14`. Deferred calls poll at `1e08`, branches on the result, then writes VM slots at `1e20..1e38` on the firing path; it also has a C-stack spill at `1dd0` and reload at `1e18`. Publication before live captured-environment reads and all exits remains required. These are static linked paths, not evidence that omitted stores caused all observed cycle changes.

Four sequential output-checked Time Profiler launches in eager/deferred/deferred/eager order; running first-frame samples, per trace:

| Category | eager 1 / 651 | eager 2 / 664 | deferred 1 / 623 | deferred 2 / 623 |
|---|---:|---:|---:|---:|
| PC0 poll-seam range | 21 | 15 | 5 | 9 |
| out-of-line poll helper | 67 | 89 | 88 | 67 |
| VM outer | 156 | 162 | 140 | 137 |
| other PC0 mixed | 163 | 157 | 145 | 174 |
| generic resume | 48 | 61 | 68 | 66 |
| TLS ambiguous | 55 | 44 | 52 | 48 |
| native transition | 56 | 58 | 72 | 61 |

Remaining runtime, capture helper and unresolved samples are retained in profile-analysis.json and raw XML. Each arm uses its own ASLR-normalized linked PC range, and deferred seam includes firing-branch stores. Samples are sparse statistical snapshots, not durations; different sample denominators, mixed PC ranges and loop-layout differences preclude converting these counts into attributable milliseconds. No production changes, commits or pushes by the measurement agent.

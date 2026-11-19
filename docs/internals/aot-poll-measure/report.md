# Failclosed-v2 poll visibility: matched measurement and residual profile

AI-authored independent measurement under user direction. The superseded v1 cohort was not timed; the parent explicitly cleared only corrected v2 after Luna's independent review and Sol's build/gate stop. See [clearance](clearance.md), original unchanged [v2 note](../aot-poll-visible/failclosed-v2.md), preregistered [protocol](../aot-parity-profile/remeasure-protocol.md), [raw](raw.jsonl), [analysis](analysis.json) and [profile analysis](profile-analysis.json). Independent SHA-256 checks matched all four v2 binary hashes and native/image hashes, and each Bender arm independently passed both specified full-output parity inputs before measurement. Parent reported Luna cleared corrected callers; this is not a separate general semantic proof by this measurement agent.

## Matched full-process trials

24 balanced sequential blocks per workload, one warmup per arm, no profiling/build overlap. Every observation recorded full stdout SHA-256, status, process-inclusive parent-clock wall and macOS `/usr/bin/time -l` instructions/cycles. Pairs share image, runtime, FP flags, polling/telemetry; only opt-in visibility emission differs. SBCL inline FASL/executable are pinned from prior study; no equivalent SBCL reduction was claimed. The unrelated reduction uses an existing branch-weighted scalar-loop fixture, 1,000,000 iterations repeated 32 times, with fixture initialization and output included.

| Workload/arm | Median wall | Median retired instructions | Median cycles |
|---|---:|---:|---:|
| PBM control | 678.16 ms | 12.457 B | 2.128 B |
| PBM visible | 634.52 ms | 11.560 B | 1.991 B |
| PBM SBCL inline | 212.64 ms | 1.422 B | 0.653 B |
| Reduction control | 198.12 ms | 4.139 B | 0.606 B |
| Reduction visible | 179.26 ms | 3.757 B | 0.545 B |

Visible/control paired geometric ratios, 10,000 seeded block-bootstrap 95% intervals: PBM wall **0.922 [0.901, 0.942]**, instructions **0.9279 [0.9276, 0.9283]**, cycles **0.9359 [0.9303, 0.9426]**; reduction wall **0.889 [0.819, 0.944]**, instructions **0.9080 [0.9075, 0.9087]**, cycles **0.9012 [0.8857, 0.9158]**. Intervals quantify block resampling in this session, not machine-to-machine uncertainty. Reduction wall has a comparatively broad interval.

PBM paired mean wall difference control minus visible was **55.80 ms [38.83, 74.59]**; ratio of paired mean differences `(control-visible)/(control-SBCL inline)` was **11.70% [8.30%, 15.23%]**, with control-to-SBCL mean denominator 477.11 ms [465.14, 492.35]. Reduction mean difference was 27.30 ms [10.03, 53.40]; no cross-language gap fraction is available. These are whole-process local contrasts, not additive shares of internal costs. Median subtraction and paired mean difference are different estimators. PBM visible/SBCL inline geometric wall ratio 2.907 [2.800, 3.004].

Instrumented measured-size probes in the frozen manifest show PBM 2,560,000 PC0 entries, 306,388 resumes, 56,594,233 region visits in both arms; unrelated reduction 37 PC0 entries and 160,804 resumes in each. Candidate emitted PC0 and resume clones include poll view, but the manifest does not count dynamic nonnull-view versus fallback decisions; residual profile corroborates a changed hot path rather than proving an exact hit rate. Each generated view is initialized and failed accessor status forces fallback, per v2 proof.

## Residual exclusive running-PC samples

After timing, four serial output-checked xctrace Time Profiler launches used regular-file stdout. Samples below are mutually exclusive first frames; sample weights are not CPU durations and not additive milliseconds. Per-trace denominators and address categories are in profile-analysis.json. Trace order was control/control/visible/visible, not randomized, so temporal/system effects are a limitation.

| Category | control 1 (n=649) | control 2 (n=706) | visible 1 (n=624) | visible 2 (n=614) |
|---|---:|---:|---:|---:|
| `run_vm` outer/dispatch | 144 (22.2%) | 152 (21.5%) | 147 (23.6%) | 147 (23.9%) |
| mixed PC0 capture/guard/publication | 121 (18.6%) | 120 (17.0%) | 108 (17.3%) | 107 (17.4%) |
| out-of-line poll helper | 76 (11.7%) | 92 (13.0%) | 0 | 0 |
| inline poll and publication seam | control separately 23 (3.5%) | 36 (5.1%) | 34 (5.4%) | 51 (8.3%) |
| TLS helper | 60 (9.2%) | 45 (6.4%) | 24 (3.8%) | 23 (3.7%) |
| generic resume | 50 (7.7%) | 53 (7.5%) | 56 (9.0%) | 58 (9.4%) |
| native call/transition | 53 (8.2%) | 57 (8.1%) | 67 (10.7%) | 56 (9.1%) |
| FP arithmetic/escape | 41 (6.3%) | 41 (5.8%) | 57 (9.1%) | 49 (8.0%) |

Other PC0, capture helper, runtime/system and unresolved counts remain in raw analysis. Different linked layouts require separately defined address ranges; mixed ranges do not isolate publication and zero samples in a helper do not establish zero calls. Control TLS immediate callers include `bender_native_poll` 33/1; candidate none in these two samples; unwinding may omit immediate frames. Candidate linked PC0 retains initialization/null fallback and actual inline atomic/quantum operations, plus mandatory frame stores. Poll helper disappearance in sampled top PCs is consistent with changed supported hot path, not proof that all observed speedup is pure TLS cost.

Remaining largest recorded visible buckets are VM dispatch/outer and mixed PC0 guard/capture/publication, followed by transition/generic resume; they should motivate independent safety/coverage analysis, not automatic prioritization from percentages. Short traces, sampling bias, startup, code layout and temporal variation limit inference; no sample fractions are converted into recovered milliseconds. No production edits, commits or pushes by measurement agent.

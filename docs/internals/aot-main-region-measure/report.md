# Main-region v1: matched full-PBM result

AI-authored measurement under user direction. **Verdict: main-region v1 (boxed outer region with VM boundaries) is not a win in this cohort.** Frozen control and main-region share image/runtime/flags and proof-resident recurrence. Parent authorized timing after gates; manifest's `cleared_for_timing:false` preserves its preauthorization state. Independent executable/native/probe hashes and full PBM N200/N1600 parity passed; pinned SBCL inline executable/FASL hashes and outputs passed. Instrumented N1600 probes separately verified control known-call stat18=0; candidate stat18=2,560,000, header PC40 entries 1,600, PC45 entries 2,560,000, PC51 entries 2,560,000, PC61 entries 320,000. Probes are untimed. See [manifest](../aot-main-region-evidence/manifest.json), [protocol](protocol.md), [raw](raw.jsonl), [analysis](analysis.json), and [profile analysis](profile-analysis.json).

## 24 balanced paired full-process blocks

One warmup per arm; 24 sequential cyclic/reverse blocks with every output digest, exit and artifact hash checked. Wall includes process startup and PBM output; instructions/cycles are whole-process `/usr/bin/time -l` counters. Intervals are fixed-seed 10,000 paired-block bootstrap percentile intervals, conditional on this session, not cross-machine inference.

| Arm | Median wall | Median retired instructions | Median cycles |
|---|---:|---:|---:|
| Control | 656.30 ms | 12.244 B | 2.093 B |
| Main-region | 677.69 ms | 12.697 B | 2.169 B |
| SBCL inline | 206.40 ms | 1.423 B | 0.650 B |

Main/control paired geometric wall **1.0288 [1.0174, 1.0396]**, instructions **1.03681 [1.03656, 1.03702]**, cycles **1.03340 [1.02917, 1.03710]**. This is a measured regression, not an inconclusive result. Paired mean control-minus-main **−19.10 ms [−26.46, −11.22]**; `(control-main)/(control-SBCL)` is **−4.20% [−5.87%, −2.44%]**, i.e. the same-session whole-process gap widened. The denominator mean is 455.32 ms [447.04, 464.66]. Main/SBCL paired wall ratio **3.244 [3.173, 3.308]**. This gap measure is descriptive, not an additive cost decomposition; SBCL and Bender runtimes/drivers differ. No previous study was pooled.

## Residual CPU profile: where the work moved

Two output-checked CPU Time Profiler launches per arm, alternating control/main/main/control; first-frame `Running` samples only. They are snapshots, not exact durations, and the category boundary distinguishes helper self samples from executor bodies. Full XML and [profile-analysis.json](profile-analysis.json) retain all names, unresolved and TLS callers.

| Exclusive top-PC category | Control 1 / 641 | Control 2 / 644 | Main 1 / 675 | Main 2 / 593 |
|---|---:|---:|---:|---:|
| `run_vm` outer/dispatch | 127 (19.8%) | 135 (21.0%) | 33 (4.9%) | 28 (4.7%) |
| Native call/transition helpers | 61 (9.5%) | 66 (10.2%) | 126 (18.7%) | 90 (15.2%) |
| Main executor `nx_2` (mixed) | 0 | 0 | 55 (8.1%) | 41 (6.9%) |
| Recurrence PC0 (mixed) | 190 | 177 | 174 | 169 |
| Out-of-line poll helper | 87 | 87 | 94 | 72 |
| TLS helper, ambiguous | 55 | 50 | 69 | 67 |

**Yes, `run_vm` samples dropped** as the design intended. More top-PC samples landed in native transition helpers and in the main executor itself. In the candidate traces, `bender_native_known_call_enter` was 12/675 and 12/593; `native_structure_matches` 29/675 and 20/593; `bender_native_trampoline` 30/675 and 27/593. The helper bucket includes more than just the new gate, and TLS samples are separate with ambiguous attribution. Main executor is a mixed body including guards, bookkeeping and boundaries, not a pure div/append sample. PC-level classification of every VM div/append round-trip is not established by these samples, so no numerical portion of the regression is assigned to them. Relative sample shares can change because the denominator and code layout change; they do not yield additive gap milliseconds.

## Dynamic boundary accounting and next hypothesis

Control enters the native recurrence through the interpreted per-pixel `JOP_CALL` path (2,560,000 pixels/calls); instrumented control stat18 confirms no known-call gate. Candidate output-checked probe shows **2,560,000** known-call successes and **2,560,000** main reentries at PC51 after that call, **2,560,000** reentries PC45 after divide boundary PC44, plus **320,000** reentries PC61 after buffer append boundary PC60. Counting one post-call event once, this is **5,440,000** observed per-site handoffs/reentries, about **2.125 per pixel**, versus 2,560,000 per-pixel call entries in control. These are heterogeneous events: a native-frame chain, VM divide boundary, and VM append boundary are not identical-cost transitions; other fallbacks, entry/exit events and per-row paths are excluded. PC51 and known-call success describe the same successful call cycle and must not be added twice. A higher count and transition-helper sample rise are consistent with the regression, but **do not prove transition count alone explains it**; guards, validation, memory traffic, runtime behavior, layout and individual event costs differ.

A plausible path to making a similar outer region competitive is to handle the per-pixel divide and periodic append safely in native code, eliminating those VM boundary round-trips; successful known-call/native returns still have their own costs, and exception, allocation, GC, buffering, bounds and FP behavior require a different proof. That is a high-cost separate intervention, not validated here or a guarantee of speedup. No production edits, commits or pushes by this measurement agent.

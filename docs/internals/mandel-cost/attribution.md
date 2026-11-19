# Controlled Mandelbrot AOT attribution audit

AI-authored experiment under user direction; diagnostic binaries are agent-generated, not production changes. See [protocol](protocol.md), [variant manifest](variants/manifest.json), [builder's verification](variants/verification.json), [raw observations](raw.jsonl), [analysis](analysis.json), and scripts. A first attempt failed during metadata creation, before any process measurements; its empty raw file is preserved. The corrected run completed 64/64 predeclared balanced blocks, 16 arms per block, 1,024 timed full processes, plus 32 parity/warm-up processes. Every timed run exited successfully with the N=1600 PBM digest. N=200 matched checked-in output for all arms. The prior executable SHA-256 matches the earlier study. The benchmark machine is Apple M2 Pro, macOS arm64; output, wrapper and startup are included. No benchmarks or builds were intentionally run concurrently.

All entries below are **paired geometric ratios of the left arm divided by the right arm**. Intervals are 95% block-bootstrap percentile intervals (10,000 seeded resamples). Ratios >1 mean the right arm was faster/used fewer counts; not percentages of a total cost. Intervals are conditional on this session and do not capture systematic thermal drift, order effects beyond balancing, compiler layout, or machine-to-machine variance.

| Contrast | Wall ratio [95% CI] | Instructions ratio | Cycles ratio |
|---|---:|---:|---:|
| rebuilt B / prior | 1.004 [0.992, 1.016] | 1.0001 | 1.0014 |
| wrapper W / guards G | 1.070 [1.056, 1.083] | 1.399 | 1.073 |
| W / cached capture C | 1.039 [1.032, 1.046] | 1.077 | 1.039 |
| W / no poll P | 1.126 [1.107, 1.140] | 1.146 | 1.120 |
| W / local boxed frame F | 0.997 [0.984, 1.009] | 1.032 | 1.000 |
| W / PC0 direct D | 1.215 [1.197, 1.232] | 1.344 | 1.228 |
| W / VM boundary Q | 0.529 [0.522, 0.535] | 0.556 | 0.529 |
| W / native telemetry off Tn | 1.035 [1.021, 1.046] | 1.070 | 1.038 |
| W / combined GCFDPTn | 2.295 [2.260, 2.331] | 3.910 | 2.325 |

Median B wall 0.950 s, instructions 19.316 billion, cycles 2.974 billion; prior 0.948 s, 19.317 billion, 2.972 billion. The rebuild is comparable within measured wall uncertainty, not proven identical. W is a wrapper/clone control, not the original B; B/W wall ratio 1.004, instructions 0.999, cycles 0.999. The combined diagnostic median is 0.407 s, 4.946 billion instructions and 1.279 billion cycles. Q is a reverse intervention: inserting an additional backedge VM exit slows the whole program, not a direct measurement of the unmodified boundary cost.

## Interactions and interpretation

The complete G×C 2×2 contrast gives ratio-of-ratios (GC×W)/(G×C) of 1.033 [1.021, 1.045] wall, 0.974 instructions, and 1.032 cycles. Thus C's standalone wall improvement (W/C 1.039) substantially changes when G is present (G/GC 1.006 [0.996, 1.016]); effects are context-dependent. Wrapper×telemetry ratio-of-ratios is 0.998 [0.980, 1.012] wall. The sparse factorial design does not identify all other interactions or full-factorial marginal effects. See analysis.json for available matched-context effects and all intervals. Do not add individual speedups or assign percentages of the original language gap to these mechanisms.

Independent source-diff inspection against W confirms G removes internal number checks, C caches the actual captured value, P omits polling, F copies an 11-slot boxed frame with exit spills, D directs PC0 to L0, and Q replaces backedge continuation with a VM exit in both clones. Binary/source hashes match manifest; Sol's separate linked-symbol and execution-path checks are in verification.json. Telemetry-off uses build configuration rather than a W native-source text diff. D's surprisingly large difference is an intervention on compiled entry/control-flow shape, **not evidence that executing the original switch every loop iteration costs 21%**; compiler layout and optimization can change hot code. Likewise G/F/P change compiler optimization opportunities, so these are whole-program intervention contrasts, not isolated instruction accounting. F is boxed local-frame residency, not an unboxed numeric kernel.

C assumes captured binding remains stable within an invocation; a mutation witness in verification.json shows divergence. P suppresses interrupt/quantum polling, relaxing semantics. Combined variants containing either inherit these restrictions. Output parity at these sizes cannot establish general semantic equivalence. Guarded G, F, D and Q are diagnostics, not production-ready proofs. Retired instructions and cycles are whole-process macOS time -l counts, not per-function attribution; processor scheduling, background load and wrapper overhead remain limitations. The relative uncertainty values for counters, additional conditional contrasts and full arm medians are in analysis.json.

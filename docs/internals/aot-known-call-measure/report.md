# Known-call matched residual workload

AI-authored measurement under user direction; [protocol](protocol.md) fixed before timing. Parent explicitly cleared the frozen cohort after Luna's conditional re-review and confirmed builds stopped; the separate [clearance](clearance.md) records authorization without altering the pre-clearance manifest. Both frozen binary/source/native hashes matched; output parity and measured-size native stat 18 were independently checked: **0 control, 131,072 known**; every timed process reconfirmed those counts and the full `residual-direct n=4096 reps=32 checksum_bits=41c004c000000000` digest. All 24 balanced AB/BA blocks completed, serially, with one warmup each. [raw.jsonl](raw.jsonl) retains all observations, argv, output hashes, timing-wrapper output and environment metadata. Both arms use the same runtime/flags, private-off, leaf threshold 0, no PGO. This is the residual-direct driver, not a full PBM benchmark; no matched SBCL reference exists.

| Full-process median | Control | Known-call |
|---|---:|---:|
| Wall | 18.473 ms | 17.701 ms |
| Retired instructions | 157.426 M | 159.657 M |
| Cycles | 39.354 M | 38.664 M |

Within-block geometric known/control ratios: wall **0.930 [0.863, 1.000]**, instructions **1.0133 [1.0103, 1.0161]**, cycles **0.968 [0.943, 0.995]**, 95% fixed-seed block bootstrap percentile intervals. The paired **mean** control-minus-known wall difference is **1.615 ms [0.014, 3.505]**, distinct from the 0.772 ms median difference. This short ~18ms process includes startup, source loading, fixture setup, runtime/teardown and measurement wrapper, making wall uncertainty substantial; the lower CI edge is near zero. Instructions increased despite fewer cycles in this run. No gap fraction is possible without matched SBCL. Intervals are conditional on these 24 blocks and not cross-machine guarantees.

## Residual CPU sampling

Four sequential output-checked unprivileged Time Profiler launches, alternating control/known/known/control, trace files and exported XML retained. Exclusive running top-frame samples are very sparse because each target lasts ~18ms: control **16 and 17** samples, known **15 and 16**. Call/transition top-frame counts were control **1/16 and 2/17** versus known **3/15 and 2/16**; TLS separately **1/16 and 4/17** vs **1/15 and 2/16**, with nearest callers in [profile-analysis.json](profile-analysis.json). The individual sample counts are far too small and startup-heavy to establish a call/transition profile delta or rank residual costs. Unresolved samples are 2/16, 2/17, 6/15, 4/16. Native executor PCs are classified as mixed and not attributed exclusively to the call gate. Missing samples are not zero cost, and sample proportions are not additive wall-time recovery.

Both executables are experimental matching source shape with explicit normal descriptor registration; only the demonstrated workload supports these results. Full semantic and test limits, including corrected GC test and ABI rebuild requirements, are in [cohort verification](../aot-known-call-cohort/verification.md). No build, production edit, commit or push by measurement agent.

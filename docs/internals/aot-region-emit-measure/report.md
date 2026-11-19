# Certificate-driven region emitter: matched full-PBM comparison

AI-authored measurement under user direction. The frozen `carried-guard-init-fix` cohort and separate measured-size activation probes are documented in [manifest](../aot-region-emit-evidence/manifest.json); manifest `cleared_for_timing:false` reflects the pre-probe state. Parent explicitly authorized timing once Sol's probes passed and all build/probe work stopped; manifest was not changed by this measurement. The [protocol](protocol.md) was written before observations. All four binary and native-source hashes matched; independently checked complete PBM N200 and N1600 outputs match the oracle. Separate untimed, output-checked N1600 instrumentation reports **2,560,000 PC0 entries, 306,388 generic resumes, 56,594,233 region visits for each arm**. Instrumented binaries were not timed.

24 balanced sequential blocks with four arms, one warmup each, every timed output and executable hash checked. Same image/runtime/strict-FP flags within this cohort; raw order, wrapper stderr and observations are [raw.jsonl](raw.jsonl), analysis [analysis.json](analysis.json). Wall is fresh-process inclusive, `/usr/bin/time -l` counts instructions/cycles. The hand arm is the earlier agent-implemented exact witness, not human authorship. The 24-block bootstrap intervals are local to this machine/session and do not encompass all compiler, placement and system variability.

| Arm | Median wall | Median instructions | Median cycles |
|---|---:|---:|---:|
| Hand resident | 656.12 ms | 12.448 B | 2.108 B |
| Proof guard ±2 | 732.63 ms | 11.537 B | 2.353 B |
| Proof resident ±2 | 651.94 ms | 12.236 B | 2.091 B |
| Proof resident ±2^200 | 651.22 ms | 12.242 B | 2.089 B |

Primary proof-resident/hand paired geometric wall ratio **0.99795 [0.99341, 1.00381]** (95% seeded paired-block bootstrap). Its interval lies wholly within the **preregistered practical equivalence band [0.95, 1.05]**: under that explicitly chosen ±5% margin, this experiment supports practical time-neutrality on this workload. It does **not** show identical execution or zero overhead to arbitrary precision. Instructions ratio **0.98301 [0.98296, 0.98305]**, cycles **0.99286 [0.99161, 0.99406]**; code generation, extra FP mode gate, layout and machine scheduling may all differ.

Secondary wide/±2 proof-resident wall ratio **0.99560 [0.98899, 1.00085]**, instructions **1.00042**, cycles **0.99859**. That is consistent with no practically meaningful wall difference here; same domain coverage on this input does not mean identical code or behavior for all inputs. Proof-guard/hand wall ratio **1.11889 [1.11546, 1.12278]**, instructions **0.92688**, cycles **1.11749**: fewer instructions did not mean lower elapsed time. More intervals appear in analysis.json.

The proof arms include FP-mode eligibility and fallback not present in the hand witness; runtime/FP settings were matched and measured input passed the mode gate. Probe count equality establishes matching observed entries, not global semantic equivalence or proof coverage of other programs. Hand and certificate emitted paths can differ in register allocation and code layout; no per-mechanism cost allocation is warranted. SBCL inline median **212.64 ms** in the prior study is historical context only, not a paired measurement with this cohort or a pooled contrast.

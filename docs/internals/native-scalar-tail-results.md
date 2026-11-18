# Phase 6: extend scalar residency to a bounded pure tail

AI-authored implementation and experiment, user-directed. Basis `c884e53c`. `BENDER_NATIVE_SCALAR_LOOP_TAIL=1` is an opt-in code-generation experiment under the existing scalar loop opt-in; it remains default-off. It does not widen the private ABI.

## Mechanism and proof

The original bytecode remains the only Bender IR. A normal single-backedge scalar loop can keep carried doubles and other proved scalar values through a reachable, forward-only tail of at most 12 original PCs. Distinguish the true latch (poll/resume PC) from the region end (required to be the last definition word). A current whole-definition certificate is rederived and compared canonically. No side entry is allowed into the selected region; every loop-to-tail edge must target the single reachable first tail PC. Unsupported tails preserve the exact prior loop plan. Tail selection requires range and write-tag features inactive (the same strict value-`1` enable policy).

MUST-definition joins and guard inference cover the enlarged original region. Dynamic dirty flags survive iterations; each exit flushes every actually dirty slot from the full modified set, including tail writes and loop writes from earlier iterations. The static loop-carried dirty set remains loop-only. A nonfinite/arithmetic refusal hands the original unexecuted PC to the normal path, as does return after materializing observable state. No arithmetic reordering, new call execution, extra native return, poll shift, or GC/frame contract change. The emitted `#else` for `-DBENDER_NATIVE_SCALAR_LOOP_TAIL=0` is a separately verified original-loop plan.

## Verification

- Independent proof/emitter review found no safety blocker. Its suggestion to reject an unreachable tail entry was implemented before the sealed matrix.
- Ordinary-source linear and branch callers; 13 proof assertions off, 33 on. Exact canonical extent and forged-contract checks; the noncanonical tail-entry fixture falls back to the legacy plan. Both before and after go through the unchanged normal callgraph producer and descriptor publication. Generated tail activation counts refer to actual source functions, not synthetic descriptor cadence.
- Seven exact-state differential configurations: budget 1/2, portable dispatch, non-NaN-box, no interrupt, C kill, ASan/UBSan. The direct comparison observes both final return arms at their real unexecuted PCs and compares all slots; interrupt comparisons preserve backedge PC and boxed frame state. Zero trip, finite/nonfinite and overflow cases pass. Initial test-only fixture loading stalled under startup quantum 1; the test now disables quantum for load and reenables it for explicit cases. Two pre-seal assertions confused the first branch return with the final PC and the generic native epilogue with a VM exit; corrected expectations and failed logs retained. The first benchmark-driver formatting error was fixed before controls or timing.
- C tail-kill active output is byte-identical to scalar-loop-only emission. Generation off with scalar-loop on is byte-identical to the committed baseline for both witnesses. Full native suite: 158 suites, 33,514/33,514, zero skips; 492 default-off golden cases identical; range and write-tag coexistence requests keep the old plan.

## Linked code and experiment

The [sealed protocol](native-scalar-tail-protocol.md) uses identical generated C and normal descriptor coverage; two linked binaries differ by the C tail kill switch. Disassembly confirms resident values can feed the epilogue directly, avoiding the generic epilogue's repeated boxed type checks/reloads on the successful resident transition. Required final stores and generic fallback remain, and added entry guards and alternate materialization code increase parsed instruction bytes: **1,424 → 1,676** for linear; **2,448 → 2,752** for branch. These are static whole-symbol counts, not executed instructions. Test hooks are not linked into the timed binaries. Each separate attribution child validated 12,000 loop entries and 0 vs 12,000 raw tail entries.

On Apple M2 Pro with strict binary64, at `(n,a,step)=(64,7,3)`, 12,000 full calls per child, two warm calls outside the inner interval:

| Case | Loop-only median | Extended median | Paired elapsed GM, on/off [95% interval] | Process instructions ratio |
|---|---:|---:|---:|---:|
| Linear | 3.797 ms | 3.761 ms | 0.949 [0.887, 0.996] | 0.994 |
| Branch | 4.256 ms | 4.144 ms | 1.000 [0.897, 1.122] | 1.003 |

Eight no-clock controls and all 36 warm/retained observations passed. Offline audit checked 89 sealed input hashes and reproduced all six summaries. No retries or outlier removal. The linear elapsed interval narrowly excludes 1 in this specific experiment, while its cycle interval crosses 1 and its median change is small. The branch interval is inconclusive. Do not generalize a performance gain or enable defaults; the new coverage and actual raw-value residency are established. No SBCL comparison or private ABI gain is implied.

[Retained raw evidence](native-scalar-tail-evidence/), [design](native-loop-tail-plan.md).

# Strong-review correction: carried guarded arguments

AI-authored fix after independent Opus review. Earlier `/tmp/aot-region-emit-nfzd_y13` cohort is superseded; its Mandel/shifted results were valid for those shapes but did not cover mutable bytecode argument slots. No timings/default changes/commits/pushes by implementation agent.

## Actual latent defect

Resident locals began0 and were populated by instruction writes, but a norm-carried **argument** could receive its numeric fact from a passing guard and be read before any bytecode write. The certificate correctly proved its incoming argument range; the emitter incorrectly read0 rather than that argument. Ordinary immutable-parameter compiler output did not expose the defect, but valid asm/marshaled bytecode could.

Fix: after **every passing guard on a carried slot**, load the local from the checked boxed shadow. This does not add a guard or change its domain. Initial zero locals remain only placeholders for slots that actual prefix instructions initialize. The checked original incoming value is now bound to the raw local before any use.

Other reviewed changes: noop emits no tick/retirement, matching generic; optimized hook after all same-PC guards; assert each guard's PC equals corresponding guard-failure guard-PC and fallback-PC; numeric C constants emitted with `%a`, preserving -0 as `-0x0p+0`. No theorem or hand witness changes.

## Added differential fixture

`test/native-region-argument-source.ben` constructs the review's valid nested asm descriptor, carried={argument0,argument1,counter2}, real environment0. It additionally inserts prefix noop (all original relative jumps remain valid after uniform shift), and loads a live negative-zero constant as initial counter. Descriptor is8slots/19PCs. Resident emitted C is asserted to contain exact post-guard loads for argument0/1.

`test/native-region-argument.c` compares full slots/poll snapshots/originalPC/result/six telemetry counters and retirement census against generic. It uses actual constant storage in its fabricated FuncDef; an initial extended test omitted that storage and segfaulted in generic LDC, corrected as a harness setup error and not counted as passing evidence. Every continuing mode still uses the same certificate emitter, no argument-specific kernel lowering.

## Final gate locations

Final matrix log and scratch are recorded in the final handoff. Expected716Mandel hand-oracle comparisons +730shifted +718argument/noop/signed-zero cases **per configuration**, five modes ordinary/noNaNbox/nointerrupt/census/ASan-UBSan. Golden492 and full native rerun. Fresh fullPBM matched cohort `/tmp/aot-region-emit-24n_vcll` hand/proofguard/resident/wide outputs N200/N1600 identical; manifest points to fresh binaries/hashes. This cohort supersedes original emission artifacts and remains uncleared until parent review.

## Completed corrected gates

Final `/tmp/region-emit-corrected-2.log`, scratch `/tmp/region-emit-corrected-d6dRT31M/region-emit-IowBW3I7`: all five configurations pass716Mandel +730shifted +718argument/noop/signed-zero comparisons with bit-exact slot/poll/PC/telemetry/census parity. `/tmp/region-review-golden.log`:492byte-identical default cases. `/tmp/region-review-native.log`:full native matrix passed (`/tmp/region-review-native-WOZG03j8/native-executor-cyxUHuAb`). Fresh cohort hashes rechecked unchanged. All builds/tests stopped before handoff; no unresolved failure.

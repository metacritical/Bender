# Safe hint-to-kernel implementation

**AI-authored; user-directed.** Preserve four guarded arithmetic opcodes and the existing bytecode layout. Virtual slots are not hardware registers; declarations are not runtime proofs.

## Bounded first slice — implemented and verified
1. Repaired prior opcode patch: exactly256 computed-goto entries; generic VM macro reuse; typed LVN cannot fold/CSE method calls or signed zero; typed dead stores retain effects. Removed early pre-optimization selection.
2. Added compiler-only exact-child/hint vector independent of analysis retention, with GC marking. After all root optimization, surviving children with fixed arity/no captures/no nested defs/straight-line scalar bodies and exact :number/:double param vectors get guarded opcode-bit-only selection. Slots carry expectations, not native proofs. Legacy and typed-off switches preserved.
3. Cross-compilation inlining normalizes aliases before optimization, retaining baseline caller layout and per-PC generation identity. Existing generic optimizer limitations on overloaded arithmetic remain documented, not fixed here.
4. Native consumers locally canonicalize names without changing descriptor words or runtime guards. Compatibility helper installed; same native inference/flow/emit/refusal contracts retained.
5. Focused hint289, alias147 (144 S4-off), identity81/infer8/PGO19 and qualified callgraph identity gate passed. Default fullsuite152 summaries31410/31410; final native fullsuite152 summaries31416/31416 plus standalone alias147; zero helper skips. Examples compile-only. Seven-case executor matrix, nine-family native-diff matrix and forcedquantum replay all passed. Portable NONNANBOX289, qualified ASan+fatalUBSan289, isolated modular build hint289/alias147 passed. Meson unavailable, no Meson execution claim.
6. Golden comparison first failed gensym diagnostic shifts; causal nested-if fix preserved oracle; final492cases byteidentical with typed selection off. Logs retained.
7. Native scalar fixture emitted four FP instructions plus ret using d0/d1/d2, no spills in arithmetic body. C harness6/6; actual AOTimage output matches VM, telemetry1 wrapper call/0 guard failures. This preserves existing Tier-A residency for new opcode inputs, NOT new loop residency or speedup.

## Artifacts and limits
See docs/internals/numeric-hints-validation.md and corrected numeric-kernel-gap-plan.md. Exact source/product manifest and raw evidence in /tmp/bender-hint-residency-f7IaKrIo. User-authorized integration is tracked in numeric-loop-integration-plan.md; no push. Preserve unrelated plans and all failed logs. Structural quality/test tools report broad pre-existing/uncovered reach and duplication findings; no universal clean static gate claim.

## Follow-up phase — bounded loop implemented
The separate weighted scalar loop is now implemented, tested and measured; see [numeric-loop-residency-results.md](numeric-loop-residency-results.md). It is opt-in and exact-pattern only, not generalized loop inference. Current landing status is tracked in [numeric-loop-integration-plan.md](numeric-loop-integration-plan.md). Existing S5 NO-GO stays parked. No arbitrary removal of Tier-A loop veto, new opcode-width project or unchecked hint trust. The overall optimization objective remains incomplete.
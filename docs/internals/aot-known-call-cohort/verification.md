# Capability1c completed verification handoff

AI-authored implementation/gates under user direction; no timing/commits/pushes. Current cohort remains `cleared_for_timing:false` pending independent parent/Luna review. All builds/probes stopped before this handoff.

## Independent-review correction to test evidence

Luna correctly blocked the original forced-collection claim: setting `next_collection=UINT32_MAX/2` did **not prove a collection ran**. That old test/log remains retained but cannot support the earlier sentence. The replacement test calls `bender_collect()` in the existing call-enter stage1/phase0 seam **after the real callee header is installed**, asserts major-GC cycle advancement, and verifies current frame.func/env and argument payloads survive before successful result checks. No production runtime/known-call code changed for this correction.

The explicit callee-poll resume test also exposed a harness budget assumption: `quantum` enables polling but resume initializes remaining to `BENDER_QUANTUM_BUDGET`; setting quantum to an ordinal is not a precise poll-budget selector. Corrected tests use the existing `quantum_inherit` resume mechanism to seed poll2 inside the loop callee, and all paired ordinal1..12 cases now inherit the exact requested budget. After actual callee interruption, resume advances native_epoch and a previously warmed different callee takes the next known gate's **revalidate branch**, counted only in a scratch test runtime. This replaces—not silently relabels—the original ordinal claim.

### Corrected gate result

`/tmp/known-test-correction-4.log`, evidence `/tmp/known-test-correction-L2SJtrnL/native-known-call-BSFPdxif`: ordinary test plus four scratch-runtime configurations (counted, portable dispatch, no-NaN-box, ASan/UBSan) passed. Each scratch mode explicitly reports **major collection cycles=1 inside actual callee frame** and **post-resume known-gate revalidation branch=1**, while existing ordinary baseline0/candidate100, one-cold/next99warm, exact inherited poll ordinals, seven refusals and ambiguity gates remain green. Wrong initial test runs are preserved and excluded; no production defect was found.

Hook audit: `BENDER_NATIVE_KNOWN_LOOKUP_HOOK` is defined only by `test/suite-native-known-call.sh` when creating `counted.c`; `BENDER_NATIVE_KNOWN_WARM_HOOK` is never defined. Makefile, meson and test/*.mk have neither production definition nor `-D` flag. GC seam hook is defined only in test/native-known-call-observe.h and injected into scratch test builds. Revalidation branch increment is an exact asserted single-site transformation of a scratch amalgamation, not a production hook/flag. The frozen uninstrumented cohort binaries remain byte-identical to manifest hashes; no new cohort or runtime rebuild was needed.

## Green gates

- `/tmp/known-call-final.log`, evidence `/tmp/known-call-final-ffaVaJBX/native-known-call-OEWA2SPU`: ordinary/count-instrumented/portable-dispatch/no-NaN-box/ASan-UBSan test builds pass. Counter hook proves **one cold unique registry lookup over100successful calls**, next99warm; no per-call full-match assumption. Mutated word+invalidate refuses/revalidate fails, restoration revalidates. Forced collection pressure retains result/call identity. Duplicate descriptor publication changes generation and forces ambiguous lookup refusal. Seven preparatory runtime gates retain caller frame/savedPC/stacktop/remaining unchanged.
- Paired call/loop poll ordinals1..12 compare actual parked stack frames (caller/callee function, PC, prevframe, flags, indices, argument stack), semantic slot equality and quantum remaining. Return results and call counts match. Basic candidate100vsbaseline0 distinct known calls. Site certificate test rejects all forward/backward JMP/JMPIF/JMPNO/JMPNI/JMPNN targets on call and fused sites.
- `/tmp/known-call-golden.log`: **492 cases byte-identical against HEAD** with feature unset.
- `/tmp/known-call-native.log`: **full native executor matrix passed**, evidence `/tmp/known-call-native-OcoDftho/native-executor-tHNPzaxS`, feature enabled; closure/continuation/panic/stack/GC/portable/disabled/retire/sanitized existing gates included.
- `/tmp/known-call-return.log`: **six-mode return-GC matrix passed**, evidence `/tmp/known-call-return-MUwNp7c4/native-return-gc-c7QdUTsf`. Saved-CALL snapshots VM8/native11 and finalizer-before/after parity preserved. This protects unchanged delegated return seam, not a new captured-call claim.
- `git diff --check`: green. Frozen binary hashes rechecked unchanged after gates.

## Runtime/header/source changes

New `native_known_call.c` and optional `bender-native-known-call.h`; site-proof/emission module `tools/native-known-call.ben` lazy-loaded by call ladder. Added read-only unique lookup in native_registry and distinct KNOWN_CALLSstat18, per-VM counter; definition-owned known descriptor/generation proof fields next to native_verified, with allocation/unmarshal/clone/link/FFI-rewrite reset paths. No code change to old `bender_native_call_enter`, `vm.c:650` capture refusal, trampoline or ret-pop collector ordering. Build/source/header installation lists updated in Makefile/meson/amalgamation list; test target added.

`BenderFuncDef`/private VM struct sizes change, so **rebuild runtime and clients together**; source-level default semantics and public descriptor execute signature remain, but no old-object binary-layout compatibility claim. Both cohort arms link same freshly built runtime/header. No off-by-default language behavior or default emitted C change. Read-only capture admission clarification in design section6 is separate from implementation, which still refuses all captured callees.

## Limits

No claim of capture support, full-PBMmain eligibility, generalized raw C ABI or zero transition cost. Workload is the preexisting residual-direct regular source loop with normal leaf selection threshold0 and explicit normal registration, no PGO/privateproducer in either arm. Unique registry proof is cold per generation/descriptor, epoch revalidation still required; performance is conditional on all this work. No precise cycle attribution or timing result here.

The direct new tests do not independently exhaust every unsupported return/error/type combination; existing full native/return-GC gates provide broader coverage and unchanged call-enter owns effects. Independent reviewer should inspect caller-proof trust boundary, new cache resets and known-counter behavior before clearing measurements.

# B2: boxed boundary-rich PBM inner-loop region

AI-authored design under user direction, pending Luna review. **Design only: no B2 implementation authorized here.** Scope is dispatch/transition removal on2.56Mpixels atN1600, not certified numeric residency or removal of divide/append work. Actual main descriptor has unused rest eliminated (vararg=false),16slots; use exact descriptor identity, not source-syntax assumptions.

## Original-PC scope

A default-off ordinary boxed executor for main PCs39..62: entry39, reentry44 after divide43 and59 after append58; retain other safe original region starts needed after VM-owned pushes or call refusal, derived from actual boundary exits. Exact region mask must exclude header construction, outer y loop, padding and I/O. Entry checks actual function/definition/words/constant identities/epoch, valid PC and complete existing frame; no synthetic wrapper/source rewrite. Leaving selected interval exits before original unexecuted instruction. PCs40→63 and other outgoing edges commit correct originalPC to VM; original backedge62→39 retains exactly one language poll and counter accounting.

The whole main descriptor is validated, including outside/unreachable words, but only the declared interval can execute under this feature. Reentry cannot assume PC0 argument initialization or preserve C locals across exit. Every operation reads/writes boxed actual fiber slots; main remains a real BenderStackFrame beneath a called callee. No certificate/deferred-publication or call-free observer assumption applies.

## Local generic opcode gap

Admit `borim` in the ordinary generic loop bitwise map with the existing bor/band int32 guard, exact original immediate operand semantics and fallback before effect on invalid input. Descriptor/region selection must not reinterpret it as a floating addition. This is a generic opcode coverage gap, not a new mathematical proof. Unit differential across signed/integer endpoints and invalid boxed inputs required; default emitter output unchanged for unaffected definitions.

## Boundaries intentionally retained

Divide43 stays an unexecuted VM boundary; VM performs original `(2*x)/n`, then executor reenters44 with original1.5 subtraction. Do not hoist2/n or reassociate coordinates. Append58 remains ordinary JOP_CALL to actual buffer/push-byte; VM owns C frame, exact call poll, integer/arity errors, allocation/reallocation/count mutation/returnvalue/postcallGC. Reentry59 reacquires data/frame/slots; no stale buffer/argv pointer retained. `NX_BUFFER_PUT` is overwrite-only and cannot implement append. Buffer/new/headerstrings/rowtailappend70/filewrite remain outside region.

## Captured known-call49

Only opt-in known-call gate may authorize captured-callee transition; legacy public call_enter retains its environment-count refusal. New route requires live boxedfunction identity from main.slot13, original plainCALL49/result11, pendingargc2 from actual stack and valid registered descriptor/epoch/PC0. To avoid duplicating call effects, extract a narrowly parameterized internal common commit helper from legacy call_enter only after review, with capture acceptance policy checked before poll; public entry invokes it with capture=false, known entry with reviewed capture=true. Do not simply delete line650 globally or forge an environment-free closure.

Sequence remains allrefusalchecks→onecallpoll→commit mainPC49→ordinary funcframe(actual closure)→collect→FRAME trampoline. Actual closure is installed in frame.func **before any collection**, roots function/environment graph; never only a C local. Existing LDU in callee reads live instance environment at originalPC and validates/normalizes there, not in call gate. No capture value caching, hoisting or assumption distinct closures with same def share captures. Captured outer read is separate from NEEDSENV exposing activation locals: retain local-closure/nesteddefinition restrictions. Revalidation/attachment metadata scans do not collect/callback; after actual GC/trampoline handoff reacquire/revalidate current frame/definition.

If call poll fires, main alone at49 with pendingargs intact. If callee poll fires, real capturedcallee currentframe at its originalPC with main frame saved49 below; allslots/roots exact. Successful return uses existing deferred ret-pop: boxed result to main11, main saved49 through returnGC, then49+1 and region-mask reentry50. Refusal before poll exitsmain49 for ordinarycall once; no replaymain49 after committedframe/poll. Budget exhaustion exitscurrentrealframe/PC. Profile/trace/debug/breakpoint/overflow/runtimeoff/ambiguousdescriptor/wrongcallee/arity fail closed.

## No-go list

No native append/divide, outerloop/header/I/O coverage, frame elision, raw numeric ABI, source reorganization, name-only target proof, cached capture, optional/variadic callee rewrite, C recursion continuation, stale raw pointer across realloc/GC, doublecallpoll or savedPC advance before returnGC. No call-rich region enters certified emitter/deferredpublication. No default enablement or speedup claim before activation and matched measurements. Unexpected opcode/CFG/region-entry/descriptor metadata refuses.

## Required gates before measurement

- Original fullPBM parity checked-inN200 andN1600, odd/partialrow sizes, input/error behavior; control/treatment same source/image/runtime/flags.
- Actualmain disassembly/mask pin39..62 and entries39/44/59/50; no outside PC entered natively. Counter/hook activation atN1600 for nativeinneredges and capturedcall successes, not mere linkedcode presence.
- Division/append originalPC exits then exact reentries44/59, result/scratch/argumentstack/flags/counters preserved; buffer capacity0/tiny/large and forcedrealloc acrossappend; originalbufferidentity/count/bytes exact.
- Captured callee interruption at every dynamic poll ordinal; main+callee frameheaders/PCs/slots/status inspected, GC whilecallee active with mainbelow, GC afterpark thenresume, actualGCcounteradvance, deferredreturn savedCALL snapshots.
- Same-defdistinctclosures/differentlimits, onstack/offstack/detached/invalidcapture, mutationbetweenpoll/resume and fromcollection/finalizer; no stalecapture or corruptedmain roots.
- Runtimeoff/breakpoints/stepping/tracing/profiling/epochword/constant mutations, overflow, ambiguousregistry, wrongarg/type/callee, calleeVMboundary/panic and chainbudgetrefusal.
- Genericborim signed/invalidcases; noNaNbox/portable/nointerrupt/census/ASan-UBSan; golden492/fullnative/call-returnGC gates.
- Freeze newunique matchedbinaries/probes/hashes with independent Terra timing, attribution as dispatch/transition change rather than kernelresidency.

Luna review must settle exact region-mask/continuation-entry implementation and shared callcommit extraction before B2 code. This design does not grant arbitrary captured-call coverage to the legacy route.

## Luna-reviewed B2 amendments (implementation prerequisites)

- Capture lift is an opt-in code change at `native_known_call.c`'s `def->environments_length` refusal term only, not deletion of `vm.c:650`. A shared internal call-commit entry must preserve allrefusalchecks→onepoll→commitK→funcframe(actualclosure)→maybe_collect; the old public call_enter remains capture-refusing. The known gate accepts captures only with this main-region opt-in, never globally by descriptor presence.
- `borim` uses existing **immediate unsigned bit-op** semantics (`vm.c:834–853 vm_bitop_uimmediate`), lhs int32 guard and immediate0..255, NOT binarybor/band lowering. Test nonnumber/fraction/out-of-i32 lhs and precise original-PC fallback.
- Exact poll order: callpoll49 inside gate beforecallee frame; backedgepoll62→39; **no extra poll on reentry44/59**; divide43 has no languagepoll (its VM fallback may collect and must retain that behavior). Append58 retains ordinarycallpoll/GC, not nativeappend.

| Reentry | Preceding operation/result | Argument stack | Live slots / gating |
| --- | --- | --- | --- |
|44|VMdiv43 resultA=11; nextload1.5 then subtraction | stackstart==stacktop; no pendingpush | main0out,1n,3y,6byte,7ci,8bits,9x,11quotient plus exact scratch0..15; actualdescriptor/epoch/mask re-gate |
|50|capturedcall49 resultA=11 | argumentsconsumed, stackstart==stacktop | same mainroots/closure13 andresult11; deferredreturnGCsaved49then50, re-gate |
|59|VMappend58 resultA=13 (returnedbuffer) | argumentsconsumed, stackstart==stacktop | out0,n1,y3,byte6,ci7,bits8,x9 plus closure/cfun/scratch slots exactlyasVM; reacquire buffer/frame data after realloc/GC; re-gate |

Every region entry including44/50/59 must rerun existing epoch/descriptor/region-mask authority; no prior local proof survives exit. While capturedcallee is parked at each actualcallee poll ordinal, force majorGC and assert main slots0..15 (especially outbuffer0 and actualclosureslot13), pendingargs/framechain/headers/status survive bit-identically. This is in addition to callee slots/capturemutation/reallocation tests, not merely finalPBM parity. AtN1600 expected known-callstat18=2,560,000; entry39 and reentries44/59/50 require distinct separate activation counts before timing.

## B3' clarified environment contract

Captured callees are admitted only when `environments_length > 0` **and NEEDSENV is clear**. NEEDSENV means this callee creates/exposes its own activation environment (e.g. a nested closure captures one of its locals), not merely that it reads an outer environment. NEEDSENV/localclosurecreation stays refused in both registry validation and sharedcall-enter, including MAIN_REGIONon; no localenvironmentconstruction/detachment proof is claimed.

Frozen actual79PCAOTimage's mandel-iter descriptorflags=1625030656=`0x60dc0000`: NEEDSENV`0x20000`clear, HASENVS`0x400000`set, environments_length1. `compile_funcdef.c:94` copies referencedouterenvironmentlist independently; `compile.c:441–448` marks the definingparentSCOPE_ENV when childcapturesparentlocal, then `compile_funcdef.c:137–138` maps thatscopeflagtoNEEDSENV. Thus2,560,000knowncallsareconsistentwithretainedNEEDSENVrefusal, not an accidentalbypass. Actualflag/env evidence and compiler-generatedinnerclosure exactrefusaltest are in B3evidence.

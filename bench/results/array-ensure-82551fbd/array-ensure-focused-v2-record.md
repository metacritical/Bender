# AI-authored frozen array ensure validation focused record

Base0b5e07ba, branch fix/array-growth-0b5e07ba. Authorized safety prerequisite only; no coallocation/native/ABI/header-layout changes. No commits/long gates. Production changed only src/core/array.c guards/unsigned pressure arithmetic/docstring. Existing early no-op first; public requested<1 rejection unchanged; actual request/growth positive, int64 product thenINTMAX saturation, target>=request/count, byte limit checked before realloc; existing array overflow error. Success-only data/capacity/resizepressure publication. Widened subtraction then size_t multiplication explicitly preserves unsigned accounting semantics, not an overflow-free or global-saturation claim.

## Freeze

Manifest tmp/array-ensure-freeze-v2.sha256, reverified after all runs:
- src/core/array.c fbc25f487a5a2141aea7822cde5cba5efaf90a5edcde22fdb0256f0c5b339584
- test/suite-array.ben a5b2a21168e4a96ff7fa623ff6b98a4c507106ce68e5ebb940a43137ccf49c03
- test/c/test-array-ensure-validation.c acb8829cb5482b31667b0a9f3ba52bedb2bc89078431e5810817ffcb643c285c

Patch tmp/array-ensure-focused.patch was captured before v2 harness-only pressure correction; use current diff/source hash plus final C source for review. No production edits after first source freeze.

Source-fresh C0 helper generated tmp/array-ensure-fixed-v1/bender.c SHA2edd7e7cccd90c8e187e8b3bb819797b1f7c1087d15d0bec5764edabf6b70312; provenance.json4ef017f14239c29a9e754ed9b2168ee3c38d41097ce8d691cbdbf35eabc79de1. Reverified helper current-source manifest before compiling v2 (C0 input list doesn't include new C test; N1-style explicit threefile freeze covers that input). Compiler cc AppleClang/current toolchain; exact commands in session/tool logs. All compile calls separate from execute.

## Failing-first and corrected test assumption

Original bounded public/direct probe tmp/array-growth-probe-v2.out/.err/.exit: exit1, invalidgrowth0/-1/INTMIN attempted0/huge/0bytes, safely intercepted BEFORE libc; original fields/contents/pressure preserved under controlled escape, postescapeGCvalid. No hazardous resize or OOB executed, no allocator0 platform claim.

Tracked C regression against original amalgamation tmp/array-ensure-before.err/.exit failed134 at expected validation assertion after hook caught0byte invalid request. Originalproduction untouched for this run. No language invalidresize executed against unsafe original.

First fixedsource focused v1 failed134 because test incorrectly demanded globalpressureunchanged across realpanic and itself allocated comparisonstring. Read-only cause capi.c118 bender_panic→bender_cstringv→string.c50gcalloc→gc.c3581pressure charge. Preserved tmp/array-ensure-fixed-v1/focused.err. v2 harness measures actual bender_panic with IDENTICAL message under same rootedarray and no activefiber, same GCstate (gcalloc doesn't collect); bender_try/restore records charge. Then rejectedensure must add EXACTLY independently measured errorcharge, no extra resizecharge. Uses strcmp on errorbytes, no allocating comparison. Does NOT replace productionpanic, suppress errorallocation or claim globalpressureunchanged. Root/shadow/arraystate/callback checks retained.

## Focused results (all serial)

1. NormalC compile0, execution0: tmp/array-ensure-fixed-v1/focused-v2.out/.err. Binary7aaa18fcdf22847bc305e3fa0fc25995008d1a7b5e6b7dce20b005c7a95ec73a. Flags -std=c99 -O1 -g -ffp-contract=off includesrc/include/conf/core, exact ARRAY_ENSURE_AMALGAMATION absolute path, linklm/pthread/dl. Actualsource included, not stalearchive.
2. Normal language suite-array0:69/69 assertions, privatecache/lane0/profilingenabled. tmp/array-ensure-fixed-v1/language-v2.out/.err.
3. Fatal combined ASan+UBSan C arena0and1, each exit0. Binary68f67015473261b8e66ff5c0a44cea708bb7e451f14bd69e5a1b41cdc6680829. -O1 -g -ffp-contract=off -fsanitize=address,undefined -fno-omit-frame-pointer -mllvm -asan-stack=0. ASAN_OPTIONSdetect_leaks0:abort_on_error1, UBSAN_OPTIONShalt_on_error1:print_stacktrace1. TargetedCprofilingoff/lane0. Logs sanitized-arena{0,1}.out/.err.
4. Matchingcombinedsanitized runtime build0/CLIbuild0, language suite arena0and1 each69/69 exit0, profiling enabled/privatecache/lane0. runtime.o494d2c9c059310ec0d94cd68fe5124ced15e5fb7897c24121073eb9ff66ee59f, CLIa814a2a451584b8e8b6d5594c9a4b4121dcf35dadc06570ebf36cd6fe181ebe5. Logs sanitized-language-arena{0,1}.out/.err. Known ASan no-return/stack-switch warning retained; ASanstack/leakcoverage off, heap/global+UBSan fatal. Two language binding-shadow warnings retained, no test weakening.
5. Final fatal diagnostic scan all focused out/err/logs: no ERRORAddressSanitizer/runtimeerror/UndefinedBehaviorSanitizer. git diff--check clean. Ripwire signaturecheck unchanged/incompatible0; testgate discovers newCfixture but reports broad untested blast radius, NOT a fullverification pass.

## Exact C assertions

Publicbinding AND direct API actualresize growth0/-1/INTMIN: ERROR exactpositivegrowthmessage, allocatorcalls0, data/count/capacity/flags/element/shadowroots unchanged; independentpaniccharge only; callback0. ForceGC after each.

Sufficientcapacity invalidgrowth0/-1/INTMIN: direct requests1/0/-1, publicrequest1 returnidentity, allocatorcalls0/pressureunchanged/fieldsunchanged; publicrequest0/-1 stillerrors.

Real smallpositivegrowth1/2: requested2 yields capacity2/4, originalcount1/valuepreserved, exactresizepressure delta(sizeofBender), subsequentpush/GCvalid.

SaturationrequestINTMAXgrowth2: watch payload attempt, escapebeforeallocator, request exactlyINTMAX*sizeof(Bender), no publication. HostBender8,size_t8; byte limit2305843009213693951, so overflowguard is dynamically UNREACHABLE with positiveint32target here. Test branches by real sizeof/SIZE_MAX: on relevant ABI expects arrayoverflow beforeallocator. No32bit claim/nohugeallocation/nohardcoded8.

AllocatorNULLcontrolledtest: watchedrealvalidrequest4*sizeofBender returnsNULL, test-only BENDER_OUT_OF_MEMORY macro escapes (normalproductionfatalOOM not changed); oneallocatorcall, oneOOMhook, oldobject/content/flags/count/capacity/resizepressure intact; posterrorGCvalid. Unwatchedallocations still normal except unexpectedOOM would failhook path.

ReachableconstructornegativecapacityINTMIN→ensure1growth1: real smallallocation successful, capacity1count0, expectedunsignedsize_tdeltaafterint64subtraction, push/GCvalid; UBSan proves no signed subtraction overflow on host. Existing constructorpolicy notchanged. No forged header, generichelper/newpolicy/arrayownership change.

## Pause

Focused evidence complete; source/tests frozen. Parent/reviewer20ab final source/test review requested BEFORE longgates/commits. Parent no competing workloads. OverallVM/nativeoptimizationmission remains open; this prerequisite is correctness only.

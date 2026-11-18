# Native return collection-PC parity prerequisite

**AI-authored implementation/tests; user-directed private ABI prerequisite.**
Baselineed653337. This is an independently reviewed correctness correction,
not a private-call ABI implementation or performance optimization.

## Confirmed inherited discrepancy

Interpreter JOP_RETURN/RETURN_NIL pops child, restores caller's saved CALL PC,
installs boxedresult, performs maybe_collect, then advances LOCALpc. Existing
native bender_native_ret_pop installed result AND savedCALL+1 before trampoline
maybe_collect. A collector/finalizer could observe different savedcallerPC.

Fix separates the cohesive returnmodule from oversizedvm.c:
`native_return.c`102lines/header17. Sharedbody preserves everyoriginalguard,
refusal/pop/resultmutation/native_returnscounter. Public
bender_native_ret_pop(f,pc) ABI/direct behavior remains eagercommit unchanged.
Newinternal deferredvariant leaves caller savedCALL while local*pc=CALL+1.
Trampoline callsdeferred, originalmaybe_collect exactlyonce, then rederives
currentframe and commits savedPC=*pc before unchangedbudget/revalidation.
No cframe/slotpointer retained acrosscollection. No extra poll/GC/retirement.

**New guarantee is collector-visible returnPC parity**, not everyintermediate
internal savedPC equalinterpreter. AFTERcollection native savedresumecommit
remains previousnativebehavior; interpreterlocalpc++ neednotimmediatelycommit.
Return-GC before/after hooks both observe savedCALL beforeexplicitnativecommit.
Compile-only defaultNOOPhooks incur no productioncallbacks; productionbinary
has no test_return_gc_hook symbol/reference. BenderNativeCode/publicexecABI
unchanged. No eagerprivateleafexecution/chainbudget reorderintroduced.

Build/meson/amalgmodulelistswired, runtimefeatureoffstubsreturn0. Headerlayout
includeinitiallymissed in standalone newmodule, caughtcentralcompile andfixed;
amalgheaderorder alreadyprovidedlayout. Allfailurespreserved.

## Real collector regression, not hook-only simulation

New ordinarysource functions (numeric/NIL/opaque-value leaves, wrapper, deep
chain) have actualone-triploops making normal sourceexecutor eligibility true;
no assembled source replacement. Explicitdescriptor tests plus realnormal
callgraphpublication/structuralattachmentbothcovered. Testfixture is not a
benchmark and no timing was performed.

Beforehook snapshots caller frame/flags/stackbounds/ALLslots, roots comparison
values, creates unreachableabstract observer and forces actualmajorpressure.
The abstractfinalizer runs DURINGrealmaybe_collect and reads bender_vm.fiber,
asserting savedCALL/completeframe/result/roots; afterhook confirms finalizer
firedexactlyonce and fullsnapshotstillmatches. VMversusnative snapshots also
comparedcrossmode, not merely eachpathwithitself. Independent expected numeric/
NIL/opaquevalue result checks, heapretention and actualRETNopcodeassert included.
InputCvalues rooted before allocations. No testhookrewritesPC tofakeparity.

Six modespassed defaultchain64,budgetoverride1,portable,NONNANBOX,nointerrupt,
qualifiedASan+UBSan. Everymode VM8/native11 actualreturncollector observations
withnumeric/NIL/opaque returns,Q0/1/2,autosuspend,andnonnumericerror parity.
Directpublicret_popsuccess stillsavedCALL+1 (RETandRETN), refusal untouched.
Depth70chain finalresult/native-return progress tested; **not claimed an exact
64transition parkedfrontier assertion**, reserved for private ABI tests.
SANretainscustomstackissue189 __asan_handle_no_return warning; no cleanwarning
or universal stack-sanitizerclaim.

## Negative sensitivity control

ScratchCOPYof testedamalg changed EXACTONE trampolinecall deferred→publicold
ret_pop; before/afterSHA+one-linediffretained. Samehooktest compiled andreturned
status-6 specifically `(pc==call_pc)` at test_return_gc_hook line50 onnative
legacyordering. This is expectedbeforehook boundaryassertion sensitivity,
NOTclaimfaultpathreachedfinalizer. Productionamalgunchanged, core dumpdisabled.
Positiveactualfinalizer sixmodeartifactsretainedseparately.

Testintegrationcorrectionsretained: missingfixtureclosingparen; mismatched
include-macro names; PIPELINEbeforeEXPLICIT declarationorder forsharedpurecfun;
tinyfunction eligibility fixedbyactualsourceone-triploops; opaquevaluefunction
made reachableto normalcallgraph; finalCargumentarityupdates. No production
semanticsweakened to pass test. PureproducerRETNassert addedaftermatrix;
regeneratedexplicit/source/hook byte-identicaltestedfiles, so testassertion
strengtheningwithoutdifferentexecutedcode.

## Integration evidence

- Native enabled fullsuite:156helpercompletions32,761/32,761assertions,0skips;
  examplescompile-only. ExpectedPGOparityfailure messages arenegativetests.
- Offgolden:492byte-identicaled653337.
- Standalonefeatureoffnative_return.c andwholefeatureoffamalg compileexit0;
  separatefeatureoffbinary links, startupassertpasses andsuiteVM36/36passes.
  Native-testedamalg/binarywere not overwritten bythiscompatibilitycheck.
- Strongindependentbody/extraction/API/VMorder/test/log/fault/sourcehashaudit.
  Reviewerexecutedno workloads/builds/timing; parentcentralexecution.
- No benchmarking/retiming/SBCLparityclaim; previousdefaultOFFoptimizationsstay.

[Plan](native-return-gc-parity-plan.md),
[evidence](native-return-gc-evidence/). Private root
`/tmp/bender-return-gc-V6exALlQ`, positive6matrix
`artifacts/native-return-gc-XKRNiHmk`. No push.

## Phase3 remains pending

The real unboxed across-call ABI muststill pass its own sidecar/packet/entry/
PUSH2GC/callGC/returnGC/identity/debug/chainbudget contract and actualrawf64
producer/consumer machine evidence. Standaloneprivateeligibilitychecker and
740adversarialassertions are parallel preparatory work, NOTimplementedABI.
This prerequisite cannot be reported as completing Phase3.

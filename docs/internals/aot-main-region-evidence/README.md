# B3 structural boxed inner-loop region and captured known-call

AI-authored implementation under user direction; pending Luna diff review. Default-off `BENDER_NATIVE_MAIN_REGION=1` at emission and VMinit. **Dispatch/transition experiment, not numeric residency**. Certified/deferred region lowering applies only to call-free callee, never this effectful mainregion. No timing/commits/pushes by implementation agent.

## Corrected original compilation channels

B1's77PC listing came from separately evaluated definitions, which constantfoldedglobals. Normal whole-unit AOT has **79PCs** and livecaptured global loads. Neithershapeisinput toselector: `tools/native-main-region.ben` finds innermost backward natural-loop interval containing a plaincall with originalPUSH2→adjacentpureLDU/functionLDCcallee load, nojumpbypass into load/call. It classifies each originalPC byopcode; nativeclassoperations remain boxed, divides/Ccallsboundaries, selectedknowncallgate, signedshiftguard orboundary, immediateORint32 path. Runtime livecallee/tag/argc/identity/epoch remains correctnessauthority; shapeproofonlyselectsopportunity.

| Instance | Interior | divide→reentry | capturedcall→return | append→reentry | leftshift | ORim | outsidepadding shift |
| --- | --- | --- | --- | --- | --- | --- | --- |
| NormalAOT79PC |40..64|44→45|50→51|60→61|47|54|69 |
| Eval77PC |39..62|43→44|49→50|58→59|46|52|67 |

Test `native-main-selection.ben` proves bothinstances derive same semanticinnerloop withouttwofixedmaps. Exactdescriptor words/constants/flags/layout bind wholefunction; regionmaskcoversonlyselectedinterval; codeoutsidealwaysNX_BOUNDARYbeforeeffects. Reentryafterdivide/append/return re-gatesexistingdescriptor/epoch/mask and reconstructsactualboxedframe, noCstate retained. Additional samePCentries aftersuspension/refusedstackcapacity are allowed withinmask and preservependingarguments; forcingstackemptyoneveryreentry would haveincorrectlylooped on pendingCALLargs, so only expectedpostcall statesassertempty in tests.

## Runtime/descriptor opt-in contract

Newtrailing `BenderNativeCode.shift_boundary_contract` flag permits whole-descriptor validation of shift/borimwords **only** for thisemittedcontract. Unflaggedexisting/unrelateddescriptors stillrejectshiftwords; audit understandsconditionaladmissionandassertsrequiredflag, runtime testsunflaggedrefusal. Newknown_capture_maskbitmap marksstructurallyprovenplaincalls; known gatechecksMAINruntimeoptinreadonceatinit, descriptorflag/masklength/entrybit/livecallerdef/epoch, actualcalleefunction/fromcallslot, dynamicargc2/exactcallee$arity/normaluniqueregistry/epoch. Noembeddedheapfunctionpointers orfixedPC49/50 authorization.

Public `bender_native_call_enter` still explicitlyrefusesanycapturedcallee. Its effects movedunchanged toprivate `native_call_enter_impl(...allow_capture)`; onlyinternalcapturedknownroutepasses1 after optinproof. Allrefusalchecks→singlecallpoll→commitmaincallPC→ordinaryfuncframe(actualclosure)→collect remainsoneimplementation. Actualclosureheader.func rootsenvironmentgraphbeforecollection; calleeLDUstillrereadsliveinstancecapture; no capturevaluecache. Trampoline/deferredreturnPC/GCunchanged. BenderNativeCode/VMlayoutchanged, soruntimeandclientsrebuilttogether; nooldobjectbinaryABIclaim.

Signedleftshift1 executesonlyint32lhs **[0,2^30−1]**, nativeunsigned-maskedimplementation. Exact2^30fallbacks beforeeffect because shiftingtoreal2^31 would beoutsideVMsigneddefineddomain. Thiscorrectstheinitialreviewproposal'sinclusive2^30offbyone. Outsidepadding69/67isalwaysboundary. `borim` snapshotsint32lhs +unsigned8immediate, notbinarysecond-slotoperand; invalidnumber/fraction/outi32fallbackoriginalPC. DefaultgenericshiftCisunchanged; no globalshiftadmission.

## Gates

`/tmp/main-region-verified.log`, scratch `/tmp/main-region-verified-*` as exactlogfirstline: ordinary/noNaNbox/nointerrupt/portable/ASan-UBSan mainmatrix passes. Actualwholeunitclosureloadedasoneform exportsmain/callee fordescriptoridentity. Calleeparkedatactualpollordinals1..50 with quantum_inherit: USER8status, mainbelowcallee savedcall50, main0..15slots bit-identical (outbuffer0/closureslot13), args/frameindices/headerfunc/env/prevframe preserved; forcedmajorGCcounteradvance preservesroots; capturemutationwhileparked isrereadonresume. Legacypubliccapturedrefusal/runtimeoptoffknownrefusal are explicit.

Appendboundarytest beginsPUSH58→CALL60, firescallpollbeforemutation(count0), resumeshitVMappendwithcapacity0/realloc, thennative61reset/advance→backedge64park(count1/byte255), exactoutidentity/argsconsumed/GCsurvival. Division44exitsunexecutedwithoutpoll; VMdivthenentry45 performsoriginalsubtraction, nextcallpoll50fires withquotient0.25/coordinate−1.25/pending2args. No nativeappend/divisionproofor2/nhoisting.

Guardtests PC47(nonnumber/fraction/outi32/negative/2^30fallback,2^30−1native), PC54uimmediatefallbackandoutside69boundary. Defaultgolden492green; fullnativewithdescriptor-awareauditgreen `/tmp/main-region-native-final.log` (`/tmp/main-region-native-final-OTm9Ykxy/native-executor-KrVmGljT`). Dedicatedknowncall/returnGCregressionscompletionrecord addedatfinalhandoff. Failedinitialharnessstates (separatecompiled77PC/anonymousnames, wronginterruptedstatus, staleinitialboundartifact) excludedandpreservedinlogs, notsilentlytimed.

## Fresh matched cohort and measured-N probes

Builder `../build_main_region.py`, manifest here, scratch `/tmp/aot-main-region-7svlembv`. **Staleprefixedartifact `/tmp/main-region-aot-E3GpQzZQ` excluded**: initialinclusive2^30guard, supersededbystrict2^30−1andstructuralplan. Bothfrozenarms normalAOTimage/sharedruntime/strictFP, samecalleeproofresident, onlyMAINregionselectiondiffers. FullPBM N200checkedoracle andN1600outputidentical. Separateuntimedprobesincludedatfreeze:

- control knowncallstat18=0;
- treatment knowncallstat18=**2,560,000**;
- treatment originalmainentry40=1,600(rows), dividepostentry45=2,560,000, calleereturn51=2,560,000, appendpostentry61=320,000; othersuspension/capacityentriesrecordedseparately, notlumpedintoregionPC0.

No newlynativekernelresidencyclaim: ordinarymainread/writesboxedframe anddiv/appendstillVM-owned. Newdispatchcoverage/fewerinterpretedcalls requireindependentTerra timingonlyafterLunareview. Allhashes/probepaths/commands/linkeddisassemblymanifest; activationprobesineligiblefortiming.

Final sharedgates: `/tmp/main-return-tests.log` six-mode deferredreturnGCsavedCALL/finalizerparitygreen; `/tmp/main-known-tests.log` existingknowncallwarmcache/refusal/realGC/resumerevalidationmatrixgreen. Finalmainmatrix exactscratch `/tmp/main-region-verified-mlI5N5OD/main-region-vE8x8M58`. `git diff --check` clean; cohorthashesunchanged. Ripwirequalitydelta unavailable(no baseline); no claimofqualitygatepassing. Allbuilds/probesstoppedbeforehandoffforLunadiffreview.

## B3' environment-flag review clarification

The admitted category is **outer-capture reader with NEEDSENV clear**, not arbitrary captured/local-closure-producing callees. Frozen `main-region/image-native/native.c` has nx1flags1625030656=`0x60dc0000`; actualruntimecallee reports HASENVS`0x400000`set, NEEDSENV`0x20000`clear, envcount1. Compiler `compile_funcdef.c:94` copiesouterenvlist; `compile.c:441–448` marksparentSCOPE_ENVwhenaninnerfunctioncapturesparentlocals; `compile_funcdef.c:137–138` mapsSCOPE_ENVtoNEEDSENV. A calleecreatinganinnerclosurethatcapturesitsownlocal reallyhasNEEDSENVandisstillrefusedeverywhere. No change toexistingNEEDSENVrefusalgates.

The descriptorgateflag `shift_boundary_contract` conservativelycovers **borim as well as allsixshiftwords**. Newborim-onlydescriptorunitasserts unflaggedmatch/registrationrefuse and explicitlyflaggedboundaryexecutoraccepts; it is notmaskedbyotherunsupportedshiftwords. The compiler-generatedNEEDSENVcallee test exercises originalknowncallsite withMAIN_REGIONon, asserting noframe/PC/flags/stack/argumentpayload/quantum/counterchange. AllchangesafterLunareviewaredocumentation/testsonly; frozenbinary/nativeC/runtimehashesmustremainunchanged.

B3' completedfive-configreviewgate `/tmp/main-needsenv-final.log` (`/tmp/main-needsenv-final-3jpCruEV/main-region-91ivT4B3`) explicitlyprints frozenflags60dc0000 NEEDSENV0/HASENVS1/envcount1, compilerinnerclosureflags62f60000 exactrefusal, and independentborim-onlyunflaggedrefusal inallmodes. Frozenbinary/nativeChashesunchanged; no re-freezerequired. Allcompute stoppedbeforehandoff.

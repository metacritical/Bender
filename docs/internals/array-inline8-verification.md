# Experimental inline8 coallocation: AI-authored verification and tradeoffs

## Scope and source freeze

User-directed interim ordinary-VM backing-payload optimization, not escape analysis, object elimination or Goose mission completion. Source commit `bb11f378637f9828765f0963e4848b5cd1a36794`, baseea6ac3f2. Exactly11reviewed files: src/core/{array.c,vm.c,gc.c,util.h,state.h}, src/include/bender.h, test/c/test-array-inline8.c, test/suite-array-inline8.ben, test/inline8-focused.py, test/inline8-measure.c, docs/internals/array-inline8-experiment.md. Observer instrumentation excluded from production source/archive; no native emitter change.

Default compiled-out mode neither reserves nor interprets array custombit0x10000. Experimental compile opt-in BENDER_EXPERIMENTAL_ARRAY_INLINE8 is explicitly64bitpointer-only, actualBenderalignment<=8 and actualslabheader/page/32bytestride proof; tailoffset separately checked. Per-VM BENDER_ARRAY_INLINE8=1 exact initializes birthenable eachinit; oldobjects retain ownership afterbirthdisable. Compiled-in bitreserved for arraytypes generally inclweak; onlystrongVMMAKE_ARRAYn8 births inline. Cextensions that free/realloc/replace/adoptdata or overwriteflags unreviewed/incompatible, runtimebirthoffnotcompatibilityreset. ExistingbuildconfignotABIcertification. Publicconstructors/scratchfallback/unmarshalclassic, serializedflag/opcode/layoutunchanged. Fullownershipcontract in experimentdoc.

v2freeze all11entries reverified aftergates, manifestSHA `9eb08266f7b20a5c966147ed0776c3474e5f525e154c31bf2ae5b296f2b242fe`. v1payloadmeasurement source frozen separately; v2onlyconstructor-relatedchange compilealignmentproof, no hostconstructorallocationlogicchange. Independentreview20ab acceptedv2source/tests+focusedresults; parentauthorizedproportionalbroadergates. No default-on/importdecisionmade.

## Mechanism: actual payload requests, unchanged objects

Historical frozenv1 disposablegenerated-source counter runs nativeOFF/singleVM, sameexperimentalbinarybirth0/1, separatecompiledoutcontrol. ActualfixedCLIcompletion/unchangedworkloaddependencyhashes verified, nohotworkloadrewrite. No instrumented timing claim.

| Workload | MAKE_ARRAY successes | Actual n8 inline births(on) | Array GC births off/on | Backing malloc off→on | Requested malloc bytes off→on | Spills |
|---|---:|---:|---|---|---|---:|
|current library suite69|158|0|517/517|373→373|14992→14992|0|
|decrypt400|19273|17050|20409/20409|19555→2505|1116680→25480|0|
|scattered33|1765|52|2903/2903|2049→1997|13312→9984|0|

Decrypt avoids17050realbackingmallocrequests and matching17050payloadfree calls;1091200requestedexternalbytes replaced by in-object storage. Realloc3366/214816requestedbytes unchanged. Scattered avoids52requests/3328bytes; realloc3254unchanged. Libraryhas0eligible8, no mechanismbenefit. Currentlibrarysourceincludes integrated69assertions and158MAKE_ARRAY, NOT older135birthcorpus. All3controls output/workparity; decryptSHA `c0110a1a41194d5f32f7cf9b4606a2b3d110ef10808da48b879ac729fac727da`, scatteredSHA `ce162d7f645314f10434d214991445bfa00e114467f419c07dc01625c656fa7f`. Librarystdoutempty, suitecompletion69/69 onstderr with wallfield excluded as nondeterministic presentation, not timing evidence.

**GC objects eliminatedZERO.** DecryptarrayGCrequestedbytes653088→1744288(+1091200); sampledslabpages1648→1918(+270), sampledslotbytes5039584→6130720(+1091136), lastsamplepressure+1091200. ScatteredGCbytes+3328/pages+1/slotbytes+3328. HostsizeofArray32/Bender8/privateobject96/tailoffset32/alignment8/slabclassindex0(32)→2(96). These are real GC/slab storage/pressure tradeoffs, not netmemorysaving. Physicalallocatorbytes/metadata not certified by requested-bytecounts.

Slab observations every256successfulMAKE_ARRAY and immediatelypredeinit: maxima of sampledpages/liveobjects/liveclassbytes, not truepeak/residencyintegral. Arenaexistingos_resident sampledseparately. v1RSSactualgetrusageprocesshighwater but instrumentedcode/sampling contaminates comparison; singlesdecrypt-64KiB/scattered+16KiB inconclusive.

## Corrected collector observation, native OFF

v1work_gc counters raw0 are **UNKNOWN**, because gc.c macro requires BENDER_NATIVE_EXECUTORS&&TELEMETRY; BENDER_ALLOC_COUNT alone doesn't enablethem. Do not claim noGCfromv1zeros.

Separatehasheddisposableobserver adds nonallocating ++counter at actual majorbody/globalminorbody/fiberminorAPI/processAPI entry, noallocation/callback/threshold/controlflowchange/nativecompilemacro. Semanticgccollectsmoke reportspositiveactualmajorentry. Fourfixedruns only, not nine-runrecensus: decryptbirth0/1 eachmajorbody1,globalminorbody0,fiberAPI1,processAPI0; scatteredbirth0/1 eachmajorbody1,others0. Includes earlyreturns and nestedfallbackoverlap, NOTsumuniquecollections and notstresscollectionproof. Output400/33parity exact. Correctedcountscope and observerinputs/generatedsource/binaryhashes recorded separately; productionruntimeuntouched.

## Uninstrumented OS high-water controls

After allbuilds/tests stopped, fresh EXACTsource feature-enabled/nativeOFF runtime+originalCLI, noobserver/hooks, samebinary bothcontrols. Two balancedpairs only, orderoff/on thenon/off, actualos.wait4perchildru_maxrss **macOS bytes**:

| Run order | Births | OS maximum RSS(bytes) |
|---|---:|---:|
|0|off|47071232|
|1|on|46759936|
|2|on|46759936|
|3|off|46792704|

Allactualexit0,400frameSHAexactparity. Pairon-off differences -311296and-32768bytes, small/inconsistentmagnitude; **inconclusive robustnetmemorybenefit**, no timing/speedup inference/repeats. GC/slabnotobservedintheseuninstrumentedruns; referseparateobserverevidence, notsamebinarymetrics. Nohostthresholdrelaxation. Binary/runtime/source/dependencyhashes+exactenv/order/exits in evidence.

## Semantic and correctness verification

- Failing-first originalVMtest134 atmissingownershipflag preserved; nofalseoptimizationbaselinepass.
- Frozenv2focused accepted68commandrecords acrossjournals (build/package/smoke included, distinctfromexecutions),2beforeapplicationfixturepackagingsetupfailures separatelyexcluded. Compiledoutlegacycustombit, compiledinbirth0/1; Cinit/reinit/workerlocalbirthstate/rawparkedslotsGC/constructorpublicscratchunmarshalexclusions/cycles/recycle; births0maintainedthroughOOM/spill/fullcharge/nonemptyemptytrim/death/deinit. Lanevalues/cyclesparity; localCmarshalclassicflagdirectlyasserted, lane-receivedflagNOTdirectlyobserved. No additional claim.
- Fatalcombinedfocusedfeatureon/nativeoff Cbirth0/1×arena0/1 andlanguagebirth0/1,GCowner0/processheap/marsh/debug/procstrict/quantum/lanes2. Flags -O1-g-ffp-contractoff-fsanitizeaddress,undefined-fnoomitframepointer-mllvm-asan-stack0; ASANdetectleaks0abort1,UBSANhalt1printstack1.0fatal,13knownstackwarningfiles. Leak/stackinstrumentationoff; heap/global+UBSanfatal. Reusedlateronlywithidenticalsemanticinput/generatedsource/config/ABIhashes, notrelabelednewruns.
- Nativeindexedcounterpartunchangedfixture16/16birth0/1; matchingexperiment+nativeruntime/archive/configuredheader+generatedAOTmacros,7nativewrappersregisteredandpositivecomposed/distinct/exacttail/foldlimbsnativecalls. OrdinaryVMindexedcontrolseparate.
- Sourcecommitteddefaultcompiledoutfresh normal **make-test-equivalent193/193**, profiling enabled/lane0. Rediscovered144.bensuites+48examples+straggler. Newlanguagefixture adds1; prior579counts belongolderrevisions.
- Unchangedstocktools/check-lanes.py **582/582**, default/0/2=194eachincludingstraggler+implicitexit, externalfirstfailuremonitor neverintervened. Explicitread-onlyGitmetadata+uniqueprofilepreflight,profilingenabled.
- Fresh -BMakefeature+nativeruntime/archive/CLI/headerallconsistentdefinesverifiedcompilelog. Birth0/1×9relevantsuites=18 (array-inline8,array,GCowner0,processheap,procstrict,marsh,debug,quantum,nativearrayresult),2scratchreentry,4actualmatching-runtimeN1Cexecutions;allactualexit0. N1fixedrunnerdefaultcompilemodeNOTmisrepresented: transparentfrozenemittergeneration+actualCfixtureslinkfeaturearchive/matchingdefines.
- Broadacceptedcommandjournal224actualexit0records includesbuilds(+2uninstrumentedmemorybuilds), stock582casejournaland4wait4memoryrecordsseparate. Finalbroad811logs scan0fataldiagnostics. NoexhaustiveCartesian/performance/fullprofilerwork.

## Preserved setup failures and review remedy

v1tail-offsetproof didn't proveslabbasealignmenton32bit; v2explicit64bit+actualalign/slabproof fixeswithoutallocatorredesign,defaultoffunaffected. v1testreenabledbirthstooearly; v2maintainsoffthroughlifecycle. v1laneflagoverclaimlimitedtruthfully. v1rawsource/output/manifests preserved, not relabeledv2.

V2nativefixture initiallyfailedbeforeappbecausehardcoded./build/bender absent; nextpackagingattemptcopiedpublicheaderinsteadconfiguredheader, AOTcouldn'tfindbenderconf.h. Bothactualexit1/logs preserved. Finalfaithfulexternalexactsourcecopy+fullsourcehash/uniqueprofile, samefreshnative+featureCLI/archive, REALMakefilepatch-headerrecipe, exactAOTcompiler/header/linksmoke thenunchangedfixture0/1passed. No source/test edits to pass, no weakenedassertions. Correctedexternalroot recorded, failedlogs notsilentlyoverwritten.

## Import boundary

Evidence-only record contains bounded summaries/exactcommands/exits/sourceartifacthashes/selectedcausallogs, notbinaries/wholegeneratedtree. Largeignoredrawrootsretained. Sourceparitywithbb11f378verifiedbeforehandoff. DefaultoffCcompatibilityboundary/64bitlimitretained. Fewerbackingrequests established; largerGC/slabstorageandweakRSSsignalmakeimportusefulnessaparentdecision. No default-on, object-elimination/netmemory/speedupclaim, push/masteredit. Latermaterialization/capture/destination/deopt/BCE/topcaching obligations remain outstanding. ImplementerSTOPPEDafterevidencecommit forparentimportdecision.

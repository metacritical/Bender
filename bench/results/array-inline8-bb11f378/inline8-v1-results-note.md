# AI-authored preserved v1 results and corrected limitations

v1inputhashes inline8-freeze-v1.sha256; exactv1generatedsource inline8-frozen-v1/source/bender.c (also snapshot copy). v1focused49commands all0:12builds/37executions, off/on/combinedASanUBSanon,birthoff/on,workers/parkedGC/lifecycle/exclusions/GCowner0/processheap/marsh/debug. v1does NOT prove lifecycleownership with birthsremainingoff (reenabled tooearly); v2 remedies. Lane values/cycles parity only; local C marshalflag normalizationdirectlyobserved, lane workerreceivedflag NOT observed. Cworkerbirthinit directlyobserved.

v1measure9executions(all0)+2builds nativeOFF. Runtimeoff/on SAME experimentalbinary; separatecompiledoutcompatcontrol. Fullresults inline8-frozen-v1/measurement-results.json, commands exactexits. Decrypt19273MAKE_ARRAY,n8=17050; allinlineon; totalarrayGCbirths20409unchanged. Backingmalloc19555→2505(-17050), requestedpayloadbytes1116680→25480(-1091200), realloc3366unchanged, spills0. ArrayGCrequestedbytes653088→1744288(+1091200); samplepages1648→1918(+270), sampleliveslotbytes5039584→6130720(+1091136), finalsamplepressure+1091200. This is payloadplacementtradeoff, zeroobjectelimination.

Scattered1765MAKE_ARRAY/n8=52, totalarrayGCbirths2903unchanged. malloc2049→1997/bytes-3328, samplepages+1/slotbytes+3328. LibraryCURRENTsuite69contains158MAKE_ARRAY/n8=0, no requestchange; NOT historical135birthcorpus.

IMPORTANT: collections UNKNOWN in v1. Rawwork_gc{major,minor,fiber,process}0 are compiledouttelemetry! gc.c92 guard BENDER_NATIVE_EXECUTORS&&TELEMETRY; BENDER_ALLOC_COUNT alone doesn't enableincrements. No collectorabsence/stressedGCclaim. v2disposablecollectorentryobserver separatelyfrozen aftersemanticchecks, nativeOFF, noalloc/controlflowchange.

Slab samplingpoints: every256successfulMAKE_ARRAY plus immediatelybeforebender_deinit. Max sampled pages/livecount/slotbytes, not exactpeak/integralphysicalallocations. Arenaos_resident from existingstats atsamplepoints is OSresidentobservation notprocesshighwater.

RSS: getrusage(RUSAGE_SELF).ru_maxrss atatexit, macOSbytes (trueprocesshighwater asreportedOS, notsampleRSS). Instrumentedbinary includesrequestobservers/periodicsamples affectingcode/memory; singlesinconclusive. Sameexperimentalbinaryoff/on decrypt46759936→46694400(-65536), scattered44466176→44482560(+16384); no netmemorywinclaim. SeparatecompiledoutbinaryRSSnotpairedrepresentativeoptimization. Parentmayauthorizeatmost2balanceduninstrumentedpairs later, notduringedits/tests; no timingclaim.

v1allcompletebeforev2edits; no broadgates/commits. Frozenproductionconstructor unchanged except v2ABIcompileproof; no reasonrepeatwholecensus solely assert same requests. Preservev1raw exactly, don't relabelv2.

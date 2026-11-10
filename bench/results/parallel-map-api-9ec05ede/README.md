# Explicit bounded `proc/map` API — final evidence

## Scope and recommendation

At the user's direction, this API, its new tests/docs and these experiments were AI-authored and agent-implemented; existing repository primitives retain their original authorship. Fresh branch `feat/parallel-map-api`, worktree `tmp/wt-parallel-map`, base master`9ec05ede`. **No held streaming runtime imports, no C runtime/compiler/scheduler changes, no automatic optimizer.** Library implementation in `src/boot/boot.ben`, explicit public contract `docs/parallel-map.md`, example `examples/parallel-map.ben`, five `test/suite-proc-map*.ben` suites. Frozen source commits`c6e0032c` implementation/tests and`370064a8` docs/example. Final benchmark/evidence-only commit follows, does not alter API or measured build.

Recommend **parent independent review, then conditional integration of this explicit opt-in library API**, not unconditional green/default parallelization. Feature-specific normal/GC/ASan gates pass, generic errors and cooperative cancellation limits documented. Overall ASan18case matrix is16/18 due unresolved baseline stop-pacing assertions; matched master controls reproduce both. No new API-specific failure remained after final freeze, but this is not exhaustive arbitrary-marshaller/native callback correctness. Existing streaming experiment HOLD remains separate and unchanged.

**Performance caveat:** actual safe API has observed~11ms small-work floor; medium test is~2x slower than sequential. Large independent work benefits. This API is explicit policy, not a universally faster map. Earlier application pool benchmark medium wins do not carry over automatically. No thresholds/chunk tuning added after benchmark.

## Public API contract

`(proc/map f input &opt {:workers n :chunk n :sequential false})`, unary Bender function, array/tuple only, ordered array. Workers explicit1..64, default active lanes clamped1..64; chunk1..4096 default16; strict unknown/type/range validation even empty input. Empty, singleton, workers1, no active pool, explicitsequential or worker-lane nested call use ordinary by-reference sequentialmap; **not isolated-copy equivalence**. No global lanes start/stop/restart or autostart.

Parallel workers receive callback copies once/config; mutable captures persist privately perworker, chunk inputs snapshot at submission, results copy. No whole-input atomic snapshot, no concurrent input mutation, ordered values not ordered effects, threaded identity still shared. At mostWworkers andWoutstandingchunks, task/replycapacityW, O(W*chunk)entry—not byte—bound plus O(n)results/callerinput/callbackgraphs. Two private coordination tasks percall, no perchunk tasks.

Callback await support is limited by existing shared-stack ancestry: direct and single protect await examples work, but nested defer/protect/with guards around awaiting may fail remotely; no blanket yield-safety claim. Generic remote callback/encoding worker failure, not preserved originalexception; source argument/config/submissionencoding errors rethrow. Private coordinator uses existingdefer/protect safely without shared ancestor; watcher roots actual invokingfiber and percallstate pending/result-published/abandoned, cleanupclaimedonce, normaljoin before resultpublication. Dead/error invoker requests async best-effort cleanup; pending/debug/manuallyabandonednonterminal coroutine not cancellation.10ms pollinterval NOTbound if schedulerblocked. Nativeblocking/nonreturningcallbackmay outlivecall. Errorcleanupneverjoinsindefinitely, primarycallercancellationpreserved. Existing source-encoding panic buffer/partial-transit-reference leaks AND custom decoder exception-safety hazards are not repaired; delivered errors do not prove full reclamation. See docs/parallel-map.md static source citations; no quantitative leak measurement.

Cleanup closes only ownedchannels and nonblockingtries existing lanecontrol`[:kill full-generation-serial reason]` for ownedremoteworkers. Saturatedctl can refusekill; callback maycontinue untilcooperative return/await. Internalpayloadtypes selected toavoidarbitraryencodingcallbacks; eachcleanupactionprotected,synchronous selectedAPIoperations, no fallible formatting maskingprimaryerror. See docs forrouting/generationandwhy notremoteproc/killmode0.

## Reproduction / frozen artifacts

BinarySHA256`e933384514b4a34f1d3b92103cb8b7a9ea012bb22a4c2292636619cea1ca02af`;archive`2a1d1ce033332e65a0f60b6f37c9c883f23bbebb350e365b9c6716845e37a29c`. Same before/after finalgates/bench; default interpreted build, noAOT/nativeexecutors. No measuredartifact rebuild byfixtures. Sourcebase`370064a8` inJSONprovenance;finalevidencecommit doesnotchangebinary.

All inherited BENDER*/JANET* controls cleared forverification; supported private AOT/cache rootsunderworktree; **NO BENDER_NO_PROFILE duringfullmake/checker**, realPGOdumps inlogs. Fullgate commands+env+hash+returncode in`full-make.json`/`full-lanes.json`;logsretained.

### Final verification

- Finaltargeted **30/30** =5newsuites×lanesunset/0/2×arena0/1,`BENDER_GC_VERIFY=1`;`final-targeted.jsonl`,actualexitcodes. Earlier18case/stress evidence not mislabeledfinal.
- **Full make test exit0**,378.473s, all5newsuitesincluded: API51asserts,lifecycle20,resources4,livenesschild1,saturatedchild1(allinternalchildassertionsverifiedbeforeexit).
- **Full tools/check-lanes570/570 exit0**,1141.703s, default/0/2 each190,afterfullmake strictlySERIAL.5newsuites andexampleincluded ineachmode. Uniquecheckoutput/privatecache/AOTroots; no shared/tmpfixturecollision. No FAIL-stringheuristic(negativeDCEtestoutputcancontainFAIL).
- API checks ordered137inputs/chunk1/7/64/4096,empty/single,invalidoptions,capture/inputmutabilitysequentialdifference,normalroot/sharedtask/mainproc/privatecaller,nestedworkerfallback,no globalpoolchange/unrelatedactorinterference.
- Lifecycle actualshared `ev/go FUNCTION`,mainlaneprockill,privatefiber,rootcatchingdeadlineandcontinuing; exactcallercancelreason; callbackawait/false/nil; forcedworker/coordinatorfault; latebufferedreplyafterabandon; genericcallback/resultencodingfail; initialization/taskencodingfailure. No productionfault hooks(coordinator identified usingexistingev/all-tasks/debugstack).
- Resource evidence: no NEW active task IDs (remaining set is a subset of baseline) and PID baseline after40success+40errors,not justPIDcount; watchdog/yield observesactualtasktermination(not sleepreadiness).
- Saturatedctl historical evidence: manual try-give kill refusal; caller canceled before blocker release; eventual workers settle. This does NOT observe the API's own cleanup kill refusing while full or coordinator/watcher exiting before release. The original sleep-window fixture later timed out; its cause remains unknown. Deterministic fixture replacement and final exact-tree verification are separately recorded in sibling parallel-map-api-review-f016e8b2 and parallel-map-api-final-585305fc; do not treat this historical result as stronger saturation proof.

### ASan: overall16/18, baseline issue unresolved

Frozen gitarchive`370064a8` built separatelyunder`build/api-asan-source`;`-O1 -g -fsanitize=address -fno-omit-frame-pointer -mllvm -asan-stack=0`,leaksdisabled,GCverifierarena0/1. **NewAPI10/10 casespassed**, relatedproc/ev/codecache6/6passed. No`ERROR:AddressSanitizer`;stack-switch/no-returnwarningsretained. Overall**16/18**,notgreen:existing`p2-stop-pace` thresholdmax4864>1024 botharena0/1,exit1.

Oneboundedmatched master`9ec05ede`ASancontrolperarena,sameflags/env/hostseriallyafterfirstmatrix,beforefinalperf: **bothalsoexit1 max4864**. Logs`asan-master-a0/a1.*`,buildlogretained. Stopfixturedoesnotinvokeproc/map;matchedbaseline supports preexistingproblem butbootimagechangescanalterallocation/scheduling,so not proofuniversallyunrelated. No thresholdloosened,noschedulerfix,noretryuntilgreen. Parent should keepunresolvedlifecycleissuevisible inintegrationdecision.

### Intermediate/failing-first evidence (kept separate)

Baselineproc/mapunknownsymbol compilefailureexit1,`failing-first.log`SHA`578c3283b4e0c255353af2707e88f6a277f36f45519f69872728ebb22ece3df7`. Initial51/51 fasttests partialonly: latercancellationexposed nestedprotectedawaitundersharedstack,exactruntimeerrorretained. Initiallivenessparseerrorcorrectedbeforefreeze. `architecture-spike.md`and3primitive privatefiber/coordinator/sharedcallerprototypes explainminimalfixandlimits;firstproc/selfspikefailedbecauseenvlookupnotnativeprocidentity,correctedproc/self-pid. NoCfix/featuremask. Alllogs/spikessaved,notincludedfinalpasscounts.

## Actual API benchmark: replacement96/96

Benchmark`bench/cross-runtime/proc-map-api.ben`:4096independent scalarjobs,exactSAMEkernel eacharm`sum((17*id+j)mod1009)`,rounds0/100/10000. Sameclosedformper-jobexpectedarray computedbeforestart;eacharmdeep-equalitychecksorderedfullresults. No optimizer/AOT/kernelchange. Compact scalarinput,notlargecopybenchmark. Source/APIinputsnapshotsemanticsremainexplicit.

Modesseq/perjobactors/api16(defaultchunk)/api64,lanes2/8,4Williamsbalancedreporders => **96/96 exits0+correctmarkers**,90swatchdog(stoponinvalid),serial,alloutliersretained. Clearedinheritedruntimevars;benchmarkonlyNO_PROFILE=1,BENDER_SPAWN_BATCH=1,CODE_CACHE=1,noSTREAMcodeonbranch. Globalpoolownedbybenchmark,startoncebeforework/stoponceaftervalidation. No startup/restarthiddeninsidework otherthanactualAPIownedworkers/privatecoordtasks.

**Original96trials are superseded for lifecycle comparison**,notmixed: earlierbenchperformedextraseparateAPIplacementinvocationafterworkbutbeforelifecycleend,contaminatingAPIe2e. Alloriginalraw`benchmark.jsonl/bench-r*`retained. Replacement`benchmark-v2.jsonl/bench-v2-r*`removesdiagnosticfromtimedprocessENTIRELY. Fourseparateuntimedplacementcompanions2/8×chunk16/64passedshowallrequestedlanesexecuteAPIcallbacks;**notclaimedtimed-joboccupancy**. Actorsrecordactualpositivecallbacklaneinline;APImeasuredkernelhasnodistributioneffects. Noestimatedsubtraction.

Timingdefinition:
- `lane_start_ms`:explicitglobalpoolstart(noneforseq).
- `work_ms`:actualmap/actorscomputation+resultcollection;**APIincludesprivatecoord/workerconstruction,copyingandOWNEDworkersuccessjoin**.
- `total_before_validation_ms`:globalstart+work.
- `validation_ms`:SAMEordereddeepcheckallarms(noextramap).
- `shutdown_ms`:globalpoolstop(noneforseq).
- `end_to_end_ms`:allabovefrombeforeglobalstartthroughglobaljoin;excludesinterpreterboot/finalprinting.
- externalreal/user/syssecondsandRSSBYTESincludefullprocess/report/exit. RSSMiBdivide1048576. CPUtimeNOTpagingimmunity.

### Replacement medians ms, work / full lifecycle

|Rounds/job|Lanes|Sequential work/e2e|Actors work/e2e|API16 work/e2e|API64 work/e2e|
|---:|---:|---:|---:|---:|---:|
|0|2|0.334 /0.831|23.721 /24.694|10.982 /12.032|11.177 /12.274|
|0|8|0.323 /0.804|27.133 /29.149|11.456 /13.205|11.811 /13.598|
|100|2|5.802 /6.305|23.050 /24.420|10.738 /11.690|10.726 /11.674|
|100|8|5.713 /6.178|26.685 /28.448|11.133 /12.931|11.701 /13.625|
|10000|2|596.450 /596.980|331.157 /332.144|317.823 /318.841|323.361 /324.372|
|10000|8|603.345 /603.852|100.276 /102.029|91.775 /93.867|97.791 /99.505|

Defaultchunk16 isfasterthan64large mediansinTHISreplacementmatrix;priorunprotectedapplicationpoolchunk64winsnotgeneralized. Large8laneAPI16e2e~6.43xseq;vsactor median~8%lower,butpairedactorcomparisonmixed(oneAPIrepworse),notuniversalAPIbeatsactorsclaim. **Medium8laneAPI16e2e2.09xSLOWERseq**,all4pairsworse. Tiny sequentialoverwhelminglyfastest.Observed11–12msfloorconsistentwithsourcewatchtick/successjoin design,butnoinstrumentedexactattributionandNOtuning.

Pairwisee2eratiossamework/lanes/rep:
- medium8laneAPI16/seq2.0706,2.1591,2.0630,2.1229;range12.486–13.611ms.
- large8laneAPI16/seq.1916,.1576,.1534,.1519;API16e2e92.741–113.236ms;API16/actors1.1338,.9063,.6869,.9510.
- large8laneAPI64/seq.1581,.2229,.1734,.1523;e2e92.961–133.551ms;API64/actors.9361,1.2818,.7768,.9532.
- large2laneAPI16/seq.5303,.5162,.5359,.5380;e2e315.614–326.518ms;API16/actors.9601,.9754,.9508,.9708.

Fullphasevalues/min/max/reps,real/user/sys/RSS in`benchmark-v2-summary.json`;compacttables`benchmark-v2-distributions.md`;allrawtrialoutput/hostsamplesretained. Nooutlierdeletion. ActualAPIplacementcompanionssample2lanes2064/2032(chunk16),2048/2048(chunk64);8lanesallpositivecounts(e.gchunk64512/512/576/512/512/512/448/512 unorderedmapkeys). Purekernelmeasuredoccupancyunknown,noinstrumentationclaim.

No additional benchmarkresponsivenessprobe inactualAPI96matrix: deterministiclifecycle/backpressure/saturationtests establishboundedprotocolprogress,notcontinuouslatencypercentiles. Earlierapplicationpoolprobeevidence doesnotbecomeactualAPIp95claim.

### Hostconditions

Replacementmatrixload2.74–2.84,swapoccupancy1783.25–1791.25MiB. SummedtrialintervalhostwidePageins8622,Pageouts86,Swapins374,Swapouts0,16KiBpages. Activepagingpresent;hostshared,countersnotattributableentirelytobenchmark. Only4reps/scalarkernel3costpoints:exploratory,nouniversalprofitability/crossover/chunkoptimum. Earlierfullcheckergateloadspike13.37notconcurrentwithperf;buildswerefullyfinishedbeforematrix.

## Remaining review / limits

- PublicAPI~186bootlinesincludingownershiptopology;parent shouldreviewphase/cleanup/invokerlifetimesandinternalnonblockingkillprotocolbeforemerge. NoCABIchange.
- Cooperativeschedulerassumptions,customdecoderhazards,nativeblockingcallbacks,manualnonterminalcoroutineabandonmentexplicitlimits;notstructuredcancellationofallusercreatedchildren.
- Errorcleanupcanleavecallbackrunningifctlrefuseskillandcallbackneverreturns;closesownchannels,doesnotpromiseinstantactorjoin. Normalreturndoesjoinownedworkers.
- SourcefunctionconfigcopiesO(W)andinput/resultbytesunbounded;no universalmemorycap.
- InitialsmallAPItestsuccesswasinsufficient,correctedprivatecoordtestedactualsharedcallers;allintermediatefailuresretained.
- Ripwirepack/impact/callersusedbeforebuild;finalsitu/qualityshowsnoindexedregressions,but**.benisnotindexed**,test_gateexplicitlyrefusedboot.ben. Therefore0qualityfindingsisNOTvalidation/coverageproof;manualreviewandtestsareevidence.
- No automaticoptimizer,no lane-defaultchange,no streamingintegration,no push/rebase/merge. Parent decidesconditionalintegrationafterindependentreview;baselineASanstop-pacing remains unresolved ratherthanrelabelledgreen.


## Independent-review clarification (post original measurements)

Public callback await support is scoped to existing shared-stack ancestor constraints. Direct and one protected await are positive examples; nested defer+protect/with-style guard awaits can fail on parallel workers while the sequential control succeeds. A diagnostic shared-stacks-off control pins the distinction, not a recommended global API fix. Focused registered tests now cover the pinned example and actual watcher fault. Startup parked-spawn and external-user-channel cancellation remain coverage gaps, not proven defects.

Resource tests prove no new active task IDs (subset baseline) and PID baseline, NOT exact task equality or complete allocation/transit reclamation. ASan leak detection was disabled. Static existing source-encoding panic can strand its malloc buffer/partial transit refs (ev.c1176–1188/1887–1902;marsh.c485–499), in addition to custom decoder failure. No leak quantity measured. Earlier measurements belong to binary e9333845...; review remedy changes docs/tests plus boot docstring/image, with executable implementation verified unchanged separately. New final artifact/gates are in sibling parallel-map-api-review-f016e8b2 evidence; do not relabel original ASan16/18 green.

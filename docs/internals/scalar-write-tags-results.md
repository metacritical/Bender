# Phase2: verified successful-write tags, narrower exit code

**AI-authored proof/emitter/tests/measurement; user-directed.** Baselineffa8efde.
C/originalbytecode retained, no runtimebehavior/IR/JIT change. This completes
the bounded materialization-specialization phase, not the private-call phase.

## What changed and why sound

New118line `tools/bytecode-write-tags.ben` first freshly verifies existing M1
scalar contract, decodes every originalword and recomputes transfer/effects for
every reachable selected instruction. It records actualdestination successful
AFTERtypes (aliases consume BEFOREsources); deterministicunion over ALLreachable
writes gives singletonnumber/bool/nil or nofact if mixed/unknown/neverwritten.
CanonicalimmutableT binds rawidentity/fullscalarcontract/sortedfacts/allwriters;
strict type/key/fuel/depth verification recomputes rather than trusts hints.

The crucial fact is **IF WRITTEN, the value has this representation**, not that
an incoming slot always has this type. Conditional carry can begin as a heap
root. `native-scalar-loop.ben`421lines uses singletonfacts ONLYINSIDE existing
actualdirty predicate; zero-trip/nonwriting path keeps boxedroot untouched,
earlier numericwrite+later skippedarm retainsdirty and flushesnumber. Mixed
bool/nil/number writes retain oldruntime dispatch. All tag/dirty stores, entry
initialization, arithmeticfinitechecks, originalPC exits, retirement/poll/GC
boundaries unchanged. Facts apply equally to rangeFAST/CHECKED clones.

Opt-in **BENDER_NATIVE_SCALAR_WRITE_TAGS=1**, defaultOFF. Lazychecker onlyscalar1+
flag1; missing/invalid/emptyfactset keepsoldemission. Ccompileflag0 restoresold
tagdispatcher/nohook; env0exactpriorbytes. Separatetaghook(header)proveschecked
factselection, NOTthataparticularconditionalwriteexecuted.

## Correctness gates

-312/312adversarialanalysisassertions: rawidentity/fullscalar/writer/tagfacts,
  forged/mutable/cyclic/oversize data, stale metadata, aliascopies,mixedtags,
  unreachablewrite handling, conditionalroot successfulwrite vsentrytype.
-9native configurationspass: budget1/2,portable,NONNANBOX,nointerrupt,Ckill,
  qualifiedASan+UBSan,env-off,andRANGE1/TAGS1composition. AlloriginalPC/fullstate
  generic/current/tagged/VMparity; oldroot/debug/retirement/overflow oracles reused
  unchanged. Newcarried-write .5 flushed afterlaternonwriting iteration,
  parkedheapmutation survivesfreshentry+GC. SingletonNILunit309/319/329 tests
  directnilwrap with incomingheaproots, zero/nonzerotrip,Q0/1/2andGC. Notcounted
  asordinarysource activation.
-Normalcallgraph/native_init exactsource4targethooks tags1/1/1/2; CPPkill/env0
  taghooks0yet checkedscalarcontinuesactive. Rangecombo bothhooksets1/1/1/2.
-4actualsource env-offemittedfilesbyteidenticalPhase1baseline; newnormalbefore
  C exactcmpPhase1normalbefore. No existing frozenstudy sources changed.
-Finalbroadnative156suites32,761/32,761assertions0skips,examplescompile-only;
  offgolden492byte-identicalffa8efde. ExpectednegativePGOparityerrors notfailures.
-Sanitizer retainsknown customstack __asan_handle_no_return warning(issue189),
  no warning-cleanclaim. Independentstrongsource/checker/emitter/tests/logaudit.

Two testintegrationfailures retained: `tv/analyze` imported in compilednested
scope instead oftop-level (fixedtestimport); nointerruptoracle erroneously
expected firstpostludePC13 instead of executor's finalunexecutedRETPC16 (fixed
with17wordsource-layoutassert). No productionsemantics weakened tofix tests.

## Actual final linked machine evidence

Before/afterrangesextractedfromexacttimedMachOandindependentlymapped/rehashed.

| Function | Before bytes/staticinstructions | After | Difference |
|---|---:|---:|---:|
| branch-weighted |1584/396|1584/396|byte-identical|
| branch-extra |2052/513|2052/513|byte-identical|
| branch-copy |1612/403|1612/403|byte-identical|
| branch-root |1760/440|1640/410|-120B/-30staticinstructions|

Rootshrinks6.82%; total7008→6888B(-1.71%). Removed duplicateinnerCBZ/tag/nilcold
stores at root normal/failure/interrupt exits. **Necessary outerdirty CBZ stays**
and guards conditionalnumericcarry store. Arithmeticfinitechecks andfirst/
steady/genericpollcallsremain. Otherthree identicalfunctions were already
optimizedbyClang: don'tinventtheircodequalitygain. These staticallpathcounts
exclude sharedVM/call/reset/pollcallee, not dynamicallyexecutedloopcounts.

## Distinct frozen before/after experiment

NewN125000,scale.25,reps28 =3.5MTIMEDloopiterations/child +oneuntimed125kpreflight.
Same4originalsourcefunctions/copycutoff2/rootopaque. RANGE0both, TAGS0vs1sole
producerchange, commonruntimeobjectsharedwithintelemetryclass, O3strictFP/noLTO
Appleclang21/M1/macOS26. Timing fullreset/args/continue/preheaderlooppostlude/
resultbitchecks/checksum; source/load/fiberalloc/publication/preflightexcluded
inner, includedwholeprocessPMU. No realtimeloading/JITornewABI.

24no-clockvariant/native/activation/interpretercontrolsallanalyticbitsmatch,
FPCR0,actualcall1timed0,nullclock. Timedhooks/telemetryoff. Fixed8alternating
pairs/case+onewarmup/variant/case=64kept+8warmALL72pass. No retries/outlierdrop/
retuning. Seed20261123globalfixedcase/metricRNG10000pairedbootstrap8pairs,
95%indices249/9749, exactlysealedbeforetiming.

| Function | Before median | After median | Pairedafter/before [95%] |
|---|---:|---:|---|
| weighted |9.716ms|9.452ms|.9951 [.9708,1.0222]|
| extra |9.726ms|9.783ms|.9925 [.9401,1.0261]|
| copy |9.682ms|9.674ms|1.0075 [.9954,1.0193]|
| root |8.679ms|8.674ms|1.0011 [.9888,1.0132]|

**No elapsed-time improvement established: allintervalsinclude1.** No process
retiredinstructionratio interval excludes1 either (~.9994/.9994/1.0000/.9996).
This is consistent with exit-onlyfewinstructiondifference perfullcall, not an
innerloopoptimization. It doesnotprove zeroeffect on everyworkload.

Processcycles COPY has a smallintervalbelow1, GM.9932603[.9904469,.9967322],
despitebyte-identicalCOPYexecutor. RecordbutDONOTattributeit tospecializedwork
orclaimthroughputgain; wholeprocessstartup/preflight/layout/scheduling differ
frominnerROI. Othercyclesintervalsinclude1. Rawresourcesretained, noPMU
startupsubtraction orhotloopnormalization invented.

## Decision and audit

KeepOFF/default opt-in: demonstratedcodesizecleanup+correctness, NOTspeedup.
Phase1rangealsoOFFandunchanged. No newSBCLretiming/parityclaim; prior2.32–2.77x
fullcallgap cannotbeupdatedbydividingthesedifferentprotocoltables.

Independentreviewer rehashedall60inputs, auditedall72statuses/commands/oracles/
FP/modes/callcounts/descriptorpolicies and rawJSON/PMU equality, independently
recomputedall12summaries/seededintervals EXACT, and verifiedall8machinebyte
ranges. Reviewerexecutedno workloads/builds/tests/timings. Source/codegenauthors
didnotexecutethemeasurement; parentcentralizedexecution.

[Protocol](scalar-write-tags-measurement-protocol.md),
[durableevidence](scalar-write-tags-evidence/). Private root
`/tmp/bender-write-tags-99NvnkwQ`; finalnative9matrix
`artifacts/native-scalar-write-tags-d8lCSXta`. PretrialmanifestSHA
4c744a4ce845bd1d03e866c8649168e5a4ae5373b51166704e6a44029d7e3de5.
No runtime/compilerbehaviorchangeoutsideoptin, no push.

## Remaining Phase3

A real verifiednativecaller→privateunboxedcallee ABI stillneedsboundarydesign.
ExistingTierA alreadyhas typedCcalls; adapterunwrap→doublehelper→reboxalone
isnotthatsameobjective. Eagerhelperexecution inparent aftercall_enter butbefore
trampoline--chainbudget isUNSOUND (budgetexhaustion parkschildPC0 vsafterhelper
RET), and can bypasspostGCdebug/identityre-gates. DoNOTimplementthatshortcut.
Safeordinaryleafhelperafterchildentrygate canbe preparatorycoverage,butnot
substituteobjectivewithoutdisclosure. Preserveframes/collector/polls/state;
Phase3remainsPENDING, broaderunboxing/SBCLparityunfinished.

# T2: guarded typed opcodes and whole-program AOT inference

AI-authored read-only design under user direction, pending independent review. **No implementation, builds, tests, workload runs or timings were performed for T2.** Inputs: `aot-typed-opcode-inventory.md`, `aot-phase3-plan.md` TrackT. AOT analysis time is not a constraint: analyze surrounding code and the full reachable callgraph, solve to a genuine fixpoint, use PGO as candidate seeds, persist derived facts and inject them as hints during bytecode generation. Neither user hints nor inferred/observed types authorize unchecked execution. Both use the same guard/fallback path; a mismatch must preserve generic language behavior, never introduce a hint-violation panic.

## 1. Required semantic separation

Maintain three distinct products:

1. **Semantic may-facts:** sound overapproximations of values at exact original-PC boundaries, including unknown external calls/mutable captures. Used to prove downstream facts without speculative assumptions.
2. **Specialization candidates:** userhint, PGOobservation or heuristicinterprocedural expectation. May select a typed opcode/guarded specialization, never itself a proof. Preserve provenance/conflicts rather than forcing allpaths to agree with a hint.
3. **Guarded facts:** a candidate plus an explicit runtime guard, success edge, covered slot version, lifetime and original-PC fallback. Only these facts can justify unboxing/check elision in compiler/native paths.

Bender NUMBER is boxed binary64, not an int64tag. `:long/:i32/:u64/:float` describe requested ABI representations, not arbitrary semantic number facts: integerconversion requires exactintegrality/range/sign/negative-zero policy; int/u64abstract remains a different semantic domain. A NUMBERtag proves neither finite nor exact-int nor bounded. Hintedreturntypes must not force a lossy conversion or lie about an overloaded result. Wronghint may cost guards/fallback, never change results, effects, polls, errors, GC roots or frame visibility.

## 2. T2-fix FIRST: mismatch-panic inventory and correction

The correctness-first work is separate from newopcode/inference enablement. These source sites presently emit wrapper hint/dispatch mismatch panics or missingfallback failures:

| Site | Current generated failure | Required fallback design |
| --- | --- | --- |
| `tools/callgraph-wrappers.ben:64–88`, especially88 | wrapper-for argumenttag mismatch incrementsguardcounter then `bender_panicf("native ... argument ... wrong Bender type")` | guard-before-unbox; call exactrootedoriginal boxed function with unchangedargc/boxedargv; do not enter rawkernel |
| samefile167–169 | exactnativearity panic | pass originalargc/argv to boxedoriginal so genericoptional/vararg/arity behavior and actualerror text/PC are authoritative; not nativewrappererror |
| `tools/callgraph-dispatch.ben:136–138` | single-dispatch wrapper aritypanic | same boxedoriginal fallback before indexingargv/switch |
| samefile149–154, especially153 | untrainedtag with no registeredfallback panics | installer must retain/validate rootedoriginal before replacement; if unavailable, **do not install/enable** specialization. At runtime use identityboundfallback, not globalname-only lookup |
| samefile197–205 | jointwrapper aritypanic198 and missingboxedfallbackpanic205 | identical guard/fallback/installation rules; alloutofsamplejointsignatures gooriginal |
| `tools/callgraph-linkage.ben:124–130`, especially128 | guardmiss normallyfallsback, but missingVM-localoriginal panics | make originalavailability an installationinvariant; fail installation and leaveoriginalbinding unchanged rather than publish unusablewrapper |
| `tools/callgraph-wrappers.ben:40–50`, especially42 | protectedpure-leaf guardmiss fallsback correctly, but missingoriginal panics | preserveexistingguardedfallback; requireoriginalrooted/available beforeactivation, never emit callablewrapper without it |

`callgraph-wrappers.ben:52–58` are installercontract/refusal panics, not value-hint mismatches. Convert optimizationinstaller refusal to leave-original/diagnostic where practical; invalidexplicitinstaller API arguments may retain genericAPI error, but cannot turn a valid program's wronghint into panic. `infer.ben:30–35`, `callgraph-ctypes.ben:40,109` explicitly document fail-loud hint doctrine; update thosecomments with the new contract, not only generatedC.

**Related unsafe domain guards must be audited before enabling inferred hints widely:** TierA emits `abort()` for int/u64/range/bounds assumptions in `callgraph-tier-a-flow.ben:248–277,369–382`; additional emitted abortsites `callgraph-tier-a.ben:694,871,919,957,1011,1049,1162,1169`. Some represent real genericlanguageerrors, others speculativePGOnonnegative/domains. Neither processabort nor rerunning an effectfulfunctionfromentry is a correct genericoriginal-PC fallback. Until a particularrawkernel has a guard-before-any-effect entry proof or deopt/materialization map, **refuse its nativeinstallation**, preserving original. Pure side-effect-free kernel may fallback atentry only if noobservablepoll/error/effect hasalreadyoccurred. This is a correctness prerequisite, not a promise to convert every abort to an entrybender_call mechanically.

**Not incorrectly labeled hint bugs:** `callgraph-ffi-alias.ben:75–80,224–235,283–284,315–316` are explicit foreignsignature/struct/installation contracts, with their own originalFFI semantics. Do not silently replace an FFItypeerror with arbitraryBenderfallback. Any AOT-replacement wrapper using thosepaths must retain the originalFFIalias/shim as fallback and verify that errorsemantics match; foreignABI conversions are not inferredlanguage numericproofs. Core `bender_getinteger/number` typeerrors in actualcfuns likewise remain genericsemantics, not hint-violation errors.

### Identity and rooted originals

Unify currently separate pureleaf/linked/dispatch originalregistries around an immutable per-specialization key bound to exactdefinition identity and **actualclosureinstance when captures exist**. Root originals in VM-owned GC storage before publishing wrapper; distinctsame-defclosures cannot share capturedvalues. Do not key fallback only by functionname/source spelling. WorkerVM/imageinstall must establish originals beforeexposingwrappers; a failedinstall leavesoriginal untouched. Keepdebug/profile/trace gates and existingCframe/callpoll/GCsemantics—using `bender_call` is not permission to omit prior frame observations. Never recurse fromwrapperfallback backintothesamewrapper; retain the unreplacedoriginal or markedgenericentry.

## 3. T2a: typed opcode family and actual fast paths

### Existing numeric aliases

Current `ADD_NUM/SUBTRACT_NUM/MULTIPLY_NUM/DIVIDE_NUM` (`bender.h:1965–1971`, `bytecode.c:119–122`) already expand `vm_binop`, whoseNUMBERfastpath does directdoublearithmetic and whosefallback performs genericoperator dispatch (`vm.c:873–890,2777–2787`). Therefore do **not** claim merely rewriting the spelling creates a newunboxingfastpath or measuredspeedup. Introduce a namedtyped-handler helper that makes the path explicit and independently auditable:

```text
snapshot boxed operands, NUMBERtagcheck → unwrapdoubles → one exact original operation
→ bender_wrap_number → originalPCnext;
otherwise execute the original generic vm_binop slow branch at the SAME PC.
```

Do not re-enter a generichandler in a way that double-ticks/polls/collects or repeats checks with differingaliasedsourceversions. Share factoredslowbranch rather than duplicatestate/errorlogic. NUMBERincludesNaN/Inf/±0/subnormals; arithmetic strictFP/order/boxing identical. Existingopcodes retainmeaning, no mandatoryentrytypecheckpanic, no rawABI or newnumericvalueclass. `divd` retains allnumericdividecases and nonnumericoperatorfallback as N1 documents.

### New aliases, appended only

Firstappend numericorderedcompare aliases for LT/GT/LTE/GTE and equality/inequalitynumericcandidates, using sameSSSoperandformat; immediatealiases only if independentcoveragejustifiesopcodebudget (existingSSI immediatesalreadycheckoneoperand). OrderedNUMBERfastpath produces exactsameboolean; otherwise original `bender_compare`/equalitysemantics, includingNaN/signedzero/abstractcomparison. GenericEQUALS is not orderedcompare—share its original `bender_equals` fallback rather than assumecomparisonzero means equal. A speculativeNUMBERhint never changes equalitybetween nonnumbers.

Nextappend **domain-explicit** guarded bitwisealiases: int32 BAND/BOR/BXOR, unaryBNOT only after independentlymatching itsoriginaldomaincheck, signed/unsignedshiftfamilies separately. Fastbranch requires NUMBERtag+originalintegrality/range predicates and identicalmaskedcounts/wrapping withinVMdefinedCdomain. A failedtag or domaincheck goesoriginalgenericinstructionatK; invalidnumericrange then raises itsnormalVMerror, not hintpanic. Negative/nonnumericuint32lhs mustnotenterunsignedfastpath. Unsigned8maskimmediatesCU and signedsmallshiftimmediatesCS remain distinct; do not repurposeformatbits. Cases whereVMsignedCbehaviorisundefined cannot acquire a broad “typed equivalent” claim: keepgenericoruseexplicitconservativefastdomain andfallback outside, as mainregionv1does.

### Format, decoder and image compatibility

Retain32bitwords/currentoperandwidths and7bitopcode+breakpointbit. Appendenumvalues, neverrenumberoldones; updateinstructionformats/nameassembler/disassembler/VMcomputedgoto+switch/verifier/nativecanonicalizers/inferenceallallowlists together. Addbuildassert `JOP_INSTRUCTION_COUNT<=128`; no reusebreakpoint/highbits tofitfamilies. Ifaliassetexceedsbudget, reducefamily/stage or useexistingguardedopcodes—not silentformatwidening. Reserved/genericfallbackopcodealiasmap mustbeversioned and exhaustive.

Oldimages retainoldwords/semantics; newruntimereadsupportedoldformat. **Oldruntimecannotexecuteunknownnewopcodes:** metadata/headercapabilitymustrejectnewimagecleanly or compatibilityserializerloweraliasesbacktogeneric samearity/formatwords; merelyappendingdoesnotmakeoldruntimescompatible. Marshal/unmarshal verifier checksrequiredopcodefeatureversionbeforeexecution. ExistingfourNUMaliases retaincurrentmeaningandoldnumberings. No sidecarfacts trustedonunmarshalwithoutidentity/guards. Opt-inphase typedemissionoffmustpreserve492goldens; enabledgoldensaddnewexpectedcases/generationstamp consciously, not normalizeactualruntimeidentity away. Debugbreakpoints/PCs/source maps unchanged if onlylowopcodebitsrewrite; insertedguardsneedseparatemetadata ororiginal-PCmapping, notbranchretargetguessing.

## 4. T2b: compiler-local inference and hint injection

Currenthook `compile_api.c:168–176` finalizesoptimizedFuncDef then `benderc_numeric_finalize`; existing `compile_numeric.c:26–101` accepts only straightline/allnumericparameterhints, linearbool-arrayexpectations. Keepthismoduleentrysmall, splitnewCFG/typeflow/guardplans intocohesive `compile_typeflow.c`, `compile_typefacts.c` andheaders/buildlists rather than growbytecode.c or vm.c.

Analyze finaloptimized originalCFG with explicitpreds/succs/use-defversions:

- literals: actualNUMBER/BOOL/NIL andconstantbits (do not inferfiniteNaN/Inf); localmovescopyfact beforekillingdestination;
- arithmetic: guardednumericoperands imply NUMBERresult; generic overloadedresult is TOPunless allpossibleoperandssemanticNUMBERor aguardedsuccessedge controls it; literalimmediate rhs remains exactintconstant;
- comparisons: ordinary resultBOOL whereVMguarantees, operandnumbercandidate doesnot implysuccessfulrangeproof; equality/ordered predicatesdistinct;
- loopcounters: initializedliteral/unitincrementcandidate→NUMBER/integralityonlywhenrange/exactnessproven; reusecounterproof fori32 wherevalid, never “all forindices are int32”;
- hintedparams: candidatefactatentry withguardobligation, not unconditionalsemanticseed; anysubsetofparams supported independently, unlikecurrentallparams gate;
- callreturns: directcallee summary andidentityguardcandidate, boxedretstoredfirst; validateatreturnedgebeforeunboxingdownstream;
- captureLDU: freshboxedload invalidatesdest; checkedcandidateguardatthatread'ssuccessor, no cachedcaptureacrossiteration;
- unknown/effect/call: killdependentrange/shape/aliasfacts; infer semantictypesonlyfromknowncontracts. Branchjoins unionsemanticmaysets; conditionalguardenvironments intersect justifiedfacts perpath; sourceoperandaliases readbeforewrite.

Compilerselectstypedaliaseswhenever acandidateorprovenlocal NUMBER/domain expectation exists; handlerguardremains. Removingoperationguardneedsdominating guardplananddef-usevalidity, separatenativeloweringauthority. No frontendTYPECHECKopcode foruserhint—itthrowsandviolatesfallbackcontract. Baselinebytecodecanusetypedaliasthatfallsbackinplace; optionalfunction-entryguarded fastclone routeswronghintto preservedboxedgenericbody beforeeffects. Neitherapproachneedsexecutingmacrosagain.

Userbindinghintidentityremains expandedunambiguousliteralchild (`specials_def.c:418–428,467–501`); inferredfactsimportexactchildmapping, notsource-regex/name. Hintsprovidedarehonoredbyattemptingguardedspecializationwhereoperationcoverageexists; anunsupportedhintproducesdiagnostic+genericcode, neveruncheckedcodeorcompile-timefabricatedtypeproof.

## 5. T2c: whole-program AOT fixpoint, closures and PGO

### Genuine monotone finite analysis

Existing`infer.ben:781`eight-roundcapcanstopbeforepropagationstabilizes. Do not replace8witha biggernumber or loopthecurrentambiguous`:unknown`join unchanged: currenttypejoin47–72usesunknownas“noinformation” in somecaseswhilecommentscallittop. Defineexplicitlattice:

- bottom=unreachable/noobservedsemanticflow;
- finitepowersetofsemanticBenderTypeclasses, singletonNUMBER/BOOL/etc.;
- top=allpossibleboxedtypes, **distinctfrombottom**;
- productwith finiteboundedfunctiontargetset, capturealias/effectflags and optionalnumericdomainmetadata.

Joinisunion (never narrowingonnewcallers); external/unresolvedcalls/reflectiveroots/reachableexportswithunknowncallers seedTOParguments, notBOTTOM. Internalknowncalls propagateactualargumentmaysets; returnsunionallreachableRETURN/tailcallexits; recursiveSCCworklistcontinuesuntilnoitemchanges. Eachtype/targetbitcanonlybeaddedonce, sofiniteheight; impossible infiniteoscillationbyconstruction. Largefiniteanalysisbudgets may abortwith`analysis-incomplete`anddisablefacts, **notpretendcapconvergence**. AOTtimeunboundeddoesnotremoveparser/resourceprotectionfromuntrustedsidecars.

Numericranges areseparate: widenlo/hi tofinitepredefinedthresholds/toponloop/SCCrepeatedexpansion, exact-intpropertyonlylostwhenunproven. Neverwidenfinite→“finitebutunbounded” ifoverflowpossible; widensemanticNUMBERwithnonfinitepossible. ForfiniteclosuretargetsetsbudgetoverflowwidensTOP. Shapes/keysfinitebudgetandstickyopenonunknownmutation. Wideningcanreduceprecisionbutmustterminateandremainsound. Anyoptionalnarrowingpassreanalyzessafelyfromcomputedpostfixedpoint, cannotrestoreprofileassumptionsasproof.

### Candidates do not contaminate may-facts

Userhint/PGOcandidatechannelisasiblingproduct, notfixedsemanticparameterassignment (`infer.ben:319–329,417–419` currentlytreatshintfixed). Candidatewideningoverprofiles/conflict canchooseguardedmultiarmversions; unseeninputalwaysguardfallback. Provensemanticmayfactsandcandidateprofilesincludeprovenance. PGOmin/maxneverestablishrangeabsenceofNaN/Inf; ifusedtoproposefastbounds, emitorderedfiniteguardatcurrentread. Freezeprofile input/hash anddedupsourceorigins; addingPGOcannotturngenericfallbackintopanic.

### Captures from closure-creation sites

Walknesteddefs/closurecreation and environmentmaps fromactualcompiledunit. For each createdclosure trackcapturedsourcecellidentity (defpath, creatingactivation/capturecellslot), notjustchildFuncDef. Immutablecaptureinitializedfromliteral/provenmayfactcanflowtorereadsummary; mergeallcreation-sites forsamecode. Mutablecellcaptureiscontentsmaysetover **allknownwrites**, plusTOPwhenescapedtounknownclosure/otherfiber/abstract/FFI/reflectionorsharingnotproven. Same-defdistinctclosureinstances preservevalueidentity, neverassumeonecapturedlimit. NEEDSENV/outerenvscopesarenotinterchangeable; freshLDUdestversionandread-PCguardalwaysrequiredforcandidateunboxing. Effects/unknownwritekillcapturerangeguarantees; nohaltingclosuregraphanalysis“assumeimmutable”shortcut.

### Compile→analyze→inject feedback without repeated source effects

AOTpipelinecompiles/expands once tobaselineoptimizedgeneric-compatibleFuncDef graph + stableexpandedbinding/childpaths. Inferoverthatgraphandcallgraphtofixpoint. Savecandidate+guardplan; invokecompilerfinalization/typedrewriteon **the same analyzed optimized graph**, or recompilefromretainedexpandedASTwithrecordedmacroexpansions/dependencies—never rerunuser/macros/initializersas“analysis rounds”. Existing`callgraph.ben:88–98`inferaftercompilecanfeedanewexplicitcompilerfinalizationstage ratherthanonlyCemission.

Changingtypedwords changesexactidentity: carrybaselineidentityandpostrewriteidentityplusverifiedinstructionmapping,thenregeneratefinalsidecarfactsagainstfinalwords. No recursive“loadfactsforhashwehaven'tproduced”bootstrap. Consumersrequirefinalidentity; baselinekeyislineageonly. AOTmayiterate**analysis/guardedselection**untilcandidateplanstabilizes (finitechoices, cycle detection/diagnostic), but semanticcodeeffects arenotreexecuted.

## 6. T2d: type-facts sidecar and staleness

Proposedcanonical boundeddatafile `<image>.type-facts.jdn`, schema`bender-type-facts-v1`, generatedbyAOTtypeflowwriterafterfixpointandfinalrewrite. Immutablevalidatedprimitives/tuples/structs, noexecutableforms/prototypes/cycles; explicitbudget/featurefields. Illustrative:

```text
{schema, analysis_version, opcode_features, compiler_generation, fp_contract,
 source_inputs_hashes, profile_inputs_hashes, analysis_complete,
 definitions: [{definition_key, baseline_identity, final_identity,
   closure_shape, semantic_may: [{pc,slot_version,type_mask,provenance}],
   candidates: [{site,kind,expected,origin,confidence_diagnostic}],
   guards: [{guard_id,site,phase,slot_version,predicate,success_edges,
             fallback:{original_pc,phase,completed_effects},invalidators}],
   typed_selection:[{pc,generic_opcode,typed_opcode,guard_ids}],
   calls:[{pc,target_identity_set,return_guard}],
   captures:[{pc,env_index,env_slot,cell_sources,read_guard}], refusals:[]} ]}
```

`definition_key` bindscontent+lexicalchildpath+actualclosurelayout, notname. Reuseidentity **not unchangedboundedV0acceptancepolicy**: `bytecode-types/identity:58–102` refusesenvironments/defs; `native-region-core/identity`supportsboundedoutermetadata,butT2mustextendgeneralgraphidentitytohashrecursive/nestedmetadata/cycle-safegraphreferences. Validateeveryraw32bitword/decodedoperand/successor, constanttype+exactIEEEbits(±0/NaNpayload), arity/min/max/slotlayout/flags/envmap/closurebitset/nesteddefs/requiredopcodefeatureversion. Opaquecallableconstantidentityiseitherstablecode/CFUNcapabilityIDor explicitlyruntimeguardrequired; neverpersistprocesspointersoracceptopaqueconstantidentityasnameequality.

WriterisAOTanalysis; compilerreaderonlyacceptsvalidatedfactsforitsbaseline/finalizationlineage; nativeemitterreaderacceptsfinalidentityandfreshlyreplayedguardplans; futureJITmayreuseonlyasguardedcandidatesunderitsowncurrentepoch/GC/frame/deoptcontract. FactfilescannotcontainarbitraryCsnippetsortrusted`:verified`booleans. Codegeneratorindependentlyrecomputes/checkstransfer/guardcoverageorusesacommonverifiedanalysislibrary; signature/hashisonidentitynotsemanticsproof.

Rejectwholedefinitionfacts(ifunsurewholefile)onwords/constantbits/metadata/compiler/opcode/FPcontract mismatch, missingmandatoryfields, malformedunknownschema, ambiguousbindingpath, incompleteanalysisorbaddependencyhash. Missing/stalefilemeansnormalgenericcompile/emission, notpanic. Profilechangeinvalidatesprofile-derivedcandidateplan; immutablesemanticfactmayberecomputedbutnotpromotedmerelybecauseprofileexists. Runtimecode/constant/debugmutationbumpsnativeepoch; revalidationdropscachedguardproofs; mutablecapturesarefreshlyguardedeveryreadregardlessofsidecarhash. SidecarsneverchangeoriginalimageABIorrelaxdeserializerverification.

## 7. T2e: unified hints→guards and precise fallback phases

Same internalrequest `{expected,source:user|inferred|profile,identity,site}` flowsoneguardplanner. Useroriginmayinfluenceoptimizationpriority/diagnostics, notstrongertrust. Guardconstructionisfromexactrequestedsemanticpredicateandrepresentationrequirements; emittedguardsetmustexactlyequalverifiedobligations (existingregiontestsprovideprecedent).

- **Functionentry:** boxedoriginalargsstillintactandrooted. Tag/range/aritychecks beforeunboxoranyrawkerneloperation; wronghintcalls/routesexactgenericentryonce. Extra/missingargsmustgetoriginalgenericarityhandling. Nativecloneandgenericbodyretaincall/poll/framecontract.
- **Callreturn:** callhasalreadyoccurred. Storeboxedreturninactualdestination/rootbeforeGC/guard; onguardmisscontinuenativelygenericorVM at original **post-callPC**, neverrecallcallee/restartcaller. Calleehintcannotrequireitsgenericresultmatchreturntype; wrapperaroundrawkernelrequiresproofrawreturnmatchesboxedsemanticsontheguardedentrydomainbeforeinstallation.
- **CaptureLDUread:** publishbeforeliveenvreadwherealiasrequires, performreadonceoriginalPC, guardboxedloadedvalueattheimmediatesuccessor; failatthatpost-readphasewithoutreexecutingLDU/tick/observer. No cacheacrosscallback/poll/otherwriter.
- **Internaloperation:** typedhandlerguardfailsbeforeeffectandusesgenericoperationonceatK. Ifguardfailsafteraneffecthascommittedbydesign, fallbackmetadataexplicitlyposteffectK+1; disallowunclearphase.

Range/domainfailureof speculativeintABI selectsboxedfallback; ifgenericoperationitselfhasrealrange/typeerror, letgenericraiseraisingoriginalpayload/PC/frame, notspecializedpanicorabort. Signedzero,NaN,Inf,uint64abstractandfractionalinputscoveredindividually. IntrepresentationfastpathsrequireexactboxedNUMBERpreservationandrounding; a hintdoesnotlegalizereplacingdoublearithmeticwithwrappingCintegerarithmetic.

## 8. T2f: native executor and region verifier consumers

Loopexecutorreadsfinalidentity+candidateguardplans, stilldoesoriginalboxedtypechecks/fallbackuntilanindependentlyverifieddominatingguardenvironmentallowselision. It mayusetypedopcodecanonicalizationforcontrol-flowanalysisbut **spellingisneverproof** (`bytecode-compat`principle). Sidecarcannotturnacall/effectintoapureop.

Regionverifieracceptscommoncheckedguardobligationsasinputs, recomputesrawidentity/CFG/facts/inductionandemitscanonicalcertificate; candidatefinite/rangefactsneedruntimeorderedboundsconsistentwithcurrentread. Existingnorm/additivetheoremsunchangeduntilseparatelyreviewed; sidecarNUMBERdoesnotprovefiniteorbit/rangeorcrosscaptureread. Definition/envbudgetunsupportedcasesstructuredrefuseandkeepgenericcode. Everyemitterguardsite/fallbackphasecheckedagainstcertificate; countandper-PCidentityassertionsretained. Effectfulmainregionremainsboxed/call-richunderitsowncall/GCcontract—notadmittedtocall-freecertificationbecausePGO saysnumeric.

Guardelision/residency is alaterproof-backedconsumer, notthefirsttyped-op milestone. AOTfactsareportablesemantic/candidateevidence; representation/registerallocation/nativeABI/resume-materializationaretier-specificoutputobligations. FutureJITcanconsume them onlywithitsownliveguard/deoptimplementation.

## 9. T2g: in-code documentation convention

Everynewinference/injectionfunctionhasanAI-authoredcommentblockandtestlink:

```text
Intent: which optimization this fact/guard enables.
Inputs/Identity: exact descriptor/cell/version and authority checked.
Fact kind: semantic may-fact vs speculative candidate vs guarded fact.
Why sound: transfer/join/widening invariant; read-before-write/effect invalidators.
Enforcement: exact runtime predicate, guard PC/phase and success-edge lifetime.
Fallback: untouched or completed-effect state, original PC, no replay guarantee.
Roots/Observers: publication, call/poll/GC/debug boundaries.
Tests: wrong hint/overload/IEEE/CFG/epoch counterexample fixture(s).
```

No misleading“typedthereforeproved”comments; no“fail-loudforPGO”doctrine. Eachopcodealiasdocumentsgenericalias/format/slowpath. Eachsidecarfielddocumentsrequiredness/bounds/stalenessreason. NameAI-authoredworkaccurately; userrequirementsareuserdirection, notuserimplementation. Keepcohesivemodules≤500linespreferred,1000ceiling; do notgrowoversizedvm/bytecode/inferfileswithentireframework.

## 10. Staged implementation and gates

**T3a correctness and facts substrate first:** fixhintwrappermismatchfallback/originalinstallation/rooting, disableunsafeunrecoverablerawkernels; wronghinttestsforallwrapperfamilies/arity/same-defclosures/effectfulreturn/capture. Definecommonlattice/guard/identity/sidecarschemaandreader/writer; implementgenuineSCCfixpointseparatefromexistingheuristicinference, conservativeunknownexternal/captureeffects. Persistdiagnosticsandrounds/worklistconvergence, noopcodechangesorcheckelisionyet. AOTtimebudgetmaybediagnosticunlimitedbutuntrusteddatareadersbounded. Goldendefaultidentical; optinfullnative/knowncall/GC/profilingsemanticsgreen.

**T3b compiler/VM guardedcoverage:** explicitNUMhandlerfast/slowpathfactorwithsamewords/semantics; appendreviewedtypedcomparethenbitwisefamilieswithinopcodebudget; compilerlocalCFG inferenceandcommonhintguardplanner, feedpost-analysiscandidatesintoexactoptimizedgraphfinalization; compatibilityserializer/featureversion/stampedidentityandtypedoffgoldens. Wronghints/unknowncallsmustworkbeforeoptimizingnativeconsumers. Do not combineopcoderemapping/inference/checkelisioninonesoundnessdiff.

**T3c consumers and whole-programfeedback:** usevalidatedsidecarinloop/regionemittersascandidates/guards, thenproveoptionalguardelision; capturecreation-siteandPGOspecializationcoverageexpandedincrementally. Matchedoptoff/onoriginalsource/image/runtimeoutputs, untimedactivation+guardmisscounters, independentreview, onlythenseparateperformanceexperiment. No defaultchangeswithoutbroadcoverage/evidence.

### Test strategy

- DifferentialactualgenericVM vs eachtypedopcodeandnativewrapper, allaliasdest/src cases, entireboxedslot/frame/PC/poll/retirement/errorpayload/effectcounts, NaNpayload/±0/Inf/subnormal/overflow andintegerboundarysuites.
- Wrong userhintparams/returns/capturesofeveryABItype, wrongPGOseed/unseenjointsignature/externalcallers, effectfuloverloadedarithmeticandreturnguardmissproofnosideeffectreplay; installationmissingoriginalkeepsoriginalcallable.
- Chainlongerthan8functions, mutuallyrecursiveSCC, unreachable+TOPexternaldistinction, branchdiamond/loopjoins/rangewidening, same-defdifferentclosures/escapedmutablecells/callbackmutations/workerorigins; assertfixpointnotcap andincompleteanalysisfailclosed.
- Sidecarunknownschema/tamperedwords/constants±0/NaN/env/defs/featureversion, duplicateambiguousname/childpath, staleprofile/compiler/opcodegeneration/missingfile; nooldfactsapplied; corruptfilecannotexecutecodeorunboundedrecursiveparse.
- Typedimageoldruntimecleanfailure/genericloweredcompatoutput; oldimagecurrentruntimeparity; marshalroundtripandbreakpoint/sourcePCmapping, switches/computedgoto/noNaNbox/nointerrupt/sanitized builds.
- GCbefore/inside/aftercalls, rootsatguardfail/postreturn, onstackcaptures/framegrowth, parkedfiberstatus/resume, trace/profile/breakpoint runtimeoff, epochmutations; noadditional/missinglanguagepolls.
- Golden492defaultbaselineandnewenabledcases, fullnative/known-call/returnGC; exactoldMandelnorm/shifted/argumentemitCunchangedwhereoutsidecoverednewcases. Compiletime/analysisroundsarereportedseparatelyfromexecutionperformance.

## 11. No-go list

Noassertedhint/profileasproof; fixedhinttypesmustnotoverrideconflictingsemanticmaysets; no8-round“fixpoint”, bottom/topconflation, immutablecaptureassumptionfromoneclosure, code/name-onlyidentity, persistedprocesspointers, unguardedintegernarrowing/floatprecisionchange, extraNaNcanonicalization, partialguardsetorposteffectentryreplay, hintmismatchpanic/processabort, FFIABIsemanticsrewrite, missingboxedoriginalwrapperinstallation, opaqueeffectelision, runtimeguardremovalsolelyfromtypedspelling, opcode>127/breakpointcollision/renumberoldenum, executingnewimageonoldruntimewithoutfeaturecheck, rerunningmacrosasAOTfixpoint, supersizedmodulegrowthoruncheckedsidecarcode. NoclaimthatcurrentNUMaliasnamesalreadydelivernewperformance; demonstrateactualcompiledfastpathandguardcoveragefirst.

SendforindependentreviewbeforeTcode; T2-fixiscorrectnesspriority andmustnotwaitfornewwhole-programinferencecoverage.

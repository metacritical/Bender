# N1: native division and direct allowlisted C calls in boxed regions

AI-authored read-only design under user direction, pending independent review. **No N implementation, build, test, profiling or timing was performed for this design.** This extends opt-in structural boxed main-region v1 (`badc07ca`); it is not certified numeric residency and does not enable deferred publication across calls. Intended new opt-in: `BENDER_NATIVE_MAIN_REGION_V2=1`, meaningful only with main-region v1. Keep independently selectable native-div and direct-C-call controls for attribution; default/off v1 C and behavior remain unchanged.

## 1. Baseline and original PCs

Actual normal whole-unit PBM main is79words; selector derives innerloop40..64, not workloadname/fixedPCmap. Current instance division44→45 and buffer/push-byte call60→61 are v1 boundaries; capturedBendercall50 uses known-call/frame continuation and originalcallee descriptor; backedge64→40 polls. Separately evaluated77word instance has39..62,43/58/49; remains structuralselector regression, not measuredimage. Every newoperationclassification is descriptor/opcode/site-derived. Outside selectedloop remains originalVMboundary, including rowpadding/I/O/headerconstruction.

V1 paid repeated interpreter reentry at ordinarynumericdivide and append. V2 targets those avoidable exits, **not** removal of actual division/append operations, Cframe work, mandatoryGC or scheduling. Existing measurement reported5.44Mhand-offs/image; before attributing a delta, record exact counters and distinguish executor exits, interpreterdispatches and return/trampoline transitions rather than equate the termhand-off to one instruction count.

## 2. Native `div` / `divim` semantics

### VM authority

`src/core/vm.c:2801–2805`: JOP_DIVIDE_IMMEDIATE expands `vm_binop_immediate(/)` and JOP_DIVIDE expands `vm_binop(/)`; guardedNUMalias at2786–2787 uses the same generic operation. Template873–890 reads **both boxed operands before destination**, checks both NUMBERtags, unwraps doubles and does `stack[A] = bender_wrap_number(x1 / x2)`, then pcnext. Immediate template812–827 checksNUMBERlhs, divides by signeddecodedCS and wraps. Numeric path has **no zero guard, methodcall, collection or languagepoll**. Nonnumber path commitsoriginalPC, invokes operator method dispatch, reacquiresstack, storesresult and collects; that path staysVM-owned.

### Emitted operation

For plain/NUMdivide:

```c
Bender lhs_box = s[B], rhs_box = s[C]; /* read before writing A, aliases legal */
if (!bender_checktype(lhs_box,BENDER_NUMBER) ||
    !bender_checktype(rhs_box,BENDER_NUMBER)) ORIGINAL_PC_FALLBACK(K);
double lhs = bender_unwrap_number(lhs_box);
double rhs = bender_unwrap_number(rhs_box);
s[A] = bender_wrap_number(lhs / rhs);
/* original numeric-operation tick/retire convention; continue K+1, no poll/GC */
```

For divim rhs is the exact signed8decodedCS converted to double (all suchintegers exactlyrepresentable), not a secondslot. It needs onlylhs runtimeNUMBERguard; optional literaloperand representation assertions are static. No finite-only/denominator-nonzero/int32 guards: **all NUMBER values admitted by VM remain numeric**, including ±0, ±Inf, NaNs and subnormals. Exactsamefunction `bender_wrap_number` is used (`bender.h:835`, nanboxfromdouble `wrap.c:225–229` copiesdoublebits); do not substitute safe/canonicalNaNboxer or integerdivision.

Both execute one targetCbinary64division in the same operandorder, strictno-fastmath/no-reassociation, FLT_EVAL_METHOD0, FP_CONTRACTOFF/matched compilerflags and active FPenvironment. Finite/finite ordinaryrounding, signofzero, overflow, underflow, x/±0→signedInf for nonzero finite x,0/0 andInf/Inf→hardwareNaN, finite/Inf→signedzero and NaNpropagation therefore use the same targetoperation and boxer. No language divide-by-zero exception is invented; FPexceptionflags/trapmode must match VM. Do not hoist reciprocal or change `(2*x)/n` to `x*(2/n)`. Contraction is irrelevant to a singledivide but remains off for neighboringcoordinatearithmetic.

**Bit identity qualification:** IEEE754 does not specify a universal NaNpayloadchoice across targets/compilerlowerings. The claim is same compiledtargetoperation/operandorder/boxer, not crossplatformcanonicalNaNbits. Tests must compare exactbits against actualVM for quiet/signalingNaNpayload pairs and ensure compilerdoesnotreordercommutative-lookingoperands. If a target's emitteddivide differs on anyNUMBERcase, thattargetconfiguration refuses newnativeDIV (VMboundary), not a weakened numeric-equivalence claim. SameFPmode as VM; no newRN-only restriction is added to this ordinaryboxednumericoperation.

## 3. Direct C-function call: general mechanism, not append specialization

### VM contract that must be preserved

PlainCALL handler3149–3156 first checks pendingnative-stackoverflow, performs **one callpoll**, loads livecallee and checksmaxstack. For actualCFUNCTION arm3234–3242: vmcommitCALL; argc=stacktop−stackstart; pushrealCframewithactualcfun; invoke `cfun(argc,fiber->data+fiber->frame)`; popCframe; reacquirecallerstack; storeboxedreturninA; `maybe_collect()` **while caller savedPC is still CALL**, then localpc++ and nextdispatch (`vm_checkgc_pcnext`383). Thecallitself returns a **Bender value, not a BenderSignal**.

`fiber.c:1122–1148` cframe can reallocfiberdata, takesargsfromoldstackstart, setsnewframe, advancesstackstart/top, storesprevframe, func=NULL/env=NULL and actualcfunpointerinheader.pc. `popframe:1150–1162` resetsargsconsumedstackstart/top and restorescallerframe. Never pass old `s`, oldargv or oldbufferdata acrosscframe/GC. ThisrealCframeisneededforGCroottraversal/errorstacktrace even if theCfunctionisnonreentrant.

### Eligible CFUNCTION identity

A general runtime helper answers whether **the live BenderCFunctionpointer** is on a reviewed effect-contractallowlist. V1allowlistexactlycore`cfun_buffer_u8` (buffer/push-byte), no others untilreview. Thatfunction is core/staticunderordinary`BENDER_CORE_FN` macro (`util.h:202–213`), so export a narrow core-side **pointer-comparison capability query**, not its static symbol for arbitrarygeneratedclients and not a runtime name lookup. An API such as `bender_native_cfun_allowed(actual,CONTRACT_APPEND_BYTES_V1)` can compare actualpointer directly to `cfun_buffer_u8` insidebuffer.c; caller supplies onlyconstantcontractID, not a spoofableexpectedpointer. It performs noallocation/usercode. Generatedsite still reloadscallee fromoriginalslot and validatesCFUNCTIONtag and pointerquery **on every dynamiccall**; constantpoolname/metadata/profilehint is not authority. Differentfunctionboundtothe nameorchangedslot fallsback beforepoll/effect.

V1allowlistrequirements: plainCALL, nativeframe/pendingargcconsistent, no tailcall/keyword/FFIalias/abstractdispatch; functioncannotcallBender, yield/suspend/schedule/resume, mutatebytecode/debugregistry, invokeusercallbacks or retainargv/rawframepointers afterreturn. It may validate/raise, reallocateitsownbuffer, increaseGCpressure and becoveredbythepublishedroots. Arbitraryextensioncfuns are excluded even if theirsignaturelooksinnocent. Profile/debug/breakpoint/unsupportedruntimecontexts fall back beforepoll; tracing assumptionscannotbeappliedtocallablemetadataalone.

### Is buffer/push-byte eligible?

`buffer.c:273–283` `cfun_buffer_u8` itself checksarity1..unbounded, getsBUFFERarg0, thenforeacharg i≥1 getsint32 and calls `bender_buffer_push_u8`; returnsoriginalargv0. No method/abstractcallback, nativeBendercall oryield. `push_u8:156–159` calls`buffer_extra(1)`, writesbyte(oldcount), incrementscount. `extra:120–134` checksINT32overflow/foreignNO_REALLOC, mayrealloc rawbytes, raisesonOOM and bumpsGCpressure. `gc.c:107–109` pressure onlyincrementscounter—**no collection now**. Default `bender_realloc` is systemrealloc (`bender.h:2998–2999`); a customallocator/callbackembedding mode that can reenterruntime violates thisallowlistcontract and must disable path unlessseparatelyreviewed. Thus currentcorepush-bytecan reallocandpanicbut doesnot normallycollect/runusercode insideitsbody. Post-callmaybe_collectcan runGC/finalizers/usercode and is a realobserverboundary.

Do **not** replace thiswithNX_BUFFER_PUT orappend-ready/commit shortcut. Calltheactualcfun so itsarity/type/errororder/variadicpartialwrites/bytecoercion/foreignbuffer/OOMsemanticsremainunchanged. InitialPBMsiteargc2 is metadataforfastselection, not permissiontoskipcfun'sownaritychecks. Generalmechanismcanpermitanyargcvalidunderfunction'scontract; stage1mayconservativelyrequire2atselectedsite, failingtoregularCALLbeforepollifdifferent. For testsofmidvariadicerrors, usea separateallowlistedcallfixture ratherthanpretendPBMpush-byteargc2mutatesbeforeitsfirsttypeerror.

## 4. Proposed emitted/helper sequence

Prefer a small reviewedruntimehelper usingexistingcallseams, not anopen-codedcopyofVMfieldsineveryexecutor. Reuse `bender_native_alias_call`565–571 (commitPC→realCframe→invoke→pop) whereitscontractfits; itdoesnotpollorcollect, so thesetwoeffectsremainexplicitonce. Avoid changinglegacyaliascallers/forcingothercfunsnative. Helpermustnotownlocks/manualgcroots/cleanupstate acrosspanic. Independentqueryandcommitseamsmaybesplit, but identityrecheckedimmediatelybeforepollwithnosideeffects/callbackbetweenproofanduse.

1. Read originalcallee/tag; checklivecaller/frame/code/epoch/mask; checkMAINv2allowlistpointerandpendingargc. Refusals areeffectfreeand**unpolled**, returnVMatK; interpreterownsonepoll. If pendingstackoverflow/maxstack or capacityunsafe, fallbackbeforepoll soVMownsexacterrororder. Do notclearoverfloworpre-raiseadifferenterror.
2. Publishallcallerboxedslots (ordinarymainalreadywritesactualframe), flushlocaltelemetrybeforepossiblecallback/error; materializetestobserverstate. Do notretainunboxedresidentlocals/borrowedpointers acrosscall.
3. `bender_native_poll(1)` once atoriginalCALLposition. If fires, exitINTERRUPTatKwithpendingargsunchanged, exactflags/remaining. Do notconstructCframeorcallanything. NoadditionalpollatK+1.
4. Commitcaller'ssavedPC=K; getargcfromactualpendingstack; pushactualCframe; reacquireargv fromnewfiberdata/frame; callthevalidatedpointer. FunctionargumentsremainGC-scannedinCframe, parentrootsinsavedrealBenderframe. Pointeridentitypreservedbyboxedcallee/localCpointerandallowliststatics.
5. On normalreturnonly: popCframe, reacquires/currentframe/callerdef; storeretintoactualA**beforeGC**, argsconsumedexactlyonce; noC-local-onlyheapreturncrossescollection. SavedcallerPCstillK.
6. Run **samepostcallmaybe_collect** once (existing`bender_native_alias_after_call:611–614` doesitandbumpsnativeepoch). Thispointmayrunfinalizers/panic/mutateconstants/bytecode, eveniftheallowlistedcfunitselfdoesnot. Onreturnreacquireframe/function/def/slots. Preservecallresultandcompletedcallstate.
7. SetlocalnextPC=K+1; onlynowcommitsavedPCtoK+1whenconsistentwithcurrentnativecontinuationcontract. Re-gate descriptoridentity/currentepoch/regionmask, breakpoint/profile/runtimeoff, actualframeindices. If gatepasses, continueL(K+1)native**withoutVMdispatchorpoll**. If gatefails, leaveVMatK+1withresult/emptyargs—neverK; postGCpanicmuststillhaveobservedK. Avoiddereferencingoldepoch`d->bytecode`afterfinalizer; comparereacquiredactualframe'sdefagainstexpecteddescriptorbeforederivingnextpointer.

AnyGC/status/observerfailureaftercommitneedsapost-completionfallbackstate, notthepre-callrefusalcode. Distincttestcounters: allowlistattempt/refusal/success, callpollinterrupt, postGCregatefallback, divisiontagfallback, nativecfunbodycalls, nohiddenlanguagepoll. Existingcallers usingalias_after_callforcedVMexitstayunchangedunlessexplicitnewpathselected.

## 5. Errors and signals: no replay, no fake success status

`bender_signalv` (`capi.c:70–92`) writescurrentreturnpayload, marksDID_LONGJUMP, longjmpsto **existingperfibertrytarget**; panicvisERROR99–101. `bender_fiber_trampoline`3953–3984ownsbender_tryonfiberstack,publishespayload/outsignal/statusandreturnstoresumer. Nativeexecutor/trampolineexplicitlyholdsnoobligationrequiringcleanup onlongjmp(`vm.c:736–742`).

Therefore **do not introduce a localcatch that returns NX_EXIT(K,VM)**. A failingdirectCcallmustunwindthroughthesameoutertryasinterpreterCALL. ItsrealCframeisstillpresent; callerPCisK, pendingCargsandanypartialbufferwritesremainexactlyatfailure. ResultAisnotwritten, Cframeisnotpopped, postcallGCnotrunonthispath. ThisisalreadytheVM'spost-errorstate—notanunexecutedCALL. Onfutureerroryieldresume, `run_vm:2684–2704` recognizesDID_LONGJUMP, popsCframe/restorescaller, injectsresumevalue/skipsCALLaccordingtoflags; noCFUNreexecution. Non-OKsignalusesexactsamepath/payloadcoercionrules, notnewnative_signalhandling. Neverrecreateoradvanceframeerrorstatebyguess.

Thev1allowlistforbidscfunsintentionallyyielding/nonerror-signaling, so normallyonlynormalBenderreturnorERRORarepossible; nevertheless anyunexpectednon-OKlongjmpmustpropagateexistingmachinery unchanged, nottriggerreplay. Testsignalfixtureisnotproductionallowlistexpansion; usea test-onlyallowlistentryifneededtoexerciseunwinding. If existingABIcannotpreservethiswithoutnewcoercionorcontexttraps, directcfunmustremainboundaryuntilthatgapreviewed.

Telemetryflushedbeforeeffectensurespanicsdonotdiscardpriorretirementtotals; operationcommit/retirementexactlymatchescurrentgenericCALLaccounting, and successfuldirectCcallsneednewdistinctattributionratherthanincrementBenderknown-callstat18. Anytestobserverrunsafterpublication.

## 6. Expected transitions and remaining boundaries

Successfulin-domaininnerpixels: numericdivideexecutesnative; capturedBendercallee stillusesnativeFRAMEdown/up; bytepackingnative; every8thpixelCappendrunsdirectactualcfun/Cframe and returnsnative. **Zero routine VMexits at formerdivide44/append60**, ratherthanzerocalls/zeroframes/zeropolls. Thelatterwouldbeincorrect.

N1600counts:2,560,000divideoperations and320,000fullbyteappendcalls; captures2,560,000continueexistingknownroute. Expectedformer-boundaryexit/reentrycounters44/45and60/61become0onvalidsuccess; actualnativeoperation/successcountersmustshow2.56Mand320k. Differenthand-offmetricscanhave5.44Mbaselinecounts ifeachdivideexit/reentrycounts2plusoneappendtransition; reportcomponentcountsandactualcensusratherthanimposeaunit.

RemainingVM/controlhandoffsareoriginalinterrupts, guard/identity/effectrefusals, errors/signals, postGCregatefailures, regionexitsattheendofrow, outerlooppadding/header/I/Oandnativechainbudgetexhaustion. Existingtrampolinechainbudget64(`vm.c:728–782`) countsBenderframedown/up; recurringcalleeentry/returncanforceperiodicVMfallback**evenwithoutdivide/appendboundaries**. Do notremovebudgetorsellliteralzeroperpixelVMhandoffs globally. Quantifybudgetexitsseparately(furtheroptimizationrequiresseparatedesign). Thetargetclaimiszerorequired*operationboundary*exitsonnormalpixelbody, notallinterpreteractivityvanishing.

## 7. Explicit no-go list

Noarbitrarycfun/FFI/keyword/abstractdispatch, callback/yield/resume/scheduler/usercodeintheallowlistedbody; nofunctionnameidentity; no append-specializedcount/storefastpath; no skippedrealCframe/GC, extra/missingcallpoll, hiddenautoretry, catch-and-reexecute, preadvancingPCbeforepostcallGC, resultonlyinClocalacrossGC, rawargv/bufferpointersretainedacrosscframe/realloc/GC, call-richregioncertification/deferredpublication, reciprocalhoist/reassociation/finite-onlydivideguard, newFPtrapsorNaNcanonicalization. No defaultenablement, benchmarkalgorithmrewrite, localclosure/NEEDSENVadmissionortrampolinebudgetremoval. Unsupportedallocator/FP/buildmode/observercontextrefuses.

## 8. Required N3 test/freeze matrix

1. Numericdivide/divim actualVMvsnative exactbits+slots/PC/ticks/retire: ordinaryfinite/extremes/subnormals, ±0numerator/denominator, ±Inf, allNaNoperandpositions/payloads/signalingwherehostpermits, x/0including0/0, aliasA=B/C/both, signedimmediates−128..127including0. CheckFPexceptionflags/trapmodewhere supported. NonnumbermethodreceiveronbothoperandsfallbacksatKbeforeeffect, exactonemethodcall/error/GC.
2. LiveCFUNCTIONpointerdifferentundername/sameconstantpoolslotchanged/calleeNIL/function/keyword/wrongargc: unpolledrefusal, interpreteroriginalpoll/erroronce. Zero/one/twovariadicbyteargs, negative/outi32/fraction/nonnumericbyte, foreignNO_REALLOC/capacity0/tinybuffer/capacitylarge/INT32overflow/OOMtesthook. Midvariadicerrorpreservesprefixwrittenbytesandcount, noresultstore/pop/postGC; compareCframeheader/PC/args/fullmainroots/status/payloadtotrueVM.
3. ForceGC**inside test-cfun seam afterCframeinstall** (counterprovesactualcycle) withmain0..15roots/outbuffer/closure/argheapobjectsandCframeargc/argvvisible. ForcepostcallGC/finalizermutationwithresultstoredandcallerPCstillCALL, thenregate/continueorfallbackK+1. Neverusepressurealoneasproofcollectionran. Testcustomallocatorcontextrefusal.
4. Everyoriginalcallpoll/calleebackedge/mainbackedgeordinalviaquantum_inherit1..N, includingappendbeforeeffectandafterearlierbytewrites; inspectparkedfiberstatus/headers/framechain/pendingargs/slotsafterGC/resume. Noextradivpoll, noK+1poll. Auto_suspend/quantumdisabled/nointerrupt/portable/noNaNbox/census/sanitized; debug/profile/traceruntimeoffguards.
5. ResumeateveryformerboundaryKandK+1(div44/45,call60/61in79instance; derivefor77/shiftedinstance), finalizerschangeepoch/descriptor/calleeidentityduringpostcallGC, defwrong/maskedentryfallback, overflowflags. Realerrorlongjmpandtest-onlynonOKsignalresumeconfirmcallnotreplayed.
6. Structuralselector77/79bothinstances; sameoriginalsource/outputN200andN1600plusodd/partialrows; fullgolden492/fullnative/known-call/returnGC. Strictsameimage/runtimebuild,rebuildclientsafteranyAPI/layoutchange; nogeneratedoldobjectABIclaim.
7. Freezecontrol(div/cfunoff),divonly,cfunonly,bothseparateuniqueartifacts. IncludeN1600activationprobesbeforetiming:DIVnative2.56M/directCFUN320k/knownstat18=2.56M, formerboundaryexits0(validpath), separatelyretainedbudget/interrupt/postGCfallbackcounts, fullstdoutparityandhashes. Inspectlinkedcodeactualdivision andrealCcallpath; noVMdispatchoncallsuccess. StopcomputeandnotifyTerraafterreview.

Thisdesignrequestsearlyindependentreviewespeciallyofpointerallowlistinterface,longjmpstateandpostGCcontinuationauthority. Ncodebegins onlyafterclearance; callsuccessnativecontinuationisnewbehaviorrequiringownproof, notjustdeletingexistingNX_EXIT.

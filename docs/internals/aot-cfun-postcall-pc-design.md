# N3 blocker investigation: dispatch PC versus last committed frame PC

AI-authored source-derived design under user direction. **Proposal only, independent review required before runtime implementation. No freeze/timing. Direct-C-call optimization is not cleared; strict division is separate.** Prior same-process synthetic“VM” readings were contaminated by an attached executor that merely returnedVM; vm_native entry/exitcommitschangedtheirframePC. They are not interpreteroracleevidence. New fresh-process actualgeneratedthree-armfixture `native-cfun-postcall-three.c` makesmode0 neverregisterdescriptororcallnative_init, assertsregistry0/native_possible0/zeroentries; modes1/2 useactual79PCgeneratedmain.

## 1. The existing VM already has two PCs within one dispatch activation

`vm.c:2669` localregister`pc` is current/nextdispatchpointer. `BenderStackFrame.pc` is last **committed** interpreterobservationpoint, not updatedoneveryarithmetic/move/push. `vm_commit:300` writeslocalpcintoframe; `vm_restore:301–305` overwriteslocalpc/fromcurrentframe. `vm_pcnext:382` onlyincrementslocalpcanddispatches. Thus afterordinaryCcallK, helperpop/result→maybe_collectoccurwhileframe.pc=K, thenlocalpc=K+1andordinarydispatchcontinueswithframe.pcstillK untilanotheroperationexplicitlycommits.

On nativeentry `vm_native:430–432` localnpc=pc; **pre-entryvm_commit**writesdispatchPC; executor/trampolinecanchangeframe; thennpcbecomeslocalpc, stack/functionreloaded439, **unconditionalpostexitvm_commit440**writesnpcagain. Thatsecondcommitmeans a post-call nativeexitK+1 advancesframe.pc whereas ordinaryVMcontinueswithframe.pcK. NextCALL'spending-stackoverflowcheck (`vm_maybe_overflow:804–809`) raisesbeforeitsowncommit/poll, exposingdifferentlastPC. Errorpayload/effectcountcanmatchwhilestacktrace/savedPCdoesnot.

Thisistheblocker, notjusttestharnesslayout. A helperreturningPOST_GC followedbyemittedordinaryNX_EXIT(K+1) isreachableafterruntimeoff/epoch/regionmaskregatefailure; itcannotreexecutecfunorpre-deliveroverflowtohidePCdifference.

## 2. Existing commits/reloads/observers that constrain a narrow design

| Site | PC authority / effects |
| --- | --- |
| vm_native pre-entry431 | commitslocaldispatchPCbeforeexecutor; repeatedentryafterpostcallmustnotunintentionallyoverwritepreservedlastPC |
| vm_native postexit433–440 | reloadsactualcurrentframe/func/slots andcommitsnpc; specificpostcallcontinuationmustskipthiscommitonlywhenvalidated |
| run_vm initialresume2684–2706 | restoresframe.pc, handlesDID_LONGJUMPCframepop, resultinjectionandpc++; cannotstoreK+1onlyinlostClocalacrossactualpark |
| run_vm resume-entrynative2715–2717 | samevm_nativemacroasnormaldispatch; anyscopedhandoffmustworktherewithoutstaticgotoassumptions |
| vm_next127/134 | callsnativegatingbeforeeverydispatch; a one-timehandoffreturnisknowninsufficientifsamepostcallinstructionisreenterednativeimmediatelyandprecommitted |
| CALL3150–3156/3234–3242 | overflowbeforepollandcommit; onnormalcfunreturnpostGCframePCremainsK, dispatchK+1; exactcallpollandCframeargument/resultorderingunchanged |
| nativeBendercall679–691 | commitscurrentCALLbeforefuncframe/GC, naturallyreconvergesbothPCs; actualclosureframeauthorityunchanged |
| numericfallback873–887, methods/immediates | explicitlycommitscurrentoperationPCbeforecallback/error/collection; convergencepoint |
| jumps/polls460–468,790–795 | firingpollvm_returncommitscurrentunexecutedbackedge/CALLPCandresumeNO_USEVAL/NOSKIP; nonfiringpollmustnotforcePCcommit |
| vm_return306–314 | ordinaryreturncommitslocalPC; no-restorevariantmustnotaccidentallyuseastalehandoffpointer |
| native_ret_pop_deferred37–102 | derivesresultdestinationfromsavedcallerCALL; localnext=CALL+1, callerframe.pcstaysCALLuntiltrampolinepostGCcommit768; outsideNscopeunchanged |
| nativechaintrampoline748–784 | FRAMEdown/retup/budgetcounter/deferredreturnGC; unknownnewstepcurrentlyfallsintoret_pop; adddistincthandlingbeforethatlogicorlosephase |
| Cpanic/signal capi70–92 | leavesrealCframeandDID_LONGJUMP; pre/postcallcollectorsanddebugreadsseecommittedPC; noadditionaltry/manualroot/lockcleanupacrosslongjmp |
| GCmark590–637 | scansallstackslots,args,func/env,notPC-livenesscomputedroots; differentPCstillvisibletofinalizers/debugstacktraceandreturnlogic |
| superops vm_superops76–102 | KEYmaybeloadedbeforeoverflowcheck; callpoll/superopcontainercommit/pushfallbacksubpathretainownsemantics. NewdirectCFUNstillplainCALLonly; do notfuseorprecomputeaninterveningcall |

Foractual79PCmain, afterappend60:61byte=0,62bits=0,63x++,64backedgepoll,40lt/41branch,42..46coordinateops,47shift,48PUSH2,49LDU,50nextCALL. Someoperationscanfail/collect/materialize; allinterveningeffectsandoriginalpollmustoccuronce beforeoverflowat50. FororiginalasmreproK2→PUSH3→CALL4, PUSHmaygrowfiberdataandmustremainbeforeoverflowcheck. NeitherraiseatK+1norjumpstraighttonextCALLislegal.

## 3. Proposed narrowly scoped dispatch-only continuation step

A newnativeexecutorresultkind e.g.`BENDER_NATIVE_VM_POSTCALL` means: **cfuncompleted normally, resultstored,argspopped,postcallGCfinished,currentrealframeunchanged,frame.pcstillcommittedK;local*pc=K+1; interpretfromthatnextPCwithoutcommittingit**. ItisnotgenericVMfallback, notinterrupt, notFRAME/RET. Itmustcarryanexactphaseproof(instancefiber/currentframe/callerdef/CALLwordK/originalsuccessorK+1); malformedrequestsrefuseearlier, neverguessaftereffects. Noreplay.

Ownershipsuggestion: splitstateexists**onlyinsameactive`run_vm`activation**, representedbytheexistinglocalpc plusasmalllocal“postcall dispatchpreservation”mode; lastcommittedPCremainsframefield. Transferfromexecutorviaexplicitreturnmetadata/newstepnotglobaldanglingCpointer. AvoidnewpersistentFuncDeffields/newcrossfiberglobalpendingstate. NoGCrootsrequiredformetadata(pointertobytecodealreadyrootedbyactualfunction), but word/defidentityrevalidatedaftercollector mutation.

- HelperPOST_GCfallbackreturnrequestsnewstep; nativechaintrampolinereturnsthatstepdirectlyBEFOREret_pop/budgetlogic. DirectCFUNconsumesnobudget.
- vm_nativehandlesnewstep: reloadactualfunc/stack/localpc=npcbut**skipsitsnormalpostcommit**, armslocalpreservationmodeforcurrentframe. Otherstepkindsuntouched.
- Criticalremainingpoint: nextvm_nextwouldtryvm_nativeagainandprecommitK+1. Narrowmode**bypassesnativeentrywhileinterpretingcontinuation** untilanoriginalVMoperationexplicitlycommitsorcontextleavesdispatchactivation. ThisispurecoverageconcessionontherarepostGCfallbackpath, notdifferentgenericoperationsemantics. Needasourceauditedhookonexistingvm_committoobservethataconvergenceoccurred, withoutchangingwhatitwrites; alternativelocalstatecancompareframe.pcagainststoredKandclearonlyonanactualcommit—notchangesfromarbitraryobserver. Noop/arith/push/nonfiringpollscancontinuewithmodeonexactlyasVMwould.
- Onanoriginalvm_commitatoperationM: frame.pc=M,localpc=M reconvergeandpreservationmodeclears; ordinarynativeentrycanresume**afterthatcommittedoperation**. Do notclearbeforeaCALLwhichcouldoverflowbeforecommit. A commitinmethod/constructor/CcallbeforeeffectsallowsmodeclearwithoutchangingPC.
- Onactualinterrupt/yield/return: existingvm_returncommitscurrentlocalPCandsetsnormalflags; modecannotpersistbeyondactivation. NewresumeusesthatcommittedPCnormalexistinglogic—nosidecarneeded. Onnonlocalpanicbeforecommit: frame.pcremainsK, modeC-localdisappears; existingoutertry/status/traceisexact; noresumehintunwindingrequired.
- IfpostGCmutatedcallerbytecodeorfunctionidentitysothatK+1cannotbeidentifiedsafely, newpathmustuseexplicitvalidatedcurrentframeidentity/wordmembership; noolddefpointerderefaftercollection. Mostcurrentexistingmutationsretainextent; ifunsupportedmutationinvalidatesinstructionextent, optimizationmustbeunavailableforallocatormodes/contextswithoutstablebytecodeextentcontract. DonotselectarbitrarynewPCfromstaleK.

**Alternative simpler scopedpolicy:** newstepreturnstoinstructiondispatchwithnativeentrybypasseduntilentirerun_vmactivationreturns, notuntilnextcommit. Thisneedsnofurthercommit-hookorreconvergencebookkeepingandpreservesgenericVMsemanticsforrarepostGCfallbacksuffix; performancecostexplicit. Initialrecommendationisthissimplerpolicy: oneClocalbool`native_postcall_interpret=1` inrun_vm, testedonlybyvm_nativeentry, initialized0eachactivation. Noadditionalpersistentstate. ItdoesnotchangebaselineVMwhileoptinoff; narrowsnativecoverageafteroneeffectfulfallback. Reviewmustapprovewhetherthisboundedcoverageconcessionispreferabletocommithookcomplexity.

## 4. Scope boundaries / required nonchanges

OrdinaryBenderFRAME/ret-pop/budgethandoffunchanged; savedPCbeforeGC/signalunchanged. Newstepapplies**onlypostcompletedallowlistedCcallregatefailure**, neverarbitraryoperator/typeguardfail, pollinterrupt, Cpanic, cfunidentityrefusal, ordinaryregionexitornativeBenderreturn. Nativecfunsuccessremainsnativeuntilusualboundary; ifsuccesslatercrossesordinaryoutside/budgetexit, existingv1commitsremainunchangedandmustbecomparedasactualgeneratedarm, notsilentlyclaimfullVMframeparityforunrelatedpaths. WhetherpendingoverflowcanfirstmeetoneofthoseordinaryhandoffsbeforethenextCALLisaseparatecaseandmustbetested; ifso, directCfastpathmayneedreturnnewstepwheneverpendingoverflowflagisarmed, preservinginterveninginstructionsinVMwithoutchangingdeliverytime. ThatrequestmustalsohappenAFTERnormalcfuncompletion/result/postGC, neverdelivererrorearly. Thisdesignextensionrequiresreview, notimplementedhere.

TheVMoracleinnewtestisfreshprocesswithnoregistryever; no“native_mode0executeimmediatelyVM”stub. Recordsamebytecode/input/framebytes/flagarmingseam,zeronativeentriesandactualstep/state. TestseamonlyafterrealCframepushandafterresultcommit, symmetricVM/native. Testtracecontents, notonlyerrorpayload. ActualgeneratedsuccessandactualhelperpostGCoff/refusalbothrunseparately; baselineparamsunchanged.

## 5. Required three-arm and interaction evidence before implementation choice

Tablecolumns: arm0trueVM/arm1actualgeneratedsuccess/arm2actualpostGCregaterefusal; returnedhelperstep, nativeentrycount, signal/payloadtext, callerlastPC, topCframe/func, overflowflag, interveningpush/byte/bits/x/argumenteffects, tracebytes, collectioncounter. Preservecontaminatedearliersyntheticreadingsasdiagnosticsonly.

Cases:

1. OverflowarmedinsideappendCframe, actualmain79fromCALL60andfrominitialresumeentry; nativebudgetlow/normal; expectedintervening61..49effectsonceanderroratnextCALL50withVMlastPCatmostrecentactualcommit (LDU/error/GCmaychange; deriveactualtrace).
2. ForcepostGCregatefallbackusingruntimev2off, regionmask/epochwordmutation/debug/profilechangesafterresult; assertnewdispatch-onlyhandoffonlyforthisphase, noappendreplay.
3. InterruptatfirstoriginalbackedgeafterK+1, forcedmajorGCwhileparked, cancel/resume: interruptmustcommitoriginalpollPC64andclearephemeralmode; normalresumeNO_USEVAL/NOSKIP.
4. Nonfiringpoll+GC/rootinspectioninsideinterveningVMoperation, capturealiasmutationandpushcapacityrealloc; result/argsrootsvalid, savedPCvisibleasVM.
5. Successpathwithpendingoverflowmustnotcrossanexistingbudget/outsidehand-offthatcommitsdifferentPCbeforethenextCALL; ifitdoes, requestnewdispatch-onlysuffixwhenoverflowflagsetratherthanearlyerrororreplay.
6. Test2PCaliaslayouts,return/call_superop/constructorbetweenKandnextCALL, actualstatus/debug/user5–9signalresume. Nooperationfusionmaychangeoriginallanguagepollorerrororder.
7. Genericoptinoffgolden/fullnativeunchanged; nonnanbox/portable/nointerrupt/ASan/private+telemetryonoff; directcfununavailableuntilallrequiredparity.

Noimplementationdecisionuntilfreshthree-armtableandindependentreview. Ifthestepcannotbecontainedinexistingdispatchactivationcleanly, disablemainCFUNwhilekeepingstrictnativeDIVseparate; do notmodifygenericVMcommitsemanticsormoveoverflowdeliveryjusttomakeafailingfixturegreen.

## Recorded fresh-process three-arm result (pre-fix)

Artifacts `/tmp/cfun-three-arm-2XbRidbB`. Same actual79wordmain/source/input/seam, separateprocesses:

| Arm | Nativeentries | postGCfallbacks | signal/payload | savedPC / trace | effects |
| --- | --- | --- | --- | --- | --- |
| TrueVM (noregistryever) |0|0|ERROR / fiber native stack overflow|60 / mainline58column9|appendonce byte255,x1,bits0,pending2,overflowcleared|
| Actualgeneratedsuccess |1|0|same|50 / mainline54column16|same|
| ActualforcedpostGCregateoff |2|1|same|50 / mainline54column16|same|

BothnativearmsdivergeobservablyfromVMtrace. SuccesspathfallsbackatnextknownCALLonpendingoverflow, committing50; forcedpostGCarmcommits61thenlaternativeentry50commits50. Thusnewpostcallpreservationmodewouldbe neededfor**pendingoverflowaftercfun OR regatefailure**, notjustthe latter. Nooptimizationfreeze/timingpermitted. Previoussyntheticattached“baseline”resultsarecontaminatedandnotused.

## Review revision: conservative first candidate (supersedes conditional success continuation)

**Current direct-C code is BLOCKED. This document is not an enforced runtime disable.** The dirty experimental implementation still exposes the `BENDER_NATIVE_MAIN_CFUN` / v2 opt-ins and contains its old success-native continuation and unsafe identity-loss `callpc+1` construction. Setting no opt-in leaves default paths unchanged, and the evidence manifest is unfrozen/uncleared; neither statement means the opt-in has been mechanically disabled. No runtime/emitter edit, build or timing is authorized by this revision. Parent must separately authorize an enforced disable or the reviewed replacement. The pending code must not be shipped or measured as correct.

### A. Pre-effect successor identity and extent invariant

The first candidate can execute a direct C call **only if a valid successor is established before the poll/effect** and the allowed execution environment guarantees its storage remains valid through C execution, post-call GC/finalization and handoff. Checking an identity after effects does not establish that earlier pointer arithmetic was safe.

Before polling, bind an immutable witness:

- actual current fiber, frame index and rooted actual function object; its function→definition link, bytecode allocation base and immutable allocation extent/length;
- K as a checked integer offset inside that allocation; K+1 strictly inside the same extent (not one-past dispatch); original word K is live plain JOP_CALL, and A/E are valid slots;
- selected descriptor's original word/metadata identity and stable executable-lifetime backing arrays; saved main frame and arguments fully materialized; actual function/environment graph rooted by real frame;
- allowlisted C body, allocator/build and GC/finalizer environment obey the existing active-storage contract: **active frame function/definition pointers and bytecode allocation/extent remain stable**. Existing `bender-native-private.h:4–6` states this contract; neither the proposed helper nor sidecar may silently broaden it to arbitrary replacement/free/realloc of active code. In-place words/constants/debug epochs may change and must be handled, but replacing the active function→def link or bytecode allocation is outside the admitted context.

The runtime cannot infer from a successful pre-call equality check that an arbitrary future finalizer will obey this contract. Admission therefore requires a documented runtime/embedding capability that excludes active-storage replacement, not an optimistic post hoc check. If supported APIs actually permit such replacement during GC, or the embedder/custom allocator cannot attest the invariant, **direct-C admission must refuse before poll/effect and the VM executes the call**. That is a valid outcome even if it eliminates this optimization's reach.

Store only checked integer offsets plus rooted/stable identity under this invariant; do not root a stale instruction pointer by assertion. After normal return and GC, reacquire current frame/data and confirm identity/base/extent; in-place word mutation may change the successor instruction, exactly as the VM would dispatch current code at that stable location. Re-gate can reject optimization, but the successor dispatch address remains stable under the pre-established invariant. If identity/extent is unexpectedly lost, **there is no authorized `callpc+1`, no `old_d->bytecode + K+1`, no `new_d->bytecode + K+1` and no replay**. Such a situation violates the admission contract; a design that can reach it has not established safe continuation and must remain unavailable. An “impossible” panic after effects is not an equivalent substitute for generic behavior.

For collection visibility, saved frame.pc remains K through result storage and post-call maybe_collect. All heap-bearing locals (return value, args, closure, output buffer) already reside in real scanned frame slots; metadata does not hide roots. Bytecode/fn lifetime is rooted via the actual current frame, and storage stability—not GC rooting alone—justifies the successor address.

### B. Always hand off after every normal direct-C return

The **only first candidate** is now: after **every normal allowed C return**, pop real C frame, store boxed result in actual A, perform original post-call GC while savedPC=K, then return the new dispatch-only step. This applies even with no current overflow flag, no GC, unchanged epoch and a passing native re-gate. There is **no native success continuation** in this candidate, and no special “regate-only” distinction affects dispatch semantics.

`run_vm` receives the safely established K+1 dispatch pointer, retains saved frame.pc=K, skips the native postexit commit **for this new step only**, and interprets the entire remaining `run_vm` activation with native entry bypassed. Bypass is sticky for that activation, not cleared on the next ordinary commit. Later overflow/debug/GC-visible drift cannot be dismissed merely because overflow was clear at the C return; interpreting the suffix covers flags armed later and all intervening effects. The first genuine VM commit, firing poll, error, return, or frame switch retains its original semantics. No coverage recovery before activation return is claimed.

This may negate the performance motivation: v2 no longer promises zero routine append→VM handoffs. The goal is a sound effect-preserving mechanism; performance is not a correctness exception. Strict division remains independently useful. Any future native-resumption-after-C scheme needs a stronger observer/committed-PC equivalence proof and a separate review.

The sticky bypass is a local of the active dispatch activation, initialized false on each `run_vm` entry. On a true poll interrupt or nonlocal signal, that activation ends; existing savedPC/flags govern the next resume, where the local is freshly false. No persistent per-fiber or FuncDef pending-PC field is required. Both computed-goto `vm_next` and switch `vm_next`, plus the initial resume-entry `vm_native`, must consult the same activation-local bypass before making their pre-entry commit. Bypassing must not skip the underlying VM opcode's own tracing/poll/GC behavior.

### C. NX_FLUSH, result/alias safety and new-step consumer audit

`loop-executor.ben:525–540` defines NX_FLUSH as accumulation of five local numeric telemetry deltas into descriptor thread-local totals, then zeroing those locals. It does not materialize VM slots or establish a valid bytecode PC; telemetry-off is a no-op. No correctness argument may treat it as frame publication. Thread-local access can use runtime TLS machinery, so no unrooted heap return may depend on its accidental nonallocation.

Required ordering under the replacement:

1. Before entering the C helper, NX_TICK according to existing CALL accounting, publish actual boxed slots and NX_FLUSH; otherwise a C panic/signal discards unflushed counts. Ordinary main already writes actual slots; no resident shadow/private raw packet may be authoritative.
2. The helper commits K immediately before cframe, obtains argv only after cframe and calls actual pointer. On error, no post-call flush/pop/result store/GC; existing longjmp state remains.
3. On normal return, pop, reacquire current frame/data, store result in A **before any post-call GC or flush**. A may alias output-buffer, callee or argument source slot. Pending arguments remain consumed as VM popframe specifies; never reconstruct arguments from overwritten A or reread callee after overwriting it.
4. GC may realloc neither active bytecode extent nor function identity under invariant A, but may invalidate cached slot/data pointers and opcode facts. After GC use reacquired frame/data; no post-helper `s[A]` or old `d->bytecode` access in generated code. NX_FLUSH may run because it only consumes numeric deltas/static descriptor counters; it cannot use stale `s`, raw result or callee pointer.
5. New step returns with nextPC from the witness and saved frame.pc K intact. No generic NX_EXIT macro is used because it selects ordinary VM handoff semantics and loses the phase.

Every consumer that must be reviewed/changed together (not implemented here):

| Consumer | Required new-step behavior / alias and cleanup rule |
| --- | --- |
| `BenderNativeStep` enum / execute ABI | append a distinct result value, document exact completed-call phase; do not alias VM/FRAME/INTERRUPT or overload a flag on arbitrary callers |
| `native_cfun` helper result | normal return always requests dispatch-only completion; error remains nonlocal; validated witness supplies nextPC; remove unsafe identity-loss pointer fallback |
| generated `native-main-region` C-call body | pre-call flush, then no stale frame/return/def dereference; after completion set output `*pc` only from witness, flush numeric totals once and return new step; no `goto L(K+1)` native success path |
| `bender_native_trampoline` ordinary executor path | recognize and return new step immediately **before ret_pop_deferred, budget decrement, result-slot derivation or frame-PC advancement**; no direct C call budget charge |
| private executor dispatch path `native_private.c:232–251` | exact private shapes presently exclude effectful main; do not assume that will always hold. If a private callback returns new step, invalidate automatic numeric context and propagate the step verbatim; never consume it as RESULT/ARGS, call its postinstruction or copy a private result over boxed A. No heap references in private context (`private.h:44–52`), no manual-root cleanup across longjmp |
| native private return/chain path | no ret_pop/known-call result logic on new step; caller-saved K still means completed C CALL, not an unexecuted Bender call awaiting a result |
| `vm_native` macro after trampoline | reacquire real current frame/function/stack, copy valid next pointer to local dispatchpc, skip postexit vm_commit only for new step, arm sticky interpret-suffix mode; do not classify as interrupt, set resume flags, or recommit K+1 |
| `vm_native` pre-entry and both dispatch variants | when sticky mode is set, bypass all native attachment/dispatch and its precommit; execute underlying generic opcode normally. Initial-resume native entry must participate identically |
| native VM-exit/reason counters | record a separate completed-C dispatch handoff, not an unexecuted operation boundary/error or call retry; counting must not index invalid `*pc` before witness validation |
| PC0/resume wrappers | main remains ordinary boxed executor; wrappers that forward BenderNativeStep must preserve new value. No conversion to VM/default branch. Existing certified PC0 clones do not generate it |
| `native_ret_pop_deferred` / `native_return` | remains unchanged for existing steps; never invoked on new completed-C step. Original Bender saved-CALL return/GC semantics remain separate |
| interpreter resume / longjmp / status | no special persistent state after activation returns. Normal poll/error machinery uses original VM commits and flags; new step itself sets **no** resume flags/status or return value |
| test/embedding direct executor callers | tests may not treat every non-FRAME result as “unexecuted VM PC”; expose new phase explicitly. Unsupported older clients cannot execute the new opt-in. Runtime/client rebuild and feature/API capability check required |

Potential re-entrance/alias issue: a C return result can itself be the buffer passed in argv0. It must be stored in caller A before collecting; overwriting A equal to callee/oldbuffer/source is legal. The cfun's borrowed argv ceases validity at popframe; no late observer may read it. Private raw result packets must be discarded, not “revalidated” from a potentially overwritten A to pretend an unchanged original call.

### D. Complete future differential matrix, unchanged oracle

All three arms must start in **fresh processes/VMs** with identical original bytecode/source/inputs/flag-arming seam and complete initial frames. Oracle has no descriptor ever registered, no lazy-attach candidates, native_possible false and **asserted zero native entries**. Previous same-process stub readings remain labeled contaminated. Record actual normal/helper/refusal/new-step state rather than infer it from output.

1. **Normal C return, overflow off:** VM vs always-handoff vs forced optimization re-gate refusal; exact result bits/tags, alias A=buffer/arg/callee, caller K through GC, local dispatch K+1, no extra poll, no replay. Assert suffix never re-enters native during the same activation.
2. **Overflow already armed before C call:** effect-free refusal preserves VM pre-call check/poll ordering; no C call or new step. **Overflow armed inside C frame**, **after normal return**, **later in interpreted suffix by an observer/GC/finalizer**: first subsequent VM CALL/superop owns delivery; exact savedPC, payload and stacktrace text match oracle, intervening effects once.
3. **Real generated main instance:** initial resume-entry at append60, normal dispatch from earlier pixel, first append after actual native-budget exhaustion, foreign buffer after k successes and after earlier realloc; compare count/bytes/bits/x/pendingargs/frame chain and trace. Distinguish known-call/return-chain entries before C completion from forbidden native entries after it.
4. **Forced GC/mutation:** major counter proves C-frame and post-result collections. Main slots0..15/args/closure/result roots survive, capture reads remain live, frame/function/bytecode identity/extent stable witness holds. In-place word/constant/epoch/debug changes dispatch current successor generically. Unsupported active-extent replacement context must refuse before effects; never test it by accepting invalid post-C pointer arithmetic.
5. **Firing poll / nonfiring poll:** each call/backedge ordinal, no K+1 poll; parked header/PC/status/slots/quantum exact. Forced GC while parked, cancel and resume with values/signals; new activation resets sticky bypass only after genuine VM park. Nointerrupt mode explicitly has no real firing-delivery claim.
6. **Return/known call/superop/fusion suffix:** actual Bender return/known-call chain, result A aliasing caller state, C call/constructor/method fallback, PUSH capacity realloc, every call superop (KEY computed at original time), trace/profile/debug breakpoints. Sticky mode must not skip or fuse ordinary VM operations; side effects and language polls match.
7. **Errors/non-OK signals:** first pixel and midimage variadic partial C error, user5–9/debug signal, error resumed with value, cancellation. Existing longjmp/Cframe state and resume skip are exact; normal-only new step cannot run after a nonlocal exit.
8. **All consumers/builds:** private mode on/off, telemetry on/off and counter flush parity, sanitizer, portable switch/computed-goto, non-NaNbox, inline/out-of-line boxer. Newstep is not ret_pop/FRAME/INTERRUPT, consumes no budget, clears private numeric cache and never changes generic/default handoff semantics.
9. **Trace and snapshots:** compare signal/payload, exact last committed PC/stacktrace text, dispatch witness, overflow flag, frame/prevframe/env/flags, stackstart/top, all live/scratch slots, effect counts and native entries. Do not normalize mismatching stacktrace locations to force a pass.
10. **Compatibility/off gates:** direct-C opt-in mechanically unavailable until this design and implementation are reviewed; strict division tested separately. Missing support/allowlist/stable-extent capability/ICF/allocator guarantees leaves original VM CALL unchanged before effects. Golden/full-native gates required, no timing/freeze until exact differential parity.

### E. Acceptance decision

A same-activation local dispatchpc separate from committed framepc is already part of VM semantics and is a plausible basis for this narrow step; it is **not yet implemented or proved by tests**. Always interpret suffix after every normal direct-C return is the conservative first candidate and replaces the previous “only on re-gate failure or pending overflow” proposal. If pre-effect stable-successor guarantees or any consumer/flush/observer proof cannot be established, leave direct-C unavailable and retain strict division as the separable N3 deliverable. No modification of generic VM error/commit semantics is permitted just to remove the observed discrepancy.

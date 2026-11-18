# Private native call ABI v1 — proposed implementation contract

**AI-authored; user-selected real cross-call transport. Design, not implemented.**
Baselineed653337; C only, existing bytecode only, no JIT. Initial scope one
straightline caller, one two-number arithmetic leaf, one active exchange.

## Shapes and trust

Leaf fixedarity2/noenv/constants/defs/varargs/namedargs: original PC0 ADD/SUB/MUL
of argument slots0/1 into distinct scratch destination, PC1 RET that destination.
Caller fixedarity3(noenvetc): live function slot0, numeric args1/2; original
numeric ADDIM scratch,arg1,small-immediate; PUSH2 scratch,arg2; plain CALL result,
callee0; numeric ADDIM dest,result,small-immediate; RET dest. Slots/PC facts
independently decoded and checked, not source-name matching. Initial shape is
bounded plumbing witness, not generalized call optimization. Normal public
function/bindings and exactlyone ordinarydescriptor remain; public generic
executor remains all-PC fallback. No protected integer leaf reuse/TierA shim.

Independent codegen checker constructs immutable originalidentity/operand/
entry/type/effect/write/return facts with bounded canonicalverification. Runtime
sidecar also validates exact compatible descriptor words/shape/flags before
using callbacks; callbacks are trusted compiled C just as ordinaryexecutors,
not arbitraryserialized functionpointers. No expression IR or nativebytecode.

## ABI compatibility and lifetime

Existing BenderNativeCode and execute(f,d,pc) signatures/layout unchanged. NEW
version1/sizeof-checked private sidecar record keyed exact staticdescriptorptr:
roleCALLER/LEAF, immutable validated metadata, optional private callerdispatcher,
leafrawcompute andcommitcallbacks. Registration occurs after normalpublication,
boundedcap64 initially; identicalsamepointerrecord idempotent, conflictingrecord
for same code poisons privatebinding, overflow refuses newprivatebinding only.
No unauthorizedfunction attachment, no change to normal registry ambiguity.
Only executable-lifetime staticallylinkedmetadata/code accepted initially;
dynamic unload unsupported (same lifetime assumption as ordinarydescriptors).
Registry is THREAD_LOCAL and persists untilthreadexit acrossVMinit/deinit,
includingcapusage/poison. Init rereads strict envvalue"1" defaultOFF but DOESNOT
clearstaticrecords; noresetAPI caninvalidateinflightcallbacks. Freshthreads
withoutregistration usepublicfallback, no newsharedpublicationraces. Tests must
coverfullVMinit/deinit/idempotency/poisonandfreshthreadisolation, notjustconfig
reread. Runtime/compile opt-outs retainSAMEnewpubliccore coverage; producerOFF
preservesoldpipelinebytes. This is a deliberate lifecyclechoice, notGCroots.

## Packet

One automatic trampoline-owned number-onlypacket. No packetpointer escapes into
VM/TLS/fiber/global, no Function/Def/Bender/slot/PCheap pointers or uintptr_t
identity disguises. Primitive frameindices, PCoffsets, staticdescriptorkeys,
callword/slots, two raw doubles+exactbits, rawresult+bits and state only.
Longjmp discards automaticpacket without roots/locks/cleanup. Nestedtrampoline
gets independentpacket. Any unexpectedframe/PC/dispatch/interrupt/VMexit/budget
exhaustion/proof refusal clearspacket. Boxedfiberstate alwaysauthoritative.

## State machine and original boundaries

1. **EMPTY → PRODUCED → PUSHED → ARGS_PENDING:** privatecaller computes the
   originalnumericprefix ONCE, commitsboxedwrite/retirement, captures two actual
   Cdoublelocals+exactbits in packet. Commit savedPUSH2PC matching the NEW
   bounded public-core VM-exit frontier, then original bender_fiber_push2(boxed
   operands byvalue), discard allslot/data pointers. A static generated
   noalloc/noGC/nopanic void committedcallback attributes PUSH tick/census ONCE
   afterstores andBEFORE existing bender_native_maybe_collect ONCE. Prefixdelta
   flushed beforehelper. Helper0 refusesBEFOREeffects/nocallback; helper1 always
   meansPUSHcommitted/localCALL evenifcacheinvalidated. No callbackpointerescapes.
   Legacyloop-executor PUSH2 actuallydirectstores withoutGC; this NEWcore
   deliberatelypreserves originalVM PUSHcollection inBOTHprivateOFF/ON modes.
   DoNOTclaimunchangedlegacyTierBpushGCbehavior. No poll/chainbudget added.
   This preserves NEWpublicnative-boundary savedPC,
   NOTpureinterpreter's earlier savedentryPC; collector-PC parity withpureVM
   is explicitly scoped to corrected return boundary, not everypush boundary.
   Reacquirecurrentframe/slots afterPUSH2GC; freshidentity/CALLword/debug/profile/
   trace/killchecks, compare BOTH PENDINGCOPIEDarguments against rawpacket, not
   originalsource slots (mutating source afterpush doesnotchangeargumentcopies).
   Any mismatch clearscache/resumes CURRENTCALL withoutreplayingprefix/push.
   Materialize savedCALL beforecall_enter, justasexistingvm_nativeCALLentry.
   Resolvefreshdynamiccallee/exactregisteredleaf, call_enter ORIGINAL once.
   Onrefusal/pollinterrupt clearpacket; oncommittedsuccess FRAMEimmediately.
   Unexpectedcallbackstate alwaysdeclinesatcommittedoriginalfrontier.
2. **ARGS_PENDING → ARGS_READY:** existing trampoline callbranch then
   --chainbudget gate stays beforechildwork; exhaustionyieldchildPC0 clears.
   Existingregion/liveepoch re-gates stay. Privatebridge freshfullmatches for
   caller/child (notonlyepoch; maybe_collect neednotincrementit), validates real
   child.prevframe, committedparentCALL/childPC0, currentliveframefunc/def and
   staticdescriptor, bothactualboxedchildargs types/bits. No staleparentcallee
   binding requirement aftercall: rebindingname doesn'tchangerealcommittedchild.
   Noenv leaf's currentframe+exactstructure is semanticidentity authority;
   don'tclaimretainedunrootedFunctionpointeridentity. Debug/profile/trace/force
   deopt/private/continuationkills refuseprivate. MismatchuseschildpublicPC0.
3. **ARGS_READY → RESULT_PENDING:** separatelyinvokedrawCleaf consumespacket
   doubles after finiteARG guards, returnsrawdouble. Compute exact original
   arithmetic ONCE/noFMA, wrap+commit ANYnumericresult includingNaN/Inf under
   genericwrap semantics; no overflow-recompute fallback. NonfiniteOUTPUT
   disables rawreturncache only, while committed child operation and normal
   return remain. WriteEVERYactualdestination/childtick/retirement and local
   output *pc=originalRET, not extra savedframecommit. RET isNOTretiredhere.
   Nonnumeric/nonfiniteARGeligibility refusal happens BEFOREcompute atchildPC0.
4. **RESULT_PENDING → RESULT_READY:** collector-parity prerequisite uses
   deferredret_pop (publicAPIunchanged): refusalclears/exitsatRETwithoutreplay.
   Successpopwritesboxedcallerresult, leaves savedCALL duringreturnmaybe_collect
   while localresume=CALL+1. AFTERcollection rederiveframe/commitresume as prior
   nativepostGC behavior, thenexisting --budget/freshnormalcaller gates. ExhaustionyieldscallerresumePC, discardsrawcache. Private
   bridge freshmatches/framebinding/committedCALL+resume/dest checks andexact
   resultbitmatch. Changedresultclearspacket andusespubliccallerresumePC.
5. **RESULT_READY → EMPTY:** privatecaller resumesonlyatcertifiedpostcallPC,
   consumesrawresultDIRECTLY (nounwrapofreturnmirror). ALLotherliveoperands
   freshlyread/guardedfromcurrentboxedframe afterGC. Commitpostarithoriginal
   write/tick/retire andleaveRETunexecutedfornormalreturnmachinery. Compute
   postarith ONCE andcommitANYnumericresult inclnonfinite, continuingatNEXTPC;
   only pre-operation eligibilityguard maydeclineatpostarithPC.

## VM seams and attribution

Tiny vm.c seam creates packet and calls NEWmodule optionaldispatch at existing
execute point; helperobservations around existingret_pop/call-returncollect/
budget/re-gate keep order. No movingmaybe_collect or call_enter semantics.
No globalpointertoCstackbudget, no recursive native C stacks. Prefer explicit
helperfunctions togrowoversizedvm.c. Sharedmodulebuild+meson+amalg+headers wired.

Counters/retirement are original-PCowned: prefix/PUSH2/CALL exactlyonce,
leafarith underchilddescriptor, postconsumer undercaller, RETownedunchangedVM.
Privatefallback mustnotdoublecountNX_ENTRY: either declineBEFOREcountingany
entry or share an internalexecutorbody that public/private wrappers enteronce.
Partialcommits resumepublicatCURRENToriginalPC withoutduplicatedprefix/push/call;
CALL semanticcensus/NX_CONT occurs AFTERsuccessfulcall_enter returns, matching
existingnativehelperordering, so CALLcount neednotbevisible duringcallGC.
PUSH committedcallback specifically makesPUSHcountvisibleBEFOREpushGC. Measured
executorentries/VMdispatches canchange with nativecoverage; doNOTfakecounter
identity or equategenerated-onlycensus withtotalVMretirement. Exactoriginal-PC
success/noreplay semantics remain mandatory.

## Actual raw transport and limits

Nativecaller Cdoublelocals →packetdoublearguments →separateleafC f64ABI →raw
resultpacket →privatecallerC arithmetic. Rootedboxedmirrors retainedandbit-
checkedaroundbothGCboundaries; mutationoverridescachedrawvalues. This is real
transport, notwithin-calleeunwrap/helper/reboxsubstitution. Mandatoryboxing,
frames,push/pop,polls,freshmatches/bitguards remain andmaycostmorethanunwrap;
no speeduppromise. Machineproofmustshow rawproducer/consumer orreportrefusal.

## Must-tests before rollout

Exact64chaintransitionfrontierandPC/slot/retirement equality; Q1/Q2/autosuspend;
call/returnGC snapshotandmutation(childargs,parentresult,unrelatedliveoperand,
frame/definition/debug/trace/profile/epoch); nestedtrampoline/finalizer/error
longjmp; alias/sourcewordbreakpoint/duplicateprivatebinding/unloadrefusal;
wrongtype/arity/stack/capacity; signedzero/nonfinite/DBLMAXfallbackonce; alloriginal
PCentries, native/private/forcedkills, independentrawpathhooks; NONNANBOX/
portable/nointerrupt/sanitizers; normalimagecallgraphpublication andindependent
linkedCABI+newfrozencallworkloadmeasurement. DefaultOFFuntilgates/evidence.

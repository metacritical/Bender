# Proof-driven C unboxing improvements

**AI-authored; user-directed. C/originalbytecode kept, noJIT/newIR.** Baseline03a8fbb8; Phase1checkpointffa8efde, Phase2checkpointpendingcommit.

## Phase1 COMPLETE — finite increment proof
183line independentrangeverifier, allrounding proof/guardedFAST+CHECKEDclones; onecheckremovedonly.601proofchecks/8nativeconfigs/full32449/golden492. New72childfrozenstudy independentlyaudited: processinstructions8.5–9.2%lower, NOelapsedwin, codebytes+27.2%. KeepdefaultOFF experimental. scalar-range-results.md/evidence/.

## Phase2 COMPLETE — successful-write representation specialization
118line independentchecker canonicalraw/M1/transfer/destinationtags; singletonnumber/bool/nil only IFdirty, mixed/unknownolddispatch.421line scalarCemitter keepsallstate/polls/retirement/arithunchanged, env/CPP optouts.312proofchecks/9nativeconfigs inclNILunit/roots/parkedmutation/rangecombo; full156suites32761/32761zero skips/golden492. New24no-clockcontrols+72frozenchildstudy allpass/60hashes/all12statsindependentaudit. Threeexecutorsbyteidentical, root1760→1640(-120B/-6.82%,total-1.71%); ALLwall/retiredinstructionCIsinclude1, COPYprocesscyclesalonebelow1notattributedtooptimization. KeepdefaultOFF; codesizecleanupNOTthroughputclaim. scalar-write-tags-results.md/evidence/.

## Phase3 PENDING — exact call-boundary deliverable
Read-only independentdesign discovered a concrete correctness hazard: eagerprivatehelper inparentaftercall_enter BEFOREunchangedtrampoline--chainbudget changesexhaustedcalleeparkedstate PC0→RET and bypassespostGCentryrevalidation. DoNOTimplementshortcut.

Twolegitimatepaths needclear choice:
A. Smaller generation-only ordinarycalleeexecutor→privatedoublekernel afterexistingbudgetgate, preservingframes/polls/bothGCboundaries. Canimprovewithinkernelrawresidency2–8ops, but arguments/resultsSTILLboxedatBenderCALL; thisisNOTcompletedcross-callprivateABIobjective.
B. Real cross-call rawargument/resultprotocol via independentlyreviewedtrampoline/calleeentry/returnABI. Mustdefinebudgetownership, beforeGCmaterialization, postGCreload/revalidation, realframe/root/debug/profile/redefinitionsemantics, precisePCfallback. Feasibleinprinciplebutnewboundedruntimearchitecture, no speeduppromise; NaNboxnumberwrapcanalreadybefree.

ExistingTierAalreadyhasrawdoubleCentrycalls; exposingexistingmacroisnotnewoptimization. No publicABIexecute-signaturehack/globalpointertostackbudget/statusoverloadtosimulatewin. AwaituserchoicebeforesubstitutingAfororiginalobjectiveorbuildingB.

## Integration/constraints
Commit scopedverifiedPhase2; preserveunrelateddirtywork/no push. Allbaselinecurrentruntimebehaviorunchangedoutsideoptin. Phase3andbroaderunboxing/SBCLparity remainOPEN; todo tree mustreflectpending ratherthanallcomplete. OldS5/weighted/SBCL/backend measurements untouched, no retiming/tuning.
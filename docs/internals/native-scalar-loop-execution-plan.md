# Verified bytecode scalar loop lowering

**AI-authored; user-directed. C correctness milestone complete, backend prototypes next.** Existing bytecode is the only Bender IR. Baseline7ac22e00/7ece7333 preserved; no frozenS5/weighted/study performance reruns.

## Completed
- New315line native-scalar-loop module consumes exact verified bytecode and derives path-sensitive header number guards using must-def predecessor intersection. Single header/latch, forward diamonds, +,-,*, comparisons/literals/copies and conditional backedge polling; no name/slot template.
- Runtime scalar tags+conditional dirty state persist acrossiterations; finite result precommit fallback at originalPC; all actualdirty flush; untouched boxed roots preserved; no heap-onlylocal; exactalias/poll/retirement. Selectednoop/dynamicrawuses/division/calls/captures/unsupported refuse.
- Optin BENDER_NATIVE_SCALAR_LOOP1, compilekill0 andforceddecline, oldweighted/sum precedence. Tiny parent integration and automated test/native install wiring.
- Four ordinarysource definitions branch-weighted/extra/copy/root actually enter through normalpipeline targetHOOKs; root has conditional write with incomingheapvalue. Descriptorfullidentity unchanged. Normal O3AOT4executors0TierAimage outputparity passed.
- Final7mode matrix exit0 budget1/2,portable,NONNANBOX,nointerrupt,Ckill,qualifiedsanitizers; exactallPC/state,retirement,overflowalias,parkedmutation/debug,GCroots,conditionalpoll tests. Failed supplementalbool/nil join fixture corrected without verifierwidening, evidencekept.
- Fullnative154summaries31848/31848helperassertions0skips;offgolden492byteidentical. Independentstrongreview acceptedproduction+finaltests. No newperformanceclaim.

## Artifacts
native-scalar-loop-results.md and native-scalar-loop-evidence/ contain results/rawlogs/sourcehashes/pipeline; private root /tmp/bender-scalar-loop-soE2JdFu. Exclude unrelated dirty study/rootplans from checkpoint commit; no push.

## Next phase proposal — not implemented
Use same original-bytecode contract for privately static-linked region ABI shared by standalone C/LLVM/directARM64. Cglue guards/unboxes, region gets scalarstate(noGCptr), emits originalPCops and peredgepoll, returns originalresumePC/status/scalardirtypayload, glue flushes. Same ABI/FP/guards/polls/instrumentation for all backends, compareinlineCseparately. Must independently review layout/preserveABIpoll/GC/retirement beforecode. LLVMSSA onlyoutput notBenderIR. NoJIT/runtimeexecutablememory/globaltoolchaininstalls.

## Pending
1. Commit scoped verified C milestone.
2. Freeze reviewed shared prototypeABI and small exactbytecode subset; inspectavailableLLVMtools.
3. Implement/differentiallyverify C/LLVM/ARM64 offlineprototypes.
4. Freeze distinctnewmeasurementprotocol, collectassembly/bytes/counters/time,independentaudit.
5. Choose/integrateevidence-supportedpath withfallbacks andfullgates; no prematurewholegoalcompletion.
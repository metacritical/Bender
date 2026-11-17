# Equivalent offline C / LLVM / ARM64 prototypes

**AI-authored; user-directed. Bounded comparison completed; retain C.** Existing verified bytecode is sole Bender IR. LLVMSSA/assembly are backend output. Production scalar-CFG C integrated87b0909b; offline prototypes are private/manual experiments, not defaults.

## Completed
1. Same freshverifiedbytecode/private1816byte scalarABI; headerguards/stateinit/flush; exact finite/precommit/poll/dirty/originalPCcontract, noGCpointerinregion.
2. C139lines/LLVM225/ARM64204 emitters, selectedLDCrefused,4actualsource+5supplementalunits. Headerlayout/binary64asserts; properAppleframes, LLVMframepointerall.
3. Seven-mode correctness1339cases each exit0 inclportable/NONNANBOX/nointerrupt/qualifiedsanitizers/instrumentfalse/ABIclobber. Memory/register canaries+realpollstress; independentfinalsource/linkedmachineaudit accepted.
4. FrozenO3sameCPUtarget/noLTO/uninstsameexecutable.12no-clockoracles+analyticVManswers;12warm+96retained8pairedrotatingtriplets allpass no retries/tuning/outlierdrop. Independent92hash/108raw/24stats/12codebyteaudit accepted.
5. LLVM/CelapsedCIsinclude1all4cases; equal424/536/420/376bytes andnearlyidenticalstrategy (twocommutedFADDs plusaddressencodings). MemorybaselineARMslower1.05–1.51xpairedGM; no generalizedbackend/SBCLclaim. KeepCproductiondefault; preserveexperimentalcode/manualDarwinARM64target.
6. Finalnativefullsuite exit0:154helpers31848/31848assertions0skips. Finaloffgolden492byteidenticalagainst87b0909b. Evidence/report sealed, scopedcommit next, no push.

## Artifacts and decision
native-backend-comparison-results.md, native-backend-measurement-protocol.md,
native-backend-prototype-evidence/,native-backend-measurement-evidence/.
Privatecorrectnessroot /tmp/bender-backend-prototype-qyqwabau/artifacts/native-backend-prototype-hQfaT3uW;measurementsiblingnative-backend-measure-NdC47iZr.

## Remaining broader work
This bounded user-approvedbackendexperiment is complete. Wholebytecodefullytyped/unboxed acrossalloperations, generalregions/allocations/calls/containers andSBCLparity remainopen, notclaimedcomplete. Futurework should improve unnecessarysemanticwork/coverage before backendreplacement. NoJIT/runtimeexecutablememory/toolchaininstalls/frozenS5retry. No newmeasurements withoutdistinctreviewedprotocol.
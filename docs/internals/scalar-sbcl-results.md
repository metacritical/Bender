# Verified scalar C lowering versus SBCL: full-call study

**AI-authored harnesses, matched Lisp source, tests, extraction and experiment;
user-directed.** Baseline12192618. This is a NEW comparison of the four actual
source functions accelerated by the broader verified scalar-CFG C lowering.
It is not the earlier six-case ordinary-executor study or the prior C/LLVM/ASM
region-boundary experiment, and no frozen S5/weighted study was rerun.

## Result: SBCL remains faster on these matched full calls

All72scheduled children passed (64retained+8warmups), with no replacements,
outlier deletion or source/codegen/workload tuning. In this bounded experiment,
**SBCL is about2.32–2.77x faster than the NEW verified scalar C path** by paired
geometric full-call elapsed ratios. These are not pure arithmetic-body ratios.

| Function | Bender median | SBCL median | Bender/SBCL paired slowdown [95%] |
|---|---:|---:|---|
| branch-weighted |5.310ms|2.220ms|2.322x [2.192,2.431]|
| branch-extra |5.552ms|1.884ms|2.771x [2.317,3.140]|
| branch-copy |5.500ms|2.374ms|2.338x [2.305,2.372]|
| branch-root |4.841ms|1.844ms|2.641x [2.594,2.695]|

Each interval covers20complete calls (2Mloopiterations). Table medians are eight
observations per runtime; slowdown is exp(mean(log paired Bender/SBCL)), NOT
quotient of medians. Confidence intervals invert the paired SBCL/Bender10000
bootstrap intervals, resampling the eight pairs, seed20261121. All intervals
exclude1. SBCL observations span at least1762clockticks;1microsecond resolution
is small here but not included in sampling intervals. Fixed study leaves the
broader compiler gap open; no SBCL-parity claim.

Whole-process retired-instruction medians (startup/preflight included):

| Function | Bender | SBCL | SBCL/Bender paired instruction ratio |
|---|---:|---:|---:|
| branch-weighted |146.24M|111.61M|.7658|
| branch-extra |158.83M|115.57M|.7298|
| branch-copy |144.32M|112.09M|.7781|
| branch-root |129.36M|109.05M|.8490|

These counters are NOT isolated loop-body retirement and cannot attribute the
elapsed gap to individual guards, polls, allocations or instructions. All raw
cycles/resources and12metric/case summaries are preserved. The completed
independent raw/statistical audit is summarized under Reproducibility.

## Matched workloads and invocation boundary

The original fixture `test/fixtures/native-scalar-loop.ben` is unchanged:
branch-weighted, branch-extra, branch-copy, branch-root. SBCL translation in
`test/scalar-sbcl-functions.lisp` preserves the operation order, double-valued
counter/n/scale, cutoff2, copies, two accumulators and opaque root/carry dynamic
return semantics. SBCL speed3/safety3, NOTINLINE; no forced machine shape or
unsafe result declaration. Both compiled outputs use separate multiply/add,
not fused multiply-add.

N100000,scale.25,20 full calls per measured child (2Mloopiterations); fixed8
paired observations per case, alternating Bender/SBCL order, one warmup child
per runtime/case, no retuning/outlier drop/retries. Exact full-call results:

| Function | Per-call value | Binary64 result bits |20-call sequential checksum bits|
|---|---:|---|---|
| branch-weighted |-1,249,987,498.5|c1d2a052eaa00000|c2174867a5480000|
| branch-extra |-6,249,937,492.5|c1f74867a5480000|c23d1a818e9a0000|
| branch-copy |-1,249,987,499.5|c1d2a052eae00000|c2174867a5980000|
| branch-root |-4,999,949,994|c1f2a052eaa00000|c2374867a5480000|

**Primary window is repeated complete function calls, not isolated arithmetic.**
Bender includes fiber reset/argument placement, continue through actual source
preheader/loop/postlude, result type/finite/bit check and checksum. Fiber/source
allocation, parsing, publication/attachment and one preflight fullcall are
outside inner clock. SBCL includes runtime-selected FUNCALL/arity dispatch,
complete function and analogous result validation/checksum; FASL load and one
fullcall preflight excluded. Distinct ABIs remain: Bender boxed VM frame/fiber
versus SBCL native/Lisp calls, and SBCL bit checks can allocate bignum results.
The residual gap is not automatically pure scalar-loop execution speed.

Whole-process PMU includes source/FASL load, preflight, startup and teardown.
Bender fixture startup assertions/banner are retained while Lisp file defines
functions only; these unequal startups must not be attributed to innerloops.
SBCL get-internal-real-time reports1M units/s (1microsecond quantization);
statistical intervals do not include quantization error. Do not divide this
new table by previous region-plus-state-flush timings with a different ROI.

## Source activation and correctness

Bender compiles ordinary `tools/callgraph.ben --emit-native-lib` from the SAME
source fixture:4frame executors,0Tier-A kernels. Harness loads actual function
objects, confirms all full flags/words/arity/shape, publishes through NORMAL
native_init, and permits lazy attachment on the first actual fullcall. No
assembled descriptor reconstruction or direct manual registration.

Separate activationbinary attributes successful scalar-region hooks to exact
loaded FuncDef AND current frame function; no generic-entry-only activation
claim. At N100000 one no-clock fullcall produced exactly1selected raw hook and
zero other targethooks for eachcase. Timedbinary has no hookmacro, telemetry0.
Native-off controls remain registry0/native_possiblefalse/noattachments.

16 no-clock children (4cases×native/activation/interpreter/SBCL) agree on all
analytic result/checksum bits; elapsednull,actualcalls1,timedcalls0. Another60
small no-clock children (N1,2,3,4,6×4cases×three execution modes) agree exactly.
Untimed direct SBCL edge checks additionally cover root negativeN returning the
identical opaque input object, ±0 zero-trip returning +0, positive small and
fractional4.5 semantics. No function benchmark timing was performed by agents
that authored the sources; parent controls all actual trials.

First Bender no-clock attempt refused because harness incorrectly assumed
runtime quantum defaults were zero. Corrected harness explicitly configures
quantum/inherit/remaining0 as declared protocol; production backedge poll
remains enabled. No runtime/compiler change. Failure evidence retained and a
fresh build used. Generatednative.c is byte-identical across this harness-only
correction, same executor range sizes; binaryaddresses/relocations may differ.

## Machine code and remaining work visible before timing

| Function | Bender whole executor bytes/static instructions | SBCL XEP prefix | SBCL body | SBCL XEP+body bytes/static instructions |
|---|---:|---:|---:|---:|
| branch-weighted |1584 /396|84|156|240 /60|
| branch-extra |2052 /513|84|172|256 /64|
| branch-copy |1612 /403|116|156|272 /68|
| branch-root |1760 /440|84|240|324 /81|

These are exact extracted executable ranges but **not identical attribution
slices**: Bender symbol includes every arbitrary-PC generic path, native guard,
finite overflow/deopt exit, poll and frame materialization, excluding sharedVM,
full_call/reset/continue wrappers and pollcallee. SBCL slice includes checked
external entry (XEP), body, cold boxing/guard stubs, excluding16byte.ENTRY
pseudoheader, pre-XEP constants/trailers and sharedruntime/call/checker code.
Total staticinstructions are NOT per-iteration dynamically retired counts.

Both keep numeric arithmetic unboxed in registers in their tight paths. Bender
retains explicit finite-result guards and calls bender_native_poll each taken
backedge. SBCL steady numeric backedge has no explicit per-iteration poll;
pendinginterrupt checks appear at allocation pseudo-atomic exits. Do not claim
same polling cadence or remove Bender polls just to match staticcounts.

SBCL root machine actually retains carry multiply+doubleboxing for firstthree
iterations and dynamic n<0 return of opaque carry, plus numericreturnboxing.
The compiler did NOT eliminate that carry work. Otherfunctions box returned
doubles. Bender carries boxedroots in scannedframe and flushes conditionaldirty
slots at exits. These representation/runtime-policy differences are part of
what the fullcall measurement measures, not an isolated C-versus-assembly result.

## Reproducibility

[Protocol](scalar-sbcl-protocol.md), [evidence](scalar-sbcl-evidence/).
BenderC343lines/build107, matchedSBCL203 and Pythonrunner, all AI-authored.
OriginalSBCLFASL compiled ONCE from publishedreviewedsource with warningsNIL,
failureNIL (18notes retained); no kernel/main/timing during compile/extraction.
OriginalFASL SHA98d56c365feafed675e2a1b17a5b070277fe3bd238ecd4e2b5b6bf19d6fdcbf1.

Private root `/tmp/bender-scalar-sbcl-study-hlljXXzt`; SBCL compile/code root
`/tmp/bender-scalar-sbcl-compile-R8gTmW`. Initial sealed trialmanifest SHA
cf3ca8b16175e6e98ddc58ee34a28267f0b7cdb0dfde119eff3c5d7124da7047
covers52files including runtime/source/generator/nativeobjects/binaries,
SBCLexecutable/core/FASL, protocol, runner and exactanalytic oracles.
Independent mechanical reviewer rehashed all52inputs before/after (zero changes),
verified all72rawstatuses/commands/oracles/FPpolicy and exactly8alternatingpairs
percase, and recomputed all12summaries/seeded intervals EXACTLY. Strong compiler
reviewer approved source/policy/extractedmachine semantics separately; reviewers
executed no workloads or timings. No runtime tuning or new backend rollout.

## Combined picture and next priority

1. **C versus LLVM/directASM backend choice:** previous same-ABI region study
   found no demonstrated LLVM advantage and slower simpledirectASM. Retain C.
2. **NEW verified C versus SBCL full functions:** this distinct matched workload
   study still finds SBCL2.32–2.77x faster. This closes the missing comparison,
   not the performance gap. It cannot establish improvement versus the old six
   cases because those sources/call boundaries differ.
3. **Visible residual work:** Bender has per-op finite-result checks, explicit
   backedge poll calls and dirty/full-frame state preservation, plus boxed/fiber
   invocation. SBCL has more compact native code and a different interrupt/ABI
   policy. These explain concrete work differences but this study does NOT
   isolate a causal fraction of elapsed time for any one component.
4. Better range/effect proof, fewer unnecessary materializations and broader
   scalar/native calling coverage are more evidence-supported next directions
   than replacing C with LLVM alone. Do not remove guards/polls/GC-visible
   state merely to win a benchmark. Such changes require new correctness proof.

No SBCLparity/universal language claim, no push. Study source additions and
measurements do not modify runtime/compiler behavior.

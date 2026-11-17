# Offline backend comparison: retain C, no demonstrated LLVM win

**AI-authored source/backends/tests/measurement and analysis; user-directed.**
This is a bounded experiment on the SAME verified original Bender bytecode,
not a second IR, JIT, whole-language ranking or new SBCL comparison. No frozen
S5/weighted/SBCL study was rerun. Baseline87b0909b already integrates broader
opt-in source scalar-CFG residency; these offline prototypes are not production
backend defaults.

## Decision

**Keep C/Clang as the production native path for now.** The tested LLVM output
has no demonstrated elapsed-time advantage and essentially the same code
strategy/size. The deliberately simple direct-ARM64 canonical-memory baseline
is slower on these four cases. This is evidence against replacing C with THESE
prototypes, not proof that every LLVM/assembly backend must lose or that there
is no further unboxing/region optimization work.

The major useful work before this experiment was making source residency real
and eliminating repeated boxed-per-op interpretation inside verified regions.
C was already capable of turning those regions into register arithmetic.

## What was held equal

Four actual source functions from test/fixtures/native-scalar-loop.ben:
forward add/sub diamond, two accumulators/different slot layout, retained
copies/arity3, and conditionally written initially heap-valued carry. All have
n100000,scale.25,20repetitions (=2Miterations per measured child); copy cutoff2.

Each backend consumes the SAME freshly verified original words/PC type/effect
contract, not source names/templates or independently inferred hints. One
private scalar-state ABI,1816bytes/alignment8, holds numeric/bool/tag/actualdirty
state and original resumePC/status. C glue guards and initializes state, makes
ONE whole-loop region call, then boxes every actualdirty slot. Region holds no
GC pointers and calls only the same nonallocating backedge poll.

- C and LLVM: Appleclang21,O3,noLTO,no fast-math,no contraction, explicit
  -mcpu=apple-m1,targetarm64-apple-macosx26.0.0. Driver canonicalizes the CPU
  spelling to effective apple-a14 for BOTH; exact features/commands retained.
- LLVM SSA is output only, not another Bender IR. It has no fast flags or poll
  purity attributes; frame-pointer=all ensures valid Apple frame chains.
- Direct ARM64: straightforward original-PC canonical-memory implementation,
  no register allocator/peephole optimizer. Correct32byte frame saves x29/LR
  and x19. This is a baseline, not an agent-tuned optimal assembly kernel.
- Same finite input/result guards, strict default nontrapping binary64, alias
  behavior, conditionaldirty state, taken-backedge poll ordering and exact
  original-PC fallback. No poll batching, no silent unsafe arithmetic.
- All three use instrumented=false during timing. No ABI canary wrapper or
  clobber shim in the timed image. Those belong only to correctness tests.

## Correctness and ABI gates before timing

Final seven-mode matrix passed **1339cases PER MODE**: default, portable
computed-goto-off, NONNANBOX, nointerrupt, qualifiedASan+UBSan, explicitly
uninstrumented regenerated outputs, and private caller-clobber poll stress.
All three compare exact regionfrontier/counters/dirtytags/boxedframe state,
then generic/VM continuation including actualsource outputs. Cases include
signedzero/subnormals, finite overflow, aliases, conditional latch, root/GC,
auto-suspend/quantum remaining, freshreprepare after parked mutation and debug
word bypass. This is header-entry-only prototype support, not arbitrary-PC
production integration.

ABI tests seed/check x19..28,preservedlow64d8..15,framepointer,SPalignment,plus
state-surroundcanaries. A separate shim calls REALpoll then clobbers permitted
GPR/vector/NZCV state including highv8..15 lanes; all27functions still pass.
Independent review inspected source AND final linked code across all27symbols.
No x18 misuse, FPCR changes, fusedmuladd or invalid poll state preservation.
All return statuses resume exactoriginalPC: ordinary boundary, preoperation
nonfinite, interrupted unretired jump. Counters observed only belowUINT64MAX.

The O3 measurement driver has12explicit **no-clock** preflight-only children
before trials. Source finalresult bits match independent analytic answers:

| Case | Actual source result | Binary64 bits |
|---|---:|---|
| weighted diamond |-1,249,987,498.5|c1d2a052eaa00000|
| extra accumulator |-6,249,937,492.5|c1f74867a5480000|
| copied scalar |-1,249,987,499.5|c1d2a052eae00000|
| conditional carry |-4,999,949,994|c1f2a052eaa00000|

Inline-C frontier hashes and accumulated semantic checksums also agree across
all three and were sealed BEFORE measured children, not defined by first result.

## Measured scope and schedule

**ROI = region + shared common boundary + full-frame semantic hash.**

Inside each timed repetition: actual optimized64boxedslot seed copy, complete
statezero/typefiniteguards/unbox, one separate-object backend call, dirty
boxing/flush, type+numericbits hash over actualslotcount and checksumfold.
O3machine confirms memcpy512,prepare/bzero1816,indirectregioncall,flush and hash
remain in the interval. No pointeraddress/inactivepayload hashing. These common
costs are intentional and must not be hidden when comparing backends.

Outside inner timer but INCLUDED in processcounters: sourceparse/compile,
actualVM full-output oracle, breakpointcapture of real header state, one
inline-reference preflight and one SELECTEDbackend preflight plus actualVM
continuation, printing and teardown. Same counts per child. This is **NOT full
source-AOT/VM call end-to-end latency**, and processPMU is not isolatedhotloop.

Frozen schedule:4cases sequential, one excluded warmup per backend/case,
8retained rotating triplets per case (C/LLVM/ARM,LLVM/ARM/C,ARM/C/LLVM repeat).
**96retained +12warmup children**, all passed, no retries/outlier removal or
adaptive sizing/codegen tuning. No concurrent builds during measurements.

## Inner elapsed results

Median of eight intervals per backend; paired ratios are exp(mean(log paired
backend/C)), NOT quotient of table medians. Intervals are10000paired-bootstrap
resamples of the eight triplets, seed20261120,95% (singlehost/fixedexecutables).

| Case | C median | LLVM median | Direct ARM64 median | LLVM/C paired ratio [95%] | ARM64/C paired ratio [95%] |
|---|---:|---:|---:|---|---|
| weighted diamond |7.751ms|7.778ms|11.599ms|1.0209 [.9934,1.0677]|1.4964 [1.4722,1.5215]|
| extra accumulator |8.620ms|8.506ms|12.979ms|.9923 [.9595,1.0355]|1.5062 [1.4492,1.5725]|
| copied scalar |12.004ms|12.269ms|12.642ms|1.0025 [.9833,1.0231]|1.0528 [1.0172,1.0782]|
| conditional carry |7.242ms|7.191ms|10.236ms|1.0017 [.9794,1.0278]|1.4185 [1.3969,1.4431]|

All LLVM/C elapsed intervals include1: **no demonstrated LLVM win**. All direct
ARM64/C intervals exceed1 for this baseline. Do not convert different cases'
ratios into a universal geometricmean language/backend score.

## Whole-process retired instructions

Includes startup and VM/inline/selected preflight; no subtraction. Millions of
instructions, medians of8children. Different backend preflight work is part of
these process totals, not just20timedcalls.

| Case | C | LLVM | ARM64 | LLVM/C paired ratio | ARM64/C paired ratio |
|---|---:|---:|---:|---:|---:|
| weighted diamond |200.48M|200.50M|265.70M|.99976|1.32470|
| extra accumulator |222.79M|222.45M|298.64M|.99891|1.34075|
| copied scalar |211.27M|211.21M|295.18M|.99986|1.39564|
| conditional carry |178.25M|178.48M|233.01M|1.00290|1.30834|

Tiny process-count differences between otherwise nearly equal compiler output
must not be called hotloopoptimization wins. Raw cycles/resources and all24
statistical metric/backend summaries are retained; cyclefrequency/CPU scheduling
and startup scope prevent equating counts with elapsed ratios.

## Exact final machine bytes and static symbol instructions

Actual linked ranges, directMachO filemapping, raw.bin and disassembly retained.
No padding/data in these12ranges: bytes=4*parsedinstructioncount. Includes
entry/exit/branches/finitechecks/stateoperations/pollcall/spills; excludes shared
commonCglue and pollcallee. **These are total STATIC symbols, not executed
instructions per loop iteration.**

| Case | C bytes / static instructions | LLVM bytes / static instructions | ARM64 bytes / static instructions |
|---|---:|---:|---:|
| weighted diamond |424 /106|424 /106|588 /147|
| extra accumulator |536 /134|536 /134|740 /185|
| copied scalar |420 /105|420 /105|564 /141|
| conditional carry |376 /94|376 /94|512 /128|

C and LLVM are **not raw byte-identical**: relocation-dependent page/call
encodings differ. Independent every-word classification also found one
commuted FADD operand order in each firsttwo cases (d1,d2,d1 vs d1,d1,d2),
equivalent in this guardedfinite/defaultFP subset. Remaining differences are
ADRP page references and BL to the same realpoll target. Cases2/3 have identical
instructionstreams after addressfixups; cases0/1 additionally commute thatadd.
Thus equalcodesize/nearlyidenticalstrategy is supported—not an allbytesidentical
or universally equivalentcompiler claim.

The direct baseline repeatedly uses canonical state loads/stores that C/LLVM
optimize. It has more static instructions and more measured wholeprocess work.
A future register-allocating direct backend could change that; no assembly
retuning after results was done here. Replacing C now adds maintenance/ABI/
portability cost without demonstrated benefit in this experiment.

## Integration decision and limitations

- Retain C as default production path. Broader verified scalar-CFG lowering is
  already opt-in BENDER_NATIVE_SCALAR_LOOP1 in87b0909b.
- Preserve offline backends/tests and explicit DarwinARM64 correctness target;
  do not silently install/use LLVM/ASM in ordinary AOT or portable test targets.
- Continue improving bytecode proof precision/unboxing/region coverage, allocation
  and runtime boundary work. This comparison does not achieve SBCL parity or
  finish the broader compiler optimization objective.
- No JIT/runtimeexecutablememory/toolchaininstallation, no arbitraryboxedheap/
  allocation/call lowering, no alternate/trappingFP support, no generalunwind
  guarantee. Source/debugger production entry policy remains existingpath.

## Reproducibility and audit

[Fixed protocol](native-backend-measurement-protocol.md),
[correctness evidence](native-backend-prototype-evidence/),
[measurement evidence](native-backend-measurement-evidence/).
Drivers test/native-backend-prototype* and native-backend-measure*;
emitters tools/native-backend-common/c/llvm/arm64.ben. All AI-authored.

Finalcorrectnessroot `/tmp/bender-backend-prototype-qyqwabau/artifacts/native-backend-prototype-hQfaT3uW`;
measurementroot sibling `native-backend-measure-NdC47iZr`. Sealedmanifest SHA
`80cd0c123e10bb6d3963f6136ee61b31dceecfffb440696186be8345662a88a4`.
Independent strong read-only reviewer rehashed all92inputs before AND after,
audited108rawchildren/commands/oracles/counters, independently recomputedall24
summaries and seeded intervals EXACTLY, mappedall12rawbytes from MachO, and
classified everyC/LLVM encodedworddifference. Reviewer ran no tests/trials.

Initial emitter stringformat bug and runner outputdirectory/binary-name collision
were corrected before finalgates; failedroots/logs retained. Framechain hardening
for ARM and LLVM happened BEFORE timing, followed by fullfinalmatrix+O3review.
No speedup selected through rerunning/tuning, no records discarded.
Final broad native suite passed exit0:154helper summaries,31,848/31,848helper
assertions,0helper skips; examples compile-only. Log
`/tmp/bender-backend-final-full.log` copied into correctness evidence. Final
emit-off golden comparison also passed492cases byte-identical against87b0909b;
log `/tmp/bender-backend-final-golden.log` copied into correctness evidence.
These are final actual gates, not inherited from an earlier checkpoint. Nothing pushed.

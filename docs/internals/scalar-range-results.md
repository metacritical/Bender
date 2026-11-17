# Phase1: independently proven finite increment, no established elapsed win

**AI-authored implementation, proofs, tests and experiment; user-directed.**
Baseline03a8fbb8, keep C/original bytecode. No separate Bender IR, JIT, unsafe
hint trust, poll changes or frozen-study repeats. This is one bounded step of
the approved larger unboxing plan; representation and typed-call phases remain.

## Implemented

New183line `tools/bytecode-range-verify.ben` reconstructs original-word scalar
facts, finds H LT(counter,bound)/H+1 JMPNO-outside with exactly one counter write
ADDIM counter,counter,1 and no bound write; all selected writes including
unreachable count. Header-rooted forward CFG reachability cuts the sole latch
edge, then removes the true edge: site must be reachable normally but not after
cut. No names, fixed slot layout, workload numbers or PGO enter this proof.

Uniform guarded domain: counter∈[0,2147483647], bound∈[0,2147483646], with existing
number/finite guards retained. At increment true-edge dominance gives counter
<bound and no previous counter write in that traversal. Exact sum is in
[1,2147483647); endpoints are exactly representable, so EVERY IEEE binary64
rounding direction yields finite result≤2147483647. Fractions valid; no integral
or rounding-mode assumption. Skipped increment preserves invariant. All future
iterations preserve range; invalid entry chooses original checked path.

Immutable certificate binds original identity/full fresh scalar contract/site/
operand slots/guard intervals/invariant/edges/reachability. Verification freshly
recomputes all fields with bounded structural comparison; no trusted marker.

`native-scalar-loop.ben` now370lines. New opt-in
**BENDER_NATIVE_SCALAR_RANGE=1**, meaningful only with scalarloop1, lazily loads
range verifier. Independently verified proof emits FAST+CHECKED raw clones from
ONE shared original-PC emitter. Common initialization/type+finite guards and
scalarhook once. Additional ranges select FAST once; failure stays checked
native (no deopt/lost eligibility). FAST alone omits ONE site's result-isfinite
chain; original double computation/destination/tag/dirty/tick/retire unchanged.
Every other finite check, poll, original fallbackPC and full-state flush remains.
Ccompile range0 excludes FAST/guards; env0 or proofrefusal emits old C exactly.
Rangehook separately proves entry. This does not claim termination/range for
all arithmetic or finite Number generally.

## Gates and actual source coverage

-601/601 adversarial proof checks, zero skips. Exact schema/identity/raw/debug/
  forgery/dominance/writer/budget tests. One initial test assumed ASM retains
  declared65slots; ASM recomputedactualslotcount, so final fixture explicitly
  supplies invalid65slot metadata and asserts fixture count before refusal.
-8native modes pass: budget1/2,portable,NONNANBOX,nointerrupt,Ckill,qualified
  sanitizers,env-off. Four-tier interpreter/generic/current-scalar/newrange
  full-state comparisons, originalPCs/retirement, alias overflow, roots, carried
  mutations/debug/resume, auto-suspend, guards±0/fractions/nonfinite/nonnumbers.
- Genuine mode-sensitive1+2^-53 midpoint test: upward counter becomesnextafter1,
  nearest-even/down/towardzero becomes1. Not just exact arithmetic in4modes.
- Scalar-valid/range-invalid +2unit emits byte-identical currentchecked C when
  requestedrange1vs0: checked scalar residency retained, no rangehook.
- Four actual ordinarysource definitions get independent proofs at sites
  11/14/13/11, boundslot0,counters3/3/5/4. Normal callgraph/native_init exact
  source/frame hooks prove FAST source activation; no asm source replacement.
- Env-off emitted C for all4 is byte-identical to saved prepatch output.
- Final native regression exit0:155helper suites32,449/32,449assertions,0skips;
  examples compile-only. PGO parity failure messages are intentional negative
  tests in suite-aot-multiseed, not failures. Offgolden492byte-identical03a8fbb8.
- Sanitizer has known customstack __asan_handle_no_return warning(issue189),
  preserved; no warning-clean/universal sanitizer claim.

Strong independent reviewer accepted mathematical/source/emitter/tests and
actualtimed linkedmachine gates; reviewers executed no workloads/builds/timing.

## Actual machine delta and size tradeoff

O3 timedlinked FAST increments really lose integer-bitmove/abs-mask/cmp/branch
finite chain before the same real backedge poll. CHECKED clone and baseline
retain it; other FAST multiply/add/sub finite chains remain. Both FIRST and
steady FAST iteration examined. No hidden compiler merge restoring check.

| Source | Before whole executor | After whole executor | Growth |
|---|---:|---:|---:|
| branch-weighted |1584B/396staticins|2036B/509|28.5%|
| branch-extra |2052B/513|2756B/689|34.3%|
| branch-copy |1612B/403|1936B/484|20.1%|
| branch-root |1760B/440|2188B/547|24.3%|

Total7008→8916B(+27.2%). Includes generic/checked/FAST alternate paths; not an
executed hot-loop count. Extraentryguards and clone growth are real costs.

## Frozen NEW before/after experiment

N120000,scale.25,reps24 (2.88M TIMED iterations/child plus one untimed120k
preflight),four originalfunctions; copied cutoff2 and opaque root. The frozen
protocol's shorthand iterations/child denotes the timed loop; its original
pretrial file/hash is retained unchanged. Same actual-source normalpublication+lazyattachment,
same compiled runtimeobject perinstrumentationclass, O3strictFP/noLTO M1macos26.
Write-tags0; no otherphase mixed in. Timedhooks/telemetryoff; separateactivation
builds show selectedscalarhook1both, rangehook1onlyafter.24no-clock controls
(native/activation/interpreter×variants×cases) passed exact analytic bits.

Full-call ROI includes reset/args/continue/preheader/loop/postlude/type/bitcheck/
checksum. One preflight excluded; source/alloc/publication outsideinner but
includedprocessPMU. Samehost binaries and FPCRdefault0, pollscadenceunchanged.
Eight balancedpairs/case +onewarmup/variant/case =64kept+8warm, ALL72status0.
No retries/outlierdrop/tuning; all checksum/oracle/mode/descriptor gates pass.
Bootstrap10000pairedresamples8pairs,seed20261122,global case/metric order frozen.

| Source | Before median | After median | Paired after/before [95%] |
|---|---:|---:|---|
| branch-weighted |7.992ms|7.421ms|.9625 [.8662,1.0856]|
| branch-extra |8.374ms|8.132ms|.9530 [.8731,1.0207]|
| branch-copy |8.421ms|7.464ms|1.0502 [.8778,1.3736]|
| branch-root |7.247ms|7.266ms|1.0037 [.9531,1.0406]|

**All elapsed intervals include1: no established elapsed-time win.** Copy's
paired geometricratio is worse despite a better median; retained variability
must not be hidden by selecting median ratios or rerunning that case.

Wholeprocess instructions pairedafter/before .9099/.9145/.9080/.9098 (roughly
8.5–9.2%lower); allinstruction intervals below1. This is genuine recorded work
reduction, but includesstartup/preflight and cannot be labeledpureloopcounts.
Processcycles intervals also allinclude1. Removing instructions is NOT an
elapsed speedup guarantee; clonedcode/guard cost and scheduling remain.

## Decision

Keep range optimization OFF BY DEFAULT/experimental. Retain bounded verifier,
regressiontests and measured opt-in: proof is sound and actualcheckremoved,
but+27.2%code size without established wall-time benefit does not justify a
universal rollout. No claimed closure of2.32–2.77xSBCLgap; old SBCL timings are
different protocol and not divided into this table.

Phase2 actualpostrange rootexecutor still contains redundant conditionaldirty/
write-tag decisions on exits, so singleton SUCCESSFUL-WRITE tag specialization
has a concrete next target. Preserve necessary outerdirty/zero-triproot state;
no expectation of2xwin from exit-only work. Phase3 ordinaryprivateunboxedcalls
still requires exact frame/GC/poll/redefinition boundary design; existingTierA
alreadyhas typedCentry so simplyexposingit is not a new optimization.

## Evidence

[Protocol](scalar-range-measurement-protocol.md),[raw/correctness evidence](scalar-range-evidence/).
Private `/tmp/bender-scalar-range-KUJVIIcg`: finalmatrix
`artifacts/native-scalar-range-DbwzTOwF`, actualmeasure/,machine-before/after,
preflight-measure/,fixed-trials/. Initialseal f246... retained; finalpretrial
seal24b1a555b70ce751a2bdd5df9e6c073320a8f590ef6a0ea5f43c600affddd256
covers59unchangedfiles. Validation-only runner/explicitRNGmetadata hardened
BEFOREtiming, no binaries/workloads changed. Initialsafe-but-not-optimizing
emitter forgot to consume skip-site; caught by source+emissionreview, corrected
before finalgates/trials. All failures/corrections retained. No push.

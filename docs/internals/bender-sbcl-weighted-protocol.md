# Matched weighted-loop instruction protocol

**AI-authored, user-directed; fixed before comparison trials.** Neither the
prior spectralnorm instruction estimate nor the frozen S5 experiments is used.

## Work and semantics

Use the committed Bender resident executor binary SHA256
`38782575ace98e27596639f70889cbdf72786f4488a646825f56ce1d587036a6`
and an SBCL2.6.10 FASL compiled before timing. Both compute100calls of:
`total=+0.0; i=+0.0; while(i<n){p=i*scale;total=total+p;i=i+1.0;}return total`.
All five scalar values, including n and i, are double precision. Inputs
n=1,000,000,scale=.25 are supplied at runtime in SBCL and passed through a
runtime call boundary in Bender. No integer-counter shortcut, FMA, closed-form
sum, loop unrolling adjustment or cross-run tuning. Inspect actual disassembly
before measurement; refuse comparative arithmetic claims if semantics differ.
The checksum over100calls must have bits`42a6bcc2a117c000` in both languages.

## What the comparison does and does not equate

Bender remains interruptible at every backedge via its normal external poll,
quantum0. SBCL keeps its normal compiler safepoint/interrupt machinery. Do not
disable either to manufacture equivalence. Report each mechanism explicitly;
this is a comparison of actual implementations, not equal scheduler semantics.
Boundary work differs: Bender resets a fiber99times, SBCL calls its native
function100times. Both include per-result checksum/checks in their inner
measurement. SBCL startup/loading its core/FASL is not identical to Bender
startup; process instruction totals include it. No repeated SBCL compilation
inside measured children.

## Fixed trials

- One excluded warmup child per language.
-16paired trials, alternating Bender/SBCL then SBCL/Bender. No retries,
selection, dropping outliers, workload changes or adaptive extra trials.
- `/usr/bin/time -l` supplies process instructions/cycles/elapsed/resource data;
keep raw stdout/stderr/status for every child.
-120second child-group timeout, kill whole group and retain output on failure.
Abort on any nonzero status or checksum mismatch.
- Record executable, FASL, source, version and flags hashes before trials.
- Report medians and geomean paired SBCL/Bender ratios with fixed-seed20261118
10,000paired-bootstrap95% intervals. These are within-sample intervals, not
cross-language causality or population-performance guarantees.

## Instruction reporting

Count explicitly identified continuing-loop hardware paths from actual
compiled/disassembled code. Show multiply, accumulation, induction, comparison,
branch, call/check/safepoint and memory/spill instructions separately.
Bender's8caller instructions exclude executed instructions inside its poll;
SBCL count must use the same path boundary convention. Whole-process counts
normalized by100Miterations are approximate inclusive counts, not purebody or
per-op expansion. Innerelapsed clocks may differ in granularity; state that
and prefer instruction-count comparison for the user's question.

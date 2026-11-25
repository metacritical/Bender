# Numeric native gap: executor evidence and decision

**AI-authored analysis under user direction; static inspection only.** No build, benchmark, binary execution, or timing was performed. Phase C/D remains formally deferred; this report does not authorize reopening or implementation. The retained generated C is ignored by Git and may not be present in another checkout; its capture manifest identifies revision `77a9e0f29...`, compiler and hashes (`bender-codegen-evidence/spectralnorm/manifest.json:1–16`). The current emitter is later; do not assume these historical binaries represent current code without recapture. Campaign counters and ablations below are different historical builds. Source-line operation counts are **not machine-instruction counts, retired operations, or execution time**; compiler optimization and inlining may fold many of them. The SBCL best ARM64 counts are static machine instructions under lower-safety invariants, not identical semantic guarantees (`sbcl-codegen-verification.md:3–18`).

## Decision and attribution

**Recommendation: do not yet request a decision to reopen C/D.** The evidence strongly motivates numeric optimization, but identifies substantial boxed, non-resident codegen work to investigate first, especially repeated array call ladders, safe division and redundant guards. Spectralnorm already stays native through the hot loop, so its case is not established by cross-VM-boundary persistence. After valid causal measurements and a concrete non-typed ceiling, a remaining compelling gap together with a reviewed, materially different resolution of the deferred FP, publication, GC, deopt and poll gates would justify bringing a narrowly scoped reopening decision to the user. This is not a claim those gates are solved (`phase-bc-decision-audit.md:3–20`, 30–39).

| Fraction of excess runtime over SBCL | nbody | spectralnorm |
|---|---|---|
| (a) boxing/decode and guards | **Unknown**; many source sites | **Unknown**; fewer outer sites plus helper validation |
| (b) VM boundaries | **Unknown**; one unconditional divide per pair plus possible call/put fallback | **Unknown**; whole-process boundary count is tiny, so repeated inner-loop boundary exits are not supported by this capture |
| (c) arrays/barriers | **Unknown**; many reads and writes; historical barrier gain already available | **Unknown**; one read per element, writes per row |
| (d) polls | **Unknown**; multiple call polls and loop poll | **Unknown**; multiple call polls and loop poll |
| (e) other: helper calls, frame traffic, arithmetic, control, scheduling | **Unknown** | **Unknown** |

No sound nontrivial numeric range for individual fractions follows from the available observations: 0–100% is the honest mathematical bound, and categories overlap. In particular, samples include scheduler waits, executor symbols are opaque, and contaminated exploratory timings and whole-process counters do not separate costs (`perf-attribution-campaign.md:3–12, 30–45, 57–75`). An operation-site count is not a time percentage. No equal-cost assumption can convert it into one.

## Per-iteration static evidence

Counting convention: a *site* is one explicit generated C expression/macro on the ordinary continuing path, not an ARM instruction. Guards may be redundant and eliminated, fast-path predicates and helper internals are not fully expanded, and array access can fall back. `unwrap` counts explicit `bender_unwrap_number` in the outer executor arithmetic/comparison only; numeric boxing here is a NaN-box representation operation, not necessarily heap allocation. Backedge poll counts omit conditional call-path polls, reported separately. A VM boundary is not the same thing as a guard failure, a poll interrupt, or every native return. The generated C excerpts are retained local capture artifacts under `bender-codegen-evidence/`.

| Kernel / continuing unit | Numeric sites in outer executor | Array, boundaries and polls | Actual arithmetic written in C / SBCL best |
|---|---|---|---|
| nbody `advance` pair, PCs 7–64 | 57 `NX_NUM`; 57 explicit number unwraps (55 arithmetic, 2 loop compare); 28 numeric wraps including `j++` | 18 callable array reads plus one sqrt call; 6 put attempts; 1 unconditional division boundary; 1 backedge poll and a successful call-path poll at each callable read/sqrt (path-dependent) | 27 FP arithmetic operators plus loop increment in executor; sqrt helper and VM division separate. SBCL: **80 ARM64 instructions/pair**, including FSQRT/FDIV and loop control (`sbcl-codegen-verification.md:100–112`). |
| spectralnorm `Au`/`Atu`, one matrix element, PCs 6–15 | 7 `NX_NUM`; 7 explicit outer unwraps including comparison; 3 numeric wraps; A wrapper adds 2 argument number checks, 2 unwraps and a result wrap, plus pure-call eligibility checks | 1 A helper call, 1 callable array read; no inner put; 1 backedge and typically 2 call-path polls; one put per completed row | Outer C multiply, add, increment, compare; A C body has 4 adds, 1 multiply, 2 divides; compiler may lower divide-by-2 to multiply. SBCL **24 instructions/element** including control (`sbcl-codegen-verification.md:137–145`). |
| mandelbrot `mandel-iter`, continuing iteration PCs 3–21 | 24 `NX_NUM`; 24 outer unwraps (21 arithmetic, 3 comparisons); 11 numeric wraps including counter | no read/put/call in recurrence; 1 backedge poll, no normal interior boundary | 6 C multiplies, 3 adds, 1 subtract plus counter increment and comparisons; SBCL **16 instructions**, 13 on escape (`sbcl-codegen-verification.md:84–96`). |
| fannkuch `count-flips`, swap PCs 14–22 | 4 `NX_NUM`, 4 unwraps including compare, 2 numeric wraps for indices | 2 array calls, 2 put attempts, 2 call-path polls and 1 backedge poll; failed puts boundary | numeric index compare/increment/decrement; no floating-point data kernel. SBCL **20 instructions/swap** with two bounds checks (`sbcl-codegen-verification.md:37–48`). |

Source ranges: nbody `bender-codegen-evidence/nbody/native.c:1375–3240`; spectralnorm `bender-codegen-evidence/spectralnorm/native.c:169–372, 519–722`; mandelbrot `bender-codegen-evidence/mandelbrot/native.c:160–246`; fannkuch `bender-codegen-evidence/fannkuch/native.c:382–592`. Counts include comparisons and arithmetic in the selected PCs and exclude setup and alternate branch exit. Polls on array calls are semantically meaningful call polls, not merely compiler instrumentation. For nbody sqrt, call ladder outcome depends on callable identity, S4 eligibility and runtime state; do not assert all 19 calls always take one exact arm. `main` (`nbody/native.c:5532–6757`) drives calls and eventually tail-call boundary, not the pair computation. Fannkuch `fannkuch-core` (`fannkuch/native.c:726–1608`) contains additional callable reads, six static put sites across multiple branches and calls into `count-flips`; it is branch-dependent, not six stores per swap. Its output and permutation-generation work cannot be collapsed into the count-flips swap count.

Concrete excerpts:

```c
/* nbody/native.c:2056–2062, pair magnitude */
NX_NUM(21,25); NX_NUM(15,25);
s[16] = bender_wrap_number(bender_unwrap_number(s[21]) * bender_unwrap_number(s[15]));
NX_BOUNDARY(26); /* div: VM executes once */

/* spectralnorm/native.c:358–372, outer Au body */
NX_NUM(10,12); NX_NUM(9,12);
s[11] = bender_wrap_number(bender_unwrap_number(s[10]) * bender_unwrap_number(s[9]));
NX_NUM(6,13); NX_NUM(11,13);
s[6] = bender_wrap_number(bender_unwrap_number(s[6]) + bender_unwrap_number(s[11]));
/* later */ NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(15,BENDER_NATIVE_INTERRUPT);

/* spectralnorm/native.c:2243–2250, linked C A helper */
s2 = p0 + p1; s3 = s2 + 1; s4 = s2 * s3;
s3 = s4 / 2; s4 = s3 + p0; s4 = s4 + 1;
s5 = 1; s3 = (double)(s5) / s4;
```

For the actual array read fast path, `spectralnorm/native.c:229–251, 312–334` dispatches on callable type, checks ARRAY, integer index and bounds, loads a boxed slot, polls, then resumes. Other callable types use a generic helper or VM; stack and environment guards precede it. Put sites try array, buffer, table in order and boundary on failure (`fannkuch/native.c:564–579`). Current array helper validates array, integer, nonnegative index and bounds before store and calls `bender_gc_barrier_value` (`src/core/value.c:880–901`); the value barrier may elide immediate values, so six nbody put sites do **not** imply six expensive GC barriers. Repeated callable checks and helper machinery remain even when immediate-value elision applies. Fallbacks and errors must preserve exact PC and effects.

Nbody sqrt is a call site immediately before the multiplication and division (`nbody/native.c:1975–2062`); do not infer whether the call actually fell back from its presence. The division PC is unequivocally VM-owned in this captured executor. Current emitter explicitly quarantines division because C may change NaN sign/payload (`tools/loop-executor.ben:850–856`, commit `a71e8df32`); matching just finite benchmark outputs is insufficient. In contrast, spectralnorm's A helper is independently generated C with two divides and an argument-checking wrapper (`spectralnorm/native.c:2238–2251, 2271–2298`). Its inner-call speed and exact FP semantics require separate qualification: the executor division boundary policy does not prove the wrapper is equivalent for every FP input.

## Counters and workload denominators

The perf inputs were nbody 5,000,000 and spectralnorm 5,500 (`quantum-expiry-counts.md:9`). Nbody has 10 pairs/step (`bench/benchmarksgame/nbody.ben:64–88`), hence 50 million pairs; whole-process 3,567,790,161 native ops / 50 million = **71.36 native ticks per pair-equivalent**, including position updates, main and setup, not pair-only ticks or CPU instructions. Its 54,723,649 boundary exits / 50 million = **1.0945 exits per pair-equivalent**, also whole process, not proof of exit reason; PC26 independently establishes a divide boundary in the selected capture. Counters are from `perf-attribution-campaign.md:47–61` and need not match the generated C build.

Spectralnorm calls `AtAu` twice in each of ten iterations, with one Au and one Atu each (`bench/benchmarksgame/spectralnorm.ben:18–35`): 40 passes × 5,500² = **1.21 billion element visits**. Whole-process 12,102,265,768 native ops / 1.21 billion = **10.002 native ticks per element-equivalent**, including other work. There were only **41 boundary exits** whole process in that profile, not 41 per pass, and 66 global VM exits. These counters cannot be assumed exhaustive of all possible calls, interrupts or costs, and they cannot identify exit PCs, but are inconsistent with one counted VM boundary for every inner element in that execution. The explicit separate A wrapper explains how division can run without executor division PC exits. Poll interrupts are a separate category.

## Candidate tracks and payoff hypotheses

The following are **unvalidated, deliberately broad prioritization estimates**, not measured fractions, additive effects, confidence intervals, promises, or permission to implement. Ranges refer to percentage reduction of the *current excess time over SBCL*, conditional on a successful safe implementation and comparable baseline; zero includes failure to realize a safe optimization. They should be discarded if a causal A/B contradicts them. Since the baseline is ~30×/15×, a 10% excess-time reduction would leave approximately 27.1×/13.6×, not parity.

| Track, without cross-boundary typed residency | nbody | spectralnorm | Conditions |
|---|---:|---:|---|
| Boxed native divide and fewer safe call/VM handoffs | 0–20% | 0–3% | Nbody divide is one boundary/pair. Must establish exact VM NaN bits, signed zero, FP environment, flags/traps, compiler and deopt semantics; helper call state, PC, GC and polls also need proof. Spectral A already uses C division; its semantics need separate audit. |
| Reuse guarded doubles/indices as C locals within a straight-line executor region | 0–25% | 0–25% | Design only: materialize exact boxed values before every observable exit, poll, call, GC and fault; preserve operation order and bitwise FP behavior. Locals spanning a safepoint or requiring deferred publication may enter the *deferred* Stage0/strict-FP scope, so obtain independent review; do not rename C/D to bypass deferral. |
| Array fast-path/guard/call-ladder specialization | 0–25% | 0–20% | Preserve callable semantics, bounds, mutation, poll count, GC and slow paths. A historical read-on/off comparison showed appreciable but build-specific gains (`array-fastpaths-2x2-results.md:28–48`); do not count already-enabled optimizations again. |
| Further numeric-store barrier overhead | 0–5% | 0–2% | Numeric-immediate elision has already been promoted (`array-fastpaths-2x2-results.md:62–64`); old fannkuch ~0.88 and nbody ~0.92 ratios (`bender-sbcl-dynamic-instruction-economics.md:37–42`) compare earlier builds and are not future headroom. Never remove barrier for pointer-capable values. |
| Poll/scheduler implementation with equivalent fairness | 0–15% | 0–15% | Preserve call/backedge polling and scheduling contract. Timeslice-off changes fairness; contaminated selected ratios 0.790/0.826 are not production speedups or pure poll attribution (`quantum-expiry-counts.md:299–319`). |

Cross-boundary unboxed residency could remove repeated boxing, guard and frame traffic that must otherwise be reconstructed at VM-visible transitions, and typed arrays could change storage/load representation. It is **not required** to remove all local redundancy or all boundaries. Conversely it cannot eliminate required polls, bounds semantics, GC roots, or exact FP obligations; its potential payoff is not quantified by these listings. Full eligibility, publication, invalidation, exception and observer proofs remain deferred.

## What evidence would change the decision

After the running timed job finishes, use a quiet-machine paired baseline with oracle and generated-image hashes, exact flag/port invariants and per-PC exit/poll/guard counters. Compare one independently reviewed, semantically sound intervention at a time with controls; inspect linked disassembly and count dynamic visits, transitions, helper calls, stores and scheduler effects. Determine how much of each gain was already enabled and how much remains; do not add overlapping ablation percentages. Only then assess whether non-typed tracks have hit a practical ceiling, and bring a specific Phase C/D reopening proposal with independent correctness prerequisites to the user if the remaining cost justifies it.

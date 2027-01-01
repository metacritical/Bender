# Whole-program specialization: plan and progress

User-directed priorities, AI-authored implementation log by OpenAI GPT-6.3 Astra.
Base: `5b392edbd` on `perf/aot-backend`. Check items only after verification.
This tracks compiler work alongside the frontend roadmap. It does not change defaults.

## Phase 1 — P0: shared inference and representation

- [x] Locate the semantic SSA solver (`early-inter-flow.ben`, `early-inter-worklist.ben`)
  and separate it from the native ABI inference in `callgraph-inference.ben`.
- [x] Propagate nonnegative bitmask bounds across calls with merged numeric inputs.
- [ ] Extend interprocedural facts further; test recursion, mixed callers, unknown edges and budgets.
- [ ] Carry unboxed arguments, results and captures across proven calls; test invalidation.
- [ ] Specialize by argument types with bounded variants and a generic fallback.

## Phase 2 — P0: arrays and loops

- [ ] Infer homogeneous element types, tracking mutation and aliases.
- [ ] Hoist redundant guards using induction and range proofs; retain zero-trip behavior.
- [ ] Compare Fannkuch, spectral norm and matrix loops against VM output and optimized assembly.

## Phase 3 — P1: allocation and calls

- [ ] Extend escape and alias summaries through calls and mutable captures.
- [ ] Scalar-replace eligible tuples, records and closures; preserve identity and GC roots.
- [ ] Cost inlining using body size, loops and register pressure.
- [ ] Evaluate pure constant calls under a budget, preserving exceptions and binary64 behavior.
- [ ] Specialize hash and string operations; verify mutation and equality semantics.

## Phase 4 — P2: profitability and backend verification

- [ ] Expose safe vectorization opportunities; preserve rounding and alias constraints.
- [ ] Use profile feedback to rank proven candidates. Measure misses, code size and compile time.
- [ ] Compare generated C, direct AOT and JIT separately, confirming actual entry and fallback.

## Verification and log

Keep proofs shared and target lowering separate. Preserve suspension, poll positions,
deoptimization and exact VM results. Before performance changes capture bytecode
and optimized SBCL assembly. Use clean, version-checked builds, focused regressions,
full tests, then matched repeated timings with checksums. Keep raw captures private.
Record failures and regressions before considering default changes.

2027-01-01: Started Phase 1. The existing solver already propagates facts through
known fixed-arity calls and widens escaping parameters. Inspect transfer functions next.

2027-01-01: `084009a46` extends `early-facts.ben` for `band` with a proven
nonnegative integer constant on either side. Bounds describe normal returns only.
The existing finite grid rounds 255 outward to 256; no change to throw behavior.
Clean `NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1` build reported `1.0.0-084009a46`.
`BENDER_NO_PROFILE=1 build/bender test/suite-wpo-inter-flow.ben`: 143/143 passed,
including reversed graph order, two callers, forwarding, zero and negative masks.
Full `make test` passed with the same flags and `BENDER_NO_PROFILE=1`.
The GC barrier test caught the deliberately broken `NO_OVERFLOW_MAJOR` mutant
as expected. No timing or native entry claim.

2027-01-01: Recorded clean `bf45af2d5` bytecode and optimized SBCL ARM64
listings for all nine Game sources and three vector variants. Six balanced
baseline rounds checked every output. Six Bender builds accepted shared
training; the three stdin programs used static ranking. An initial profile
reuse experiment changed options and was rejected; retraining isolated
the full-writer regression with `GLOBAL_ARRAYS`. Keep one compiler
configuration across programs and separate source variants.

2027-01-01: `83dce8025` adds [explicit byte operations](string-bulk.md)
with separate workload variants. `93079528d` adds [PEG scanning](peg-scan.md)
for existing calls. The shared array selection now retains the existing
full-writer optimization only after checking both representations.
Initial shared-array suite: 215/215 after correcting the fixture to return
an ordinary array read instead of a tail call. Clean qualification pending.

2027-01-01: `137c85009` retains integer full writes in the shared planner.
`2af8b86da` carries [signed bitwise values](bitwise-inference.md) across
guarded private calls in the optional C machine path. `GLOBAL_ARRAYS=1`
also lets the strip planner consider a captured result of a local sequence
factory. A final symbol bound directly to a sequence constructor is only
a hint. Live receiver, element, index, capacity and poll guards still apply.
In the reverse-complement listing this admits PCs 3–22. The outer input
loop still has multiple latches and calls outside this strip.

2027-01-01: `64b7c8502` clean native build: bulk strings 35/35, PEG
748/748, shared arrays 215/215, bitwise 86/86 (99/99 with native entry
and again under forced deoptimization), interprocedural flow 143/143,
full writes 53/53. Six balanced rounds of baseline and current C AOT
checked 108 timed outputs. Regex-redux, reverse complement and Fannkuch
improved. K-nucleotide took 2.2% longer, binary trees 1.4% longer.
The separate variant run used three different sources. `876e357eb`
limits mask storage across callbacks and adds collection while suspended.

2027-01-01: Phase 2, guarded byte reads and partial loops. With
`BENDER_WPO_GLOBAL_ARRAYS=1 BENDER_WPO_CALL_ABI=1`, a byte append loop
with one invariant frame receiver can propagate `[0,255]` from a checked
byte source. The shadow is written only after the read poll. Aliased
source and destination buffers take the boxed path. A refused multi-latch
nest can also keep a separate append arm native, leaving the other arm
before its first instruction. The planner checks the branch, original
liveness, predecessor sets and a 128-PC limit. It never changes bytecode.
Recovery restores the cursor and live values, and resumes at the original
PC. Other calls, mutable receiver slots and nested loops on the retained
path exclude this attempt. The first fixture printed array addresses;
it now serializes the event values. Exploratory linked checks passed.
On macOS/Linux ARM64 with Clang/GCC and native executors, run
`make NATIVE_EXECUTORS=1 test-wpo-byte-path` after a matching clean build.

2027-01-01: `022c7013b` implements partial loops. `56550dbe1` exposes
independent lanes in the [long string hash](string-hash-blocks.md).
Clean native build: hash 57/57, PEG 751/751, factory 5/5. Native Game
oracles passed for reverse complement, regex-redux and k-nucleotide,
including 1,182,908 table buckets. `test-wpo-byte-path` requires a
build without `DIRECT_JIT_LOOPS=1`; the first attempt hit that build
mode check. Two partial timing attempts had stale training profiles
while compiler files changed. Neither supplies an aggregate.

2027-01-01: Phase 3, [temporary keys](slice-hit.md). `46b8a4265`
checks both call sites and the sole SSA use. The clean ordinary native
build passed the 12 planner tests, byte-path entry, build profiles,
captured state and native strip calls. The first linked slice test
reported zero commits. The light-frame permission word had not yet
been refreshed by the boxed executor. `48f48c0af` checks its live
inputs; the isolated probe now reports 47,999 updates in each direction.
The benchmark runner opts into `BENDER_WPO_SLICE_HIT=1` for every source.

Independent review prompted additional guards. Keep nested helper PC
spaces separate, reject captured arguments to frame-only byte appends
and decline ordinary receiver reads alongside private array copies.
The linked byte test now counts actual byte loads and omitted-arm
exits separately, observes the length after aliased appends, and checks
an invalid lookup element after successful appends.

2027-01-01: `420854f9d` guards mixed receiver plans and nested calls.
Array bounds elimination now requires the comparison to dominate the
access and intersects checked indices across every predecessor and
backedge. A nonnegative initializer must also dominate when the index
has no incoming range proof. Five new checks exposed the old lexical
alias tracking; `test/suite-wpo-strip-receivers.ben` now passes 17/17.

2027-01-01: `894cfae39` checks index proofs at joins. Clean native
`b7e780552` passed 12 focused suites, byte paths, table calls, build
profiles, captured state, strip calls, array writes and benchmark runner
tests. The two nine-program panels at this revision are diagnostic only:
a later review identified a debugger-visible slot mismatch. A new
linked regression reproduced it after 11 updates, when `debug/stack`
reported nil instead of the last string. The revised [slice path](slice-hit.md)
materializes the last string and elides only intermediate strings inside
a bounded run with no observable exit. The planner checks passed 21/21
and the isolated linked regression passed after the fix.

2027-01-01: `55e7642e9` restored the last slice and bounded consecutive
hits. Another review found a refusal that raised `FE_INEXACT` for a
fractional end after an invalid start. A direct runtime probe confirmed
the extra flag. The new index guard uses integer bits and the direct C
test checks five refusals with `FE_DIVBYZERO` already set. A separate
UBSan differential experiment checked 528,384 inputs. Timings before
this correction remain diagnostic.

2027-01-01: `55e7642e9` passed the 12 focused suites, linked table
and byte-path tests, and all checksums in both diagnostic panels.
`aa34055e1` addresses speculative FP status. Also aligned the two
internal native profiling declarations with their exported definitions.
Clang targeting Windows rejected the earlier declarations with
`-Werror` and accepted the corrected declarations for x86, x64 and
ARM64. This was a declaration check; MSVC CI is still needed.

Next: clean qualification and fresh matched timings, including a
second run without the baseline executable. Check the backend, actual
entry, separate library variants and remaining performance gaps.

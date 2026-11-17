# Verified scalar CFG loop lowering: C correctness milestone

**AI-authored implementation/tests; user-directed.** Baseline7ac22e00. Existing
bytecode remains the only Bender IR. This stage adds genuine structurally
selected source loops, not another exact benchmark-name/nine-word template.
No new performance trials or changes to frozen S5/weighted/comparative results.

## Implemented and scope

New `tools/native-scalar-loop.ben` (315lines) plans and lowers a bounded verified
single-header/single-latch loop with forward branches and scalar moves. It uses
original raw bytecode identity, PCs and the M1 type/effect verifier. A path-
sensitive must-definition scan derives number guard obligations for values read
before definite writes; joins intersect definitions, aliases read before writes.
No annotations/PGO evidence become unchecked facts and no new instruction IR is
created. Emission re-verifies the contract.

Execution supports finite scalar +,-,* (including guarded NUM aliases and
immediates), numeric comparisons, copies, number/bool/nil literals and forward
control flow. Inside-region raw uses require concrete verified scalar types.
Unread dynamic slots can remain boxed and untouched. One original taken
backedge polls exactly once; a conditional latch not taken does not poll.
Division/unsupported effects anywhere, captures/calls/heap operations, dynamic
raw uses, nonfinite constants and selected reachable noop are refused. Noop
remains generic because existing generic retirement instrumentation omits it;
this patch does not change that baseline convention.

New switch **BENDER_NATIVE_SCALAR_LOOP=1**, off by default. Compile-time switch0
and forced-entry decline are retained. The existing exact sum/weighted paths
have precedence. Parent executor integration is20lines of loading/planning/
header insertion plus an include; build/install and test-executors wiring added.
The original generic path at every original PC remains available.

## State and floating-point behavior

Each slot has initialized numeric/bool payload, scalar tag and actual dirty
state. Dirty state persists across native iterations and is set only on an
executed successful write. Every exit flushes actual dirty slots irrespective
of language liveness; untouched boxed roots survive zero-trip or skipped arms.
There are no raw heap pointers held only in unscanned native locals. Copies
snapshot payload/tag before aliased destination writes.

Arithmetic computes a separate double temporary and tests finiteness BEFORE
destination/tag/dirty modification, native tick or retirement. A nonfinite
result flushes only earlier completed writes and falls through to the original
generic PC in the SAME executor invocation, where the operation executes once.
Fallback to the header uses a private generic label, not a recursive resident
entry. Strict binary64/nontrapping FP/no FMA and FLT_EVAL_METHOD0 are explicit
conditions; this is not universal alternate-FP-environment support.

Interrupts flush current actual state and park at the original unretired jump;
normal jumps retire only after a successful poll. Source return/other outgoing
edges flush then hand the unchanged generic target its original instruction.
M1's first-pass dirty lists are never used as unconditional write recipes.

## Actual source coverage

| Source definition | Distinct structure | Header/latch | Guarded incoming slots |
|---|---|---:|---|
| branch-weighted | forward add/sub diamond |2/12|0,1,2,3|
| branch-extra | two loop-carried accumulators, different layout |3/15|0,1,2,3,4|
| branch-copy | arity3, retained MOVNEAR copies and mutable scale |3/14|0,1,2,3,4,5|
| branch-root | conditionally overwritten dynamic carry |3/12|0,1,4,5|

All four are ordinary source functions whose FULL flags/words match normal
callgraph descriptors. Successful region hooks are attributed to their exact
live FuncDef AND frame function, not generic executor entries. Normal
native_init publication/lazy attachment activates them: weighted1,extra1,
copy1,root2 successful entries in the source-caller witness; compilekill0 yields
zero for each. These are **four tested newly resident source definitions**, not
four new Tier-A ABI kernels or four separate recognizer implementations.

Ordinary no-auto-PGO AOT image emits4frame executors and0Tier-A kernels; output
parity passed. The image has the new regions; exact targeted execution is
separately hook-proven through that same normal pipeline in the C matrix.
AOT emission alone is not confused with whole-application native coverage.

## Verification

- Eligibility suite38/38; four source plan/guard sets independently inspected.
- Initial6mode matrix passed, then expanded final7mode matrix passed exit0:
  budget1, budget2, portable dispatch, NONNANBOX, nointerrupt, compilekill,
  qualified ASan+UBSan. Final directory:
  `/tmp/bender-scalar-loop-soE2JdFu/artifacts/native-scalar-loop-g1mR1x5C`.
- VM/generic/resident comparisons cover every source PC, budget1/2, all slots/
  PC/flags/frame offsets, numeric bits, forced decline, nonfinite inputs and
  carried state, zero-trip/nonwriting-arm heap sentinel, suspension+GC/resume,
  parked-slot overload exactly once and errorPC7.
- Debug tests cover breakpoint before attachment, after attachment, and parked
  latch mutation; hooks remain suppressed until debug state restored.
- Hand-authored exact source branch retirement trace; supplemental unit-only
  MOVFAR/self-copy, bool/nil copies/nil tests, conditional taken/not-taken
  backedge pollPC13 and exact retirement sequence. +1nil branches intentionally
  have equal structural targets; real divergent branching is tested in source,
  meaningful conditional backedge control in supplemental loop.
- Finite aliased add/sub/mul overflow units compare all state with generic and
  require failed arithmetic PC2 NOT be raw-retired before fallback.
- Full native suite exit0:154helper summaries,31,848/31,848assertions,0helper
  skips, examples compile-only. Log `/tmp/bender-scalar-loop-full.log`.
- Both experimental emit switches off golden gate passed492cases byte-identical
  against7ac22e00; log `/tmp/bender-scalar-loop-golden.log`, scratch
  `/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/callgraph-golden-Fuk1lQXh`.
- Independent strong read-only review approved production, integration and
  corrected supplemental units. Reviewers ran no builds or measurements.
  Sanitizers retain known custom-fiber-stack warning; no warning-clean claim.

A supplemental test initially joined bool/nil into dynamic before a raw copy;
planner correctly refused. The fixture was corrected to preserve concrete
structural predecessor types, NOT the verifier widened. The failed emission
root `native-scalar-loop-8codI75o` remains. Initial tests were hardened with
conservative immediate roots and exact retirement/debug/frontier units before
final matrix. No timed failure was retried; no timing experiment occurred.

## Machine code inspection, not performance claim

O3 ordinary AOT image and linked disassembly are retained at
`/tmp/bender-scalar-loop-soE2JdFu/scalar-image*`. The raw region visibly uses
hardware FMUL/FADD/FSUB with numeric state in registers across backedge polls;
per-operation finite tests and runtime state obligations still generate extra
instructions. No byte-count/throughput improvement is claimed from this
correctness run, and no instruction-path count was invented for varied control.

## Next

Implement small C/LLVM/direct-ARM64 static-linked prototypes from the SAME
verified bytecode contract with identical guards, FP, polls and flush ABI.
Backend output (LLVM SSA or machine registers) is not another Bender IR. A
separate fixed protocol must precede performance comparisons; no JIT, poll
weakening, hidden arithmetic changes, automatic rollout or push.

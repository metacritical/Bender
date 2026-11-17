# M1: verified types on existing bytecode, not another IR

**AI-authored implementation/tests; user-directed.** Phase1 source eligibility
checkpoint is7ece7333; M1 is the next bounded compiler-tool slice. This document
records correctness work, not a new performance experiment.

## Implemented

- `tools/bytecode-types.ben`: semantic contracts on ORIGINAL32-bit bytecode
  words/PCs. Supported scalar literals, copies, arithmetic/NUM aliases, numeric
  comparisons, branches and returns are decoded with exact operand bounds and
  symbolic/raw consistency. Division is described but explicitly refuses proof
  in this first slice; unknown operations are pessimistic diagnostics/refusal.
- `tools/bytecode-type-verify.ben`: conditional type/effect verification for
  one guarded entry, one latch/backedge and a forward DAG after cutting it.
  Complete raw edges/predecessors, side-entry/cycle rejection, absorbing boxed
  dynamic joins, aliases read before destination writes, backedge induction,
  original-PC exits and poll-state obligations. No optimistic infer lattice,
  name-based type trust or generic fixed-point optimization.
- `test/suite-bytecode-types.ben`: independently specified source weighted and
  nonweighted diamond/copy/alias/unreachable examples; forgery, guards, types,
  effects, dirty sets, exact words/flags, missing edges, resource limits, NUM
  cold behavior and bit-exact signed-zero identity.
- Existing weighted emitter now REQUIRES analyze+verify success for exactly
  header2/latch7 and Number guard obligations on slots0,1,2,3. Existing exact
  source shape gates remain; runtime guards/domain bounds, arithmetic, polls,
  first-iteration temp preservation and materialization C are unchanged.
  This can narrow eligibility; it introduces no new generic-loop coverage.
- Two new tool modules are installed dependencies. Verifier loads lazily only
  for a selected enabled candidate, resolving from the defining module path,
  to preserve disabled-emission behavior.

## Contract and trust boundary

`analyze(d, guards, opts)` returns a candidate annotated contract or refusal.
`verify(d, candidate, limits)` freshly reconstructs a canonical contract and
compares every field with bounded traversal; no stored `verified=true` is trusted.
Successful record uses original PCs and raw words, NOT a rewritten instruction
list, SSA graph, codegen AST or second serialized Bender representation.

Exact source identity snapshots full words/flags/arity/slots and scalar constant
IEEE byte strings (not numeric equality); environment/children/capture-sensitive
metadata remain refused. Candidate/source arrays are not retained as mutable
proof. PC/slot/constant and candidate traversal budgets fail closed.

Semantic types: boxed/dynamic top, number, bool, nil; unreachable is distinct.
Missing facts at joins are dynamic, not evidence for a number. Every source PC
has diagnostic type rows; outside the selected guarded region types stay
honestly dynamic. NUM spelling, annotations and PGO are not proofs. Number
operands discharge scalar arithmetic cold effects; otherwise methods can call,
throw, allocate/GC, move frames and mutate heap/captured state. All seven effect
flags are explicit. Return 'pure' is only value-semantic summary; it is NOT
permission to bypass VM frame teardown.

Guards in a contract are **obligations**, not executed tests. Only the audited
consumer's unchanged actual guards establish facts at runtime. Number is not
finite/range proof or local-register initialization; the existing bounded
weighted domain remains a separate lowering requirement.

Per-PC dirty sets describe the first acyclic pass plus a separate conservative
loop-carried may-dirty set. They are NOT unconditional writes and cannot justify
overwriting an untouched zero-trip heap root. Current emitter does not replace
its reviewed materialization using these fields. Ordinary liveness cannot
silently remove debugger/GC-observable parked-slot state.

## Observed gates

- Final focused suite: **387/387**, zero skipped; typed-opcode selection disabled
  run also **387/387**. This is not whole-program/all-types proof.
- Final source-residency six-mode matrix and actual AOT image parity: **exit0**,
  target resident hook1 on enabled paths,0 on compileoff. Includes budget1/2,
  portable dispatch, nointerrupt and qualified ASan+UBSan.
- Additional final generated descriptors with NONANBOX+portable runtime passed,
  with targeted source resident hook1 (fresh generated descriptors, existing
  identical nonnanbox runtime object reused; no runtime C source changed).
- Final native full suite passed:153helper summaries,31,810/31,810helper
  assertions,0helper skips; examples compile-only. Final golden off also passed
  492cases byte-identical against7ece7333; no Phase1 pass was substituted.
- Strong independent read-only review accepted semantic modules, bounded
  canonical verifier and exact-guard consumer integration. Reviewers executed
  no tests or measurements. Tool static indexing cannot fully analyze .ben;
  no universal static-green claim.

Evidence root `/tmp/bender-bytecode-types-3aV7VWSG`: final suites, source matrix,
exact source contract dump and retained earlier failed test/construction logs.
Full native log `/tmp/bender-typed-bytecode-full.log`; golden log
`/tmp/bender-typed-bytecode-golden.log` (both exit0).

## Failures retained and corrected before final gates

Early suite expectations used the former three-effect-field map; updated exact
seven-field expectations after API hardening. A negative-zero test originally
used compile-time `(- 0.0)`, which the existing generic constant handling can
normalize; the final fixture constructs runtime mutable negative zero and
explicitly checks its sign before testing constant identity. That compiler
issue is known separate debt, not fixed/hidden here. Parent consumer initially
had a missing delimiter and a lazy require relative to the caller; corrected
and verified through the real source path. Original logs remain.

## What this does not deliver yet

This M1 makes verified typing operationally required for one existing resident
emitter and independently analyzes nonweighted supported examples. It does NOT
make all current bytecode statically numeric or fully unboxed, extend executing
regions to arbitrary loops, remove dispatch from the interpreter, add pointer
arithmetic, or implement LLVM/direct ARM64 backends. Next slice is a separately
reviewed verifier-driven single natural loop with forward diamond/copies, using
this same bytecode contract, exact dirty-state handling and polling—not a new
IR or revival of frozen S5 pending-poll/fixpoint machinery. No performance
claims or reruns of frozen studies were made.

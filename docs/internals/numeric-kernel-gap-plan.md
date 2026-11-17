# Numeric hints and register-resident kernels

**AI-authored plan, revised after repository inspection.** The user directed the
agent to preserve the current instruction layout and four typed arithmetic
opcodes, then prioritize `:hint` → slot typing → useful native kernels with
verified hardware-register residency.

The standing execution plan is [numeric-kernel-implementation-plan.md](numeric-kernel-implementation-plan.md).
This document supersedes the earlier agent-generated version of this file;
that version contained unsupported measurements and incorrect architecture
claims. It is not a benchmark report.

## Architecture facts and corrections

- Bender already has a register-based bytecode VM. Its virtual registers are
  frame slots in memory, not a promise of physical CPU registers.
- Current instruction words are 32 bits. The opcode identity uses bits 0–6;
  bit 7 is a per-instruction debugger marker. A/B/C retain their current
  encodings. No field-width or debugger redesign is planned here.
- LuaJIT `ADDVV` means register/register operand shape, not statically proven
  numeric types. Its interpreter still handles type checks and metamethods.
  Its JIT performs trace specialization and physical register allocation.
- An expression with literal operands may be constant-folded; the quoted
  `local x = 2 + 3` example is not evidence of an actual ADDVV execution.
- Bender normally represents ordinary numeric values as doubles. That does
  not mean its typed FFI/native pipeline lacks integer-width contracts or
  boxed numeric objects. Consult the existing hint vocabulary and ABI rules.
- Clearing `BENDER_FOPTS_HINT` in `specials_def.c` clears a **destination-slot
  preference**, not a numeric type declaration. It is not evidence that type
  metadata is discarded. Checked hints already reach AOT inference through
  exact compiler-retained binding metadata and `callgraph-hints.ben`.
- Four agent-implemented opcodes (`addd`, `subd`, `muld`, `divd`) currently
  retain operand checks and the generic overload fallback. They do not by
  themselves eliminate unboxing, dispatch, memory traffic or interpreter
  checks, and are not an established performance improvement.
- Hardware residency must be checked in compiler output for a pinned target,
  flags and workload. C locals permit register allocation but do not guarantee
  it; spills and ABI boundaries remain possible.

## Existing machinery to reuse

Read [typed-unboxed-roadmap.md](typed-unboxed-roadmap.md),
[native-spec-s4.md](native-spec-s4.md), and
[aot-loop-codegen-feasibility.md](aot-loop-codegen-feasibility.md).
The repository already has checked Tier-A hint contracts, per-PC type flow,
guarded native executors, unboxed C temporaries and exact-PC exits. Adding a
second, unchecked declaration system would be a regression.

## Execution order

1. **Safety and compatibility audit.** Independently review the current typed
   opcode patch, including native consumers, optimizer behavior, generation
   stamps, debug dispatch and kill switches. Fix prerequisites before expanding
   emission. Preserve all four opcodes and unrelated work.
2. **Bounded hint-to-codegen slice.** Resolve hints through exact expanded
   binding identity. Preserve established AOT contract semantics. At interpreter
   sites, hint-guided typed opcodes must still guard wrong declarations and
   preserve overload/error behavior. Track writes and joins conservatively;
   do not reuse stale facts after mutation, capture or unknown calls.
3. **Regression gates.** Exercise all four operations, wrong hints and
   nonnumeric operands, destination aliasing, signed zero/NaN/infinity, both
   codegen kill switches and legacy compilation. Test hinted kernel generation
   and generic fallback, not merely assembler execution.
4. **Native residency evidence.** For an eligible numeric kernel, inspect the
   generated C and optimized machine code. Record which live values stay in
   hardware registers, actual spill sites, guard placement and materialization
   boundaries. Keep GC roots, polls, errors and exact resume PCs correct.
5. **Loop work, separately gated.** Only after the preceding slice is verified,
   consider a bounded loop with liveness-based state materialization at polls,
   unknown calls and exits. Do not simply remove the Tier-A loop veto or assume
   entry guards cover all later mutation.

## Acceptance and non-goals

Use focused tests and relevant native/non-native/build-mode gates, then record
commands, source identity, flags, outputs and limitations. The earlier turn's
reported 151-suite pass is historical evidence, not fresh verification of later
edits. The earlier rough SBCL/C++ timings, instruction-expansion estimates and
predictions of 2–3× or Rust parity are **not accepted evidence for this plan**.
No speedup is promised. S5's prior frozen wall-time NO-GO remains unchanged; no
retry, tuning or reinterpretation of that experiment is authorized here.

No opcode-width expansion, opcode removal, trace JIT, architecture-specific
assembly interpreter, or broad runtime redesign is part of this slice.

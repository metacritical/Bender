# Lessons from SBCL for C-based native generation

**AI-authored research/design; user-directed. No implementation or performance
trial in this investigation.** Measured baseline03a8fbb8 remains unchanged.

## Key distinction

Bender already has genuinely unboxed native scalar loops. Final machine code
keeps induction/accumulators/scale in FP registers across actual poll calls;
no steady-path boxed-frame store is required for every arithmetic instruction.
The next work is longer/wider proven native residency and fewer redundant
checks/boundaries, not introducing unboxing for the first time. Same-ABI LLVM
output was almost identical to C; changing emitter alone is not the answer.

## What SBCL does

1. Native compilation is part of ordinary interactive use: official manual says
   default EVAL invokes the native-code compiler. Installed SBCL2.6.10 confirms
   sb-ext:*evaluator-mode*=:COMPILE. COMPILE returns/installs a native function;
   COMPILE-FILE prepares FASL for later loading. This is not necessarily a
   hotness-triggered tracing/tiered JIT, and does not imply zero compile latency.
2. Type propagation and representation selection let known double values stay
   in FP registers/unboxed locations. Checked generic entries coexist with
   efficient compiled bodies. Our safety3 SBCL code checked boxed arguments
   at XEP entry, then used raw FP arithmetic, boxing returned doubles; root
   retained opaque-return semantics and boxed its conditional carry.
3. Local/block compilation can avoid general-call overhead and support more
   unboxed/non-descriptor arguments/results. SBCL manual explicitly describes
   this benefit. General late-bound public calls remain different and costlier.
4. Boundary design matters: boxing/GC metadata/debug state are required where
   observable, not necessarily after each scalar instruction. This is not a
   license to discard Bender's observable VM slots or GC roots.
5. Optimization and redefinition have a tradeoff. SBCL block-compiled local calls
   can keep calling an old definition after the global name is redefined. It
   does not magically provide arbitrary invalidation/deoptimization for free.
   Bender must preserve its own identity/epoch/debug/trace semantics.

SAFETY3 does not mean every declaration in every context is automatically
checked: the manual documents FTYPE-after-definition trust limitations. Our
transferable lesson is checked entry/bytecode proof, NOT treating user hints,
NUM spellings or PGO as verifier facts. SBCL's internal compiler IR is not an
instruction to introduce a separate Bender IR; our original-bytecode annotations
remain the only Bender typing/optimization contract.

## Observed Bender residual work

Our matched fullcall study found SBCL2.32–2.77x faster on four functions. Actual
Bender raw loops still test arithmetic results for finiteness after multiply,
add/sub and induction increment, and call the original poll on every taken
backedge. SBCL numeric backedges lacked explicit per-iteration polls. Bender
retains exact dirty/boxed-frame materialization on exits/interrupts and boxed
fiber function-call boundaries. These are observed work differences, NOT
isolated causal percentages of the measured gap.

Keeping all doubles in registers across one long loop already works. Native
user-function calls are a separate gap: existing linked paths can still build
boxed argument arrays and box/unwrap results, while generic calls preserve VM
frame/trace/profile/GC semantics. Improving those calls is useful for wider
programs, but only20calls surrounded2Miterations in this study; do not claim a
new unboxed leaf ABI alone will remove the entire measured loop gap.

## Recommended bounded next experiments

1. **Proof-driven check elimination first.** Add a recomputed original-PC-linked
   range/finite certificate for ONE arithmetic site, such as induction increment.
   Derive from actual bytecode and guarded entry ranges, including arbitrary
   resumed/header state. Keep checked lowering on refusal; retain all other
   finite checks and all polls. Number != finite, finite operands != finite
   result. Do not bake study N/scale/function names into a proof.
2. **Specialize representation/materialization, not visibility.** Use proved
   possible tags/definitely-written versus conditional writes to simplify flush
   dispatch. Preserve every existing observable slot and real conditionaldirty
   state across iterations; no language-liveness-only deletion/zero-trip root
   overwrite. Clang already removes much plumbing, so verify final machine
   improvement rather than assuming shorter C is faster.
3. **Typed private entry + checked public entry.** For one exact-identity,
   nonallocating eligible scalar leaf, let verified native callers pass raw
   doubles to a private C entry; public dynamic callers use boxed wrapper.
   Requires result/effect proof, call poll/frame/debug/profile identity and
   fallback contract. Allocating/callback/frame-moving calls still need proper
   materialization/root/reload. Add a distinct call-containing source witness;
   do not claim this is already measured by four call-free loop bodies.

An alternative to range proofs is implementing exact full IEEE nonfinite
arithmetic semantics in native lowering. That requires proof of NaN-box
canonicalization, tag/comparison/error behavior and portable NONNANBOX parity;
removing isfinite checks without such a contract is unsound. Narrow range proof
is the smaller first slice.

## What 'realtime' generation could mean

- **Interactive/first-use native availability:** possible design is external C
  compilation at definition/install/load or background warmup, cached then
  validated/published through existing native_init/identity machinery. It keeps
  C and can use interpreter fallback while a build is absent/refused.
- **Low-latency JIT:** direct generation/loading of code during execution is a
  different architecture, not authorized or implemented here. C compilation and
  dynamic-library load have nontrivial unpredictable latency.
- **Hard real-time deadline:** neither arbitrary SBCL compilation nor invoking
  Clang on first call provides a worst-case deadline guarantee. Precompile and
  warm/cache before entering a deadline-sensitive phase.

A safe on-demand C cache must key exact bytecode/constants/flags/arity,
compiler/runtime/generator versions, targetCPU and FP options; preserve code
lifetimes, atomic publication and definition/epoch invalidation; bound compiler
resources and trust the loaded artifacts. This deployment feature does not by
itself make a compiled loop faster. No JIT/executable-memory work follows from
this research request.

## Sources and evidence

- SBCL manual [Interpreter](https://www.sbcl.org/manual/index.html#Interpreter):
  EVAL defaults to native compilation; evaluator-mode alternatives.
- [Local Call](https://www.sbcl.org/manual/index.html#local-call) and
  [Block Compilation](https://www.sbcl.org/manual/index.html#block-compilation):
  efficient local entry conventions, unboxed arguments/results, redefinition cost.
- [Precise Type Checking](https://www.sbcl.org/manual/index.html#precise-type-checking)
  and [Implementation Limitations](https://www.sbcl.org/manual/index.html#implementation-limitations).
- Local installed SBCL COMPILE/evaluator-mode documentation inspected without
  invoking kernels. Official manual fetched read-only; no new compiler tests.
- Existing [matched SBCL study](scalar-sbcl-results.md), bytecode-type verifier,
  native-scalar-loop and native-spec source/machine evidence. No new timings.

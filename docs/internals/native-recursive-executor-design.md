# Generated recursive executors: Candidate B as a compiler feature

AI-authored design under user direction, 2026-12-05. Design only: this note precedes any compiler
change. Its prototype is the hand-written Candidate B (`src/core/native_fib_rec.c`, receipt
`build/julia-parity-resume/fib/native-recursion/`), which runs `fib(20)` in 55 µs. The interpreter
takes about 500 µs and Julia 24.5 µs.

## 1. Problem

No general generator compiles a self-recursive numeric function today:

- **Tier-a kernels** (`tools/callgraph-tier-a.ben`) already lower typed bytecode to C and already call
  other kernels directly (`sN = callee(args)`). But they replace the bytecode body with a C function that
  cannot yield a VM quantum. So loops are refused (`callgraph-native-lib.ben:104`), and a recursive
  kernel would be unpreemptible. Tier-a also refuses `lds` (`unhandled op lds`).
- **Frame executors** (`tools/callgraph-executors.ben`, `loop-executor*.ben`) keep real frames and the
  original PCs, and yield at polls. But each call goes through `bender_native_call_enter` with a real
  frame per call, which is the ~6 ns/call regime measured for Candidate A.
- **The auto-JIT** accepts only straight-line arithmetic leaves.

Candidate B shows the missing regime: native C recursion with the exact per-call poll, and frames
written only when control leaves the executor. Instructions retired per logical call: interpreter
388, B 42, Julia 16.4.

## 2. Scope of version 1 (pattern catalogue #4, generalized)

A definition is eligible when all of these hold:

1. **Signature.** Fixed arity, no vararg, struct or named arguments, no environment
   (`NEEDSENV`, `ldu`/`ldup`/`setu` absent), at most 16 slots.
2. **Calls.** Every call is `call`/`call1` whose callee slot was loaded by `lds` on every path to that
   PC, with exact argument count equal to the arity. No other call or tail call; a self tail call
   (`tcall`) is refused in v1.
3. **Operations.** Only numeric operations the VM performs without allocation or callbacks:
   - immediate and register `add`, `sub` and `mul`, and comparisons;
   - `ldi`/`ldt`/`ldf`/`ldn`, numeric `ldc`, `movn`/`movf`;
   - forward jumps and conditional jumps;
   - `ret`/`retn`.

   No backward jumps (loops stay with loop executors), no `div`/`mod` in v1, no container or string ops.
4. **Types.** Every operand slot at every use is proven number or bool (tier-a's lattice), using hints
   and the self-recursion fixpoint: return type = join of base-case returns and arithmetic on self
   results.
5. **Definite assignment.** At every call PC, each slot is either definitely written on all paths or
   definitely unwritten. A mixed state refuses in v1.

These pass: `fib`, tak, Ackermann (with `retn`/`nil`-free bodies), recursive power and sum helpers,
and the Benchmarks Game `fib`-style helpers. Mutual recursion, captures and allocation are out of
scope.

## 3. Generated code

For each eligible definition `f`, emit one C translation unit section:

- **`f_level(ctx, k, args..., q)`** returns `{double r; double q}` (Candidate B's ABI: result and
  quantum count in FP registers; NaN result = stopped). The body is tier-a's per-op lowering with
  slots as C locals, but every value is the VM's binary64 value: no int64 lowering, since
  materialized slots must be VM-exact. At each self-call site `j`, emit B's `NFR_CALL` sequence:
  1. depth compare against limits precomputed at entry (refusal, then growth);
  2. the exact `vm_poll_at` with the register count;
  3. a recursive call to `f_level`;
  4. on stop below, branch to the site's materializer.
- **Multi-argument sites.** Arguments are pushed (`push`, `push2`, `push3`) before
  `call dest callee`. The VM grows the stack at the first push, but refuses (overflow or maxstack) and
  polls at the call. So a capacity exit resumes at the site's first push PC (`:push-start` in the
  analysis plan) with nothing pushed, while a refusal or park stops at the call PC. In that case the
  materializer also writes the pending arguments at `[stackstart, stacktop)`, as the VM's poll hook
  observes them.
- **Per-site materializer `f_write_j(ctx, k, locals...)`.** Generated from the definite-assignment map
  at the site PC. For each slot it writes one of:
  - the boxed C local, by type (number via `bender_wrap_number`, bool via `bender_wrap_true`/`false`);
  - the self function box (`lds` slots);
  - nil (unwritten, non-root frames only).

  The root frame keeps unwritten slots untouched (B's rule, enforced by mutant m2). The header is
  written as in `nfr_write`. A FRESH writer (slot 0..arity-1 = args, rest nil) and per-site AFTER_RET
  writers are generated for proof builds only.
- **Entry `f_execute(f, d, pc)`** with B's entry refusals:
  - PC 0, `native_continuation`, force-deopt, profile table, breakpoint, trace, environment, tail-call
    flag, NV2;
  - `stack_overflowed`, pending arguments, GC due, FP mode, native headroom;
  - argument tags: numbers per the proven parameter types.
- **Adoption (native return into a real parent).** For each site `j`, emit a resume entry that
  continues `f` after site `j` with the returned value. It requires:
  - the parent frame to be `f`'s closure at `base + pc_j`, plain layout, no environment or flags;
  - the callee slots of every later site to still hold the self box;
  - every slot read after the site to be a number of the proven type.

  Otherwise the VM resumes at `pc_j + 1`. This generalizes B's slot-1 and slot-4 checks (mutant m3).

The runtime parts shared by every generated executor move from `native_fib_rec.c` into a new private
header, `src/core/native_rec_runtime.h`:

- headroom check, `nfr_count`, `nfr_sync_q` (out of line, FP-strict), `nfr_top`;
- the audit gate macro;
- stop and adoption bookkeeping.

The pinned `--native-fib-frame` path is then reimplemented as the generated executor for `fib`. It
must reproduce B's proof results, and its performance must stay within 5% of B before the pinned code
is deleted.

## 4. Floating-point exactness

B admits only naturals of at most 20, where every operation is exact and raises no flags. A general
executor computes on arbitrary doubles, so the compiler must not move FP operations across calls or
stops: a speculated `n - 2.0` before the first call would raise inexact earlier than the VM. Options,
measured in this order:

**Measured 2026-12-05.** B with `#pragma clang fp exceptions(strict)` on its recursion ran 57 µs against
57 µs (paired 1.000, ten blocks). The code does change: the compare becomes `fcmpe` instead of
`fcmp`, and the subtraction moves after the first call. Option 1 is therefore free on `fib`, and
generated executors use it.

Comparisons need one more rule: quiet (`fcmp`) and signaling (`fcmpe`) compares differ in FE_INVALID
on NaN. The generator must use the same flavor as the VM's handler for each compare opcode, explicitly
(`__builtin_isless` and friends for quiet, plain relational operators under the strict pragma for
signaling), and the input matrix must include NaN for every compare. The runtime binary at `ce14d2802` contains 1,063 `fcmp` and no `fcmpe`
(`otool -tV build/bender`), so VM compares are quiet: generated executors use
`__builtin_isless`/`isgreater`/`islessequal`/`isgreaterequal` and `==`/`!=` (quiet in IEEE).

1. `#pragma clang fp exceptions(strict)` on the level and resume functions. This is correct by
   construction. Cost to be measured on `fib`; reject this option if it costs more than 10%.
2. **Integer-exact admission.** Guard at entry that every argument is an integer with |x| ≤ 2^52, and
   admit only bodies whose arithmetic preserves exact integers under a proven bound (B's rule,
   generalized via tier-a's exponent bounds as in the auto-JIT encoder). Outside the guard, the VM
   runs.

## 5. Attachment and policy

- The descriptor is emitted with the definition's exact words, constants and shape. It attaches
  through the existing registry verifier (`native_registry.c`), so a redefinition or mismatch never
  enters.
- It is on by default under `--native` with `BENDER_NATIVE_EXECUTORS`. `BENDER_NATIVE_RECURSIVE=0`
  disables it for A/B timing.
- Precedence relative to existing tiers:
  - a tier-a kernel never exists for these definitions (tier-a refuses `lds`);
  - loop executors are disjoint (no backward jumps);
  - the S1-a inliner must skip them.

## 6. Proof obligations

Generalize `bench/micro/aot-parity/self-call/frame-proof.c` from `fib` to any generated executor.
`site_of`, the `fib`-specific slot assertions and the expected counts become per-function tables
emitted alongside the executor. Then:

- **Four modes per eligible function** (audit, sanitize, exits, exits-sanitize):
  - input vectors: each parameter type's edge values, naturals, negatives, ±0, non-integers, NaN,
    ±inf and wrong tags;
  - quantum budgets {0, 1, 2, 3, 63, 64, 65, 200};
  - all four rounding modes (refused at entry, so equal to the VM);
  - seeded PCs, stack overflow, forced GC seams, breakpoint, profile, the queued peer;
  - tampered ancestors (slot values and callee slot).
- **Mutants:** the five B mutants applied to the generator's output must each be caught in exits mode.
- **Corpus:** `fib`, tak, Ackermann (small inputs) and a two-site non-symmetric function (different
  constants per site, a bool slot live across a call).
- **Regression:** `make test`, the callgraph goldens (any emission diff reviewed as additive),
  the eight-row check rows and print SHA. The Benchmarks Game remains separate.
- **Review:** an independent strong-tier review of the generator and the shared runtime header.

## 7. Plan

1. Extract `native_rec_runtime.h` from B. Proof: byte-identical B code generation and the same proof
   results.
2. Write the eligibility analysis and definite-assignment map as a new tool module,
   `tools/native-recursive.ben`. Emit a diagnostic line per definition (`recursive-ok` or
   `recursive-skip <reason>`). No C yet; check the verdicts on the corpus.
3. Generate `fib`'s executor and prove it matches B (proof, timing within 5%).
4. Generalize the harness and add the corpus functions.
5. Make it the `--native` default, refresh the eight-row suite (including the published Fibonacci
   row) and record receipts. Expected: Fibonacci 0.546 ms → about 0.06 ms default, about 2.4× Julia.

Out of scope here:

- mutual recursion and calls to other compiled functions (the step after this one);
- self tail calls;
- loops inside recursive functions;
- per-call cost reduction beyond B (fewer checks per call, self-inlining).

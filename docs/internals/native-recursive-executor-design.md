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
  quantum count in FP registers; a NaN count = stopped, so any double, NaN included, is a valid result). The body is tier-a's per-op lowering with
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

## 8. Status (2026-12-05, AI-authored, uncommitted)

Implemented: `tools/native-recursive-emit.ben` (generator), `src/include/bender-native-rec.h`
(public helpers), `src/core/native_rec_admit.c` (entry admission plus the registry contract),
wiring in `tools/callgraph-native-lib.ben` behind `BENDER_NATIVE_RECURSIVE=1`.

- **Registry contract.** The registry admitted `LOAD_SELF` only for the array-scan contract, so the
  first generated descriptor never attached. Images now publish generated descriptors with
  `bender_native_rec_registry_add`; the runtime records them only after re-verifying the words
  itself (`nra_shape_ok`: v1 opcode list, forward jumps, `LOAD_SELF` only at PC 0, entry mask PC 0
  only, number constants for `ldc`, no capture mask, no shift contract) before `LOAD_SELF` passes.
- **Code quality against B.** Three generator issues found in the assembly and fixed: stop-path
  value arrays pulled a stack-protector check into every call; `(double)k` immediates were not
  folded under `exceptions(strict)` (`scvtf` per use); stop paths kept the argument and the quantum
  count live across calls (two extra callee-saved FP registers). Stops now pass scalars, sync the
  count inside the cold writer, pass no count on mode 0, and read stable parameters back from the
  child's written frame. The recursive level is now instruction-for-instruction B's. Remaining gap:
  `fib(20)` 58 µs against B's 55 (paired 1.05–1.06, ten blocks), about two instructions per logical
  call, attributed to the ~240 chain restarts per `fib(20)` (root reload, adoption kind checks,
  eager root stores).
- **Proof.** `frame-integrated.py --generated --sanitize` runs the integrated differential against
  the generated descriptor in exits and exits-sanitize modes: 1,268 cases, 1,829 resumes and 1,025
  parks compared as whole fibers each; `fib(20)` 113 entries, 21,778 pushes, 109 parks (58/51);
  16 registration refusals; queued peer. Proof counters come from `NRG_COUNT` (compiled out unless
  `NRG_PROOF_COUNTS`). The generated executor admits any number, so only rounding-mode and
  non-number refusals are asserted there.
- **Independent review (strong tier).** Two bugs, both reproduced and fixed: the maxstack refusal
  used one slot instead of the argument count (wrong for arity > 1), and arity 0 produced C that did
  not compile (now refused). Hardening applied: generated executors require 256 KiB of native
  headroom (`-O0` needs about 151 KB for 256 levels of a 16-slot body); moves of indefinite slots
  and non-finite pool constants are refused or made opaque; skipped definitions print their reason.
  Not changed: no headroom check on a thread stack the fiber does not map (inherited from B); the
  recorded-descriptor array is written without a lock (safe while `native_init` runs once, before
  threads); continuation statistics are not counted by native chains.
- **Measurement note.** An AOT image's first run collects auto-PGO data and every native tier is
  refused while `profile_table` is set. Differentials and timings must set `BENDER_NO_PROFILE=1`.

## 9. Extended plans: loops, arrays, shifts (Phase 3d, AI-authored)

Agent-implemented under user direction, 2026-12-07, for the `recursion_quicksort` row. Before this
change `qsort!` ran as a frame executor: every self-call and every inner scan loop entry went back
through the VM (1.14 ms against Julia 0.259 ms). The recursive analysis now accepts:

- **Backward jumps.** The analysis is a dataflow fixpoint (one pass, as before, when every jump is
  forward). A taken backward jump polls first (`vm_backedge_poll`); a trip stops at the jump PC with an
  interrupt, as the VM does.
- **Array parameters.** A parameter the body never reassigns, used as `(a i)` (`call1`/`calli` on it)
  or `(put a i x)` (`put`/`puti`), gets the kind `:arrN`. Every self-call must pass it through unchanged,
  so one array is invariant for the whole native chain (`NrgCtx.arr`); entry checks the tag.
  - A read is JOP_CALL_1's container path: the level's stacktop must be below maxstack (`kread`), the
    key an integer in `[0, count)` and the element a number, all checked before the op's poll; any
    failure stops before the op and the VM re-executes it (nil-free errors, growth, non-numbers).
  - A write is only the in-range overwrite with a number: no growth, no GC edge, no dispatch, and the
    GC check after JOP_PUT cannot fire inside a chain that does not allocate.
- **Immediate shifts** (`srim`, `slim`) under the VM's int32 guard, with the masked semantics of
  `util.h`; such descriptors carry shift contract 2, which `nra_shape_ok` now admits.
- **Indefinite slots.** A slot of `:mixed` kind at a stop is never read; a level keeps its boxed value
  (`w<i>`, the plan's `:shadow`) only to materialize it. The root frame stores eagerly, as before.
- **Exact int32 slots (`:i32`).** A refinement of `:num` with both an `int32_t` and the double kept.
  `ldi`, int32 `ldc`, shifts and add/sub of `:i32` operands produce it; an overflow stops before the op
  (the VM computes the double). It never holds -0.0 (round-to-nearest is admitted only). A numeric
  parameter is assumed `:i32` (checked at entry and at self-calls that cannot prove it) only when that
  makes more array indices or shift operands `:i32`; otherwise it stays `:num` and any number enters.
- **Integer quantum count** inside extended levels (`nrg_poll_i`): one-cycle decrements; the ABI
  between levels keeps the double count.

An extended plan claims its definition from the frame-executor selection on AArch64 (where the runtime
admits recursive executors); elsewhere the frame executor keeps it. Gate:
`make test-native-recursive-loops` (part of `test-executors`).

Measured (Apple M-series, median of 5 alternating runs, `BENDER_NO_PROFILE=1 BENDER_LANES=0
BENDER_ROOT_TURN_REUSE=1 BENDER_JIT=off`): `recursion_quicksort` interpreter 1.61 ms, master
`--native` 1.14 ms, this change 0.36 ms (Julia 0.259, C 0.250). The sort itself is about 0.26 ms
against 0.235 ms for the C port on this machine; the rest is `sortperf`'s fill loop (about 0.07 ms,
5,000 `math/rng-uniform` draws through a frame executor). Other perf.ben rows and the extended
benchmarks (whose generated native code is byte-identical) are unchanged within noise.

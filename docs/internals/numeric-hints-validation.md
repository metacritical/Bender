# Guarded numeric hints: implementation and validation

**AI-authored implementation and report.** The user requested that hints reach
kernel generation and that actual hardware register residency be verified,
without changing instruction width or removing the four arithmetic opcodes.
Baseline: `74c7ed762e566cb888d8a120fb0223a786e004ca` plus the preceding
agent's uncommitted opcode patch. This report does not claim a speedup.

## Implemented slice

`src/core/compile_numeric.c` is a small compiler-only module. Exact expanded
binding identity in `benderc_def` records `{child, hint}` independently of
analysis-only closure retention. Both objects are marked through the compiler
GC roots. After root optimization, the pass walks surviving child pointers,
not names, imported functions or structurally similar clones.

Eligibility is intentionally narrow: fixed positive required arity, explicit
`:params` with exactly one `:number` or `:double` per argument, no captured
environments/closure bitset/children, and a whole-body straight-line whitelist.
Loads, moves and arithmetic update per-slot **expectations**. These are not
runtime type proofs: even a wrongly annotated argument and an overloaded
arithmetic result are checked by every later guarded arithmetic instruction.
Branches, unknown calls and unsupported metadata refuse the entire body.

Only low opcode bits are rewritten; operands, PCs, source maps, symbol maps,
flags and poll/event boundaries remain unchanged. All subsequent compiler
inlining lowers aliases to their generic equivalents before optimization.
Therefore caller optimization sees the same input as the typed-off baseline;
no new generation field or bytecode format is introduced.

The process switch `BENDER_CODEGEN_TYPED_NUM=0`, compile-environment key
`:no-typed-num-codegen`, and existing legacy switches disable selection.
Ordinary unhinted code is unchanged. Integer-width/opaque ABI hints are not
reinterpreted as ordinary-number declarations.

## Prerequisite repairs to the earlier opcode patch

- Computed-goto table is now exactly 256 entries, with NUM at 85–88 and all
  remaining byte values mapping safely to the unknown/debug handler.
- The four VM handlers reuse generic `vm_binop`, including both type checks,
  overload call, commit, stack refresh and GC continuation.
- Typed LVN does not integer-fold or CSE operations that can invoke methods.
  Typed dead-result arithmetic is pinned so effects/errors are not discarded.
- Early selection in `cfuns.c` was removed; only the final pass selects aliases.
- Make, Meson and the bootstrap amalgamation manifest include the new module.
- Native processing canonicalizes local opcode names through
  `tools/bytecode-compat.ben`, but never modifies stored disassembly, descriptor
  words or exact-match keys. Inference/flow/emitters/inline/S4/loop/DCE retain
  their existing guards and refusal policies. The helper is installed.

## Concrete hardware residency evidence

Fixture: `test/fixtures/typed-num-kernel.ben`, three double parameters:

```bender
(/ (- (+ (* x y) z) y) z)
```

`./build/bender tools/callgraph.ben test/fixtures/typed-num-kernel.ben
--emit-native-lib <private-root>/native` reported one native kernel,
`ptypes 1 double double double` and `ret 1 double`. Generated C contains
scalar `double` parameters/temporaries, not boxed-frame stores between ops.

Apple clang 21.0.0, arm64, `-O3 -fwrapv -fno-math-errno
-fno-trapping-math`, with the emitter's `FP_CONTRACT OFF` pragma, emits:

```asm
_typed_num_kernel:
    fmul d0, d0, d1
    fadd d0, d0, d2
    fsub d0, d0, d1
    fdiv d0, d0, d2
    ret
```

No arithmetic-body loads, stores, calls, tag tests or stack spills are present.
This proves residency **for this leaf body on this target and flags only**.
Boundary wrappers still check/unbox arguments and box returns; their ABI,
telemetry and panic paths can spill. This reuses existing Tier-A codegen,
not a new register allocator or generalized loop-residency implementation.
An executable C harness linked to the generated code and runtime passed six
cases (finite/fractional, signed zero, division by zero, infinity, NaN and
large values): exact result bits except NaNs compared by classification.

Evidence root: `/tmp/bender-hint-residency-f7IaKrIo` (generated C, assembly,
C harness, command logs, result log and SHA-256 manifest). Temporary evidence
is not a durable replacement for the checked-in fixture and instructions.

## Verification so far

- Default `make -j1 test`: **exit 0**, 152 helper suite summaries,
  **31,410/31,410 helper assertions**, zero helper skips. Examples were
  compile-checked (`-k`), not executed. The standalone native-alias suite was
  present and passed 121 checks at that snapshot, but does not use helper
  summaries and is reported separately rather than added to this total.
- `test/suite-typed-num.ben`: **289/289**, default and native-enabled runtime;
  covers four selected operations, numeric result bits, wrong-hint errors,
  overloaded arbitrary results, asm/marshal, source-map/high-word preservation,
  opt0/1/2, kill switches, inlining, unsupported bodies and GC/pruned candidates.
- `suite-hinted-export.ben`: **81/81**; `suite-infer-union.ben`: **8/8**;
  `suite-pgo-seed.ben`: **19/19**. Qualified hint callgraph shell gate: exit0,
  `/tmp/bender-hint-identity-uO1Gnn5R`.
- `suite-native-arith-alias.ben`: **147** checks default, **144** S4-off.
  Alias/generic inference and emitted arithmetic agree, negative cases refuse,
  original descriptor words remain distinct, both operand guards remain, and
  division respects the S4b bit-4 gate.
- Isolated Make modular build (`BENDER_NO_AMALG=1 NATIVE_EXECUTORS=1`):
  build exit0; hint suite **289/289**, native-alias **147**. Source snapshot
  root `/tmp/bender-hint-modular-WqmkLUZO`. Meson source-list wiring was
  updated, but Meson/Ninja are not installed here, so no Meson build is claimed.
- Portable switch dispatch + `BENDER_NO_NANBOX`: hint suite **289/289**.
- ASan + fatal UBSan (`-O1`, `-mllvm -asan-stack=0`, leak detection disabled):
  hint suite **289/289**, exit0. ASan reports its known fiber-stack
  `__asan_handle_no_return` warning; this is qualified evidence, not a
  warning-clean or leak-check claim. Root:
  `/tmp/bender-hint-portability-Vgbaztvq`.
- Full executor shell matrix: exit0 at
  `/tmp/bender-hint-executors-128cfd2N/artifacts/native-executor-A53unBEW`.
  New C cases register and enter all four alias descriptors, check exact-word
  mutation rejection, both bad-operand guards and original fault PCs,
  overload-once with collection, breakpoint refusal and division switch.
- `make -j1 NATIVE_EXECUTORS=1 test-native-diff test-forced-quantum`:
  **exit0**. All nine fixture families passed the seven-case differential
  matrix (budgets1/2, portable, nointerrupt, default, disabled, ASan+UBSan),
  including the generation1 predicate variant. Evidence root:
  `/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/tmp.sTAHjSrHDk/native-diff-O2XjTgqS`.
  Forced-quantum one-shot replay passed seed17 for both tested definitions,
  twelve hits each, traces `3016c4882c6b1923` and `3bd74ddcf1a83cc3`.
- Tool golden comparison with typed selection disabled: final **492 cases
  byte-identical against HEAD**, exit0, retained root
  `/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/callgraph-golden-Tsfzxx6G`.
  The first run failed ten stdout comparisons because a helper `case` and an
  expanded pattern `and` consumed two additional gensym IDs. Nested `if`
  removed those extra expansions; no oracle normalization was added. Original
  failure is retained at
  `/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/callgraph-golden-cHRAsLy1`.
- Actual AOT image: `BENDER_TOOLS="$PWD" ./build/bender --aot
  test/fixtures/typed-num-kernel.ben --native --no-auto-pgo -o <private-output>`
  built and ran, stdout byte-identical to the interpreter (`3`), telemetry
  **one native wrapper call, zero arity/type guard failures**. An earlier
  invocation used the incorrect `BENDER_TOOLS=tools` root and failed linking
  `tools/build/libbender.a`; that log is retained, not called a code failure.
- Final `make -j1 NATIVE_EXECUTORS=1 test` after the last tool fix:
  **exit0**, 152 helper summaries, **31,416/31,416 helper assertions**, zero
  helper skips, plus the standalone alias suite's **147** checks. Examples
  compile-only. The six-helper-assertion difference from default is build-mode
  dependent, not an additional suite. `implementation-manifest.json` in the
  scalar evidence root records source/product SHA-256 values. After a final
  comment-only assembler correction the amalgamation, executable, archive and
  header were rebuilt; hint289, alias147 and allowlist69/73 checks reran green.
  The final manifest SHA-256 is
  `e2d595bad7ddcf969098d008bea66183cc9f2401f24c0555c83996b91b8192fc`.

## Limits and known inherited optimizer debt

These opcodes do not remove interpreter checks and no timing benefit has been
measured. They must never authorize unchecked native unboxing. The existing
S5 frozen wall-time NO-GO remains unchanged; no repeats were performed.

Direct `asm :o` preserves repeated typed-overload effects and negative-zero
multiplication in the new regressions. However, feeding an assembled function
through optimize2 source-level inlining canonicalizes arithmetic into the
existing generic optimizer, whose pre-existing arithmetic CSE/dead-store and
signed-zero limitations still apply. For example, a public assembly body
`(addd 2 0 1) (addd 3 0 1) (ret 3)` can become generic arithmetic during caller
inlining; that generic optimizer may collapse overloaded method calls. This
patch restores typed-on/off compiler parity, not universal optimizer safety
for arbitrary assembled nonnumeric code. A separate generic-optimizer repair
must define a generation/compatibility policy and effect-aware folding rules.

Next work is a separately reviewed loop-residency slice with liveness-based
materialization at observable exits, calls, polls and GC boundaries. The current
bounded hint pass intentionally refuses loops. No global residency, SBCL/Rust
parity, or whole-objective completion claim is made.

# Self-hosting plan

Status: **seed frozen** (`bootstrap-seed-v1`), subset compiler harness
passing. The compiler is still C; this note records the path to moving
it into Bender.

## 1. What the build already bootstraps

The build is already a two-stage pipeline, but it bootstraps the **core
library**, not the compiler:

```
src/core/*.c + src/boot/boot.c
        │  cc -DBENDER_BOOTSTRAP -O0
        ▼
   build/bender_boot          native host binary
        │                     C compiler + VM, no core image;
        │                     bender_core_env is built from C primitives
        │                     (bender_quick_asm) instead of an image
        │
        │  reads src/boot/boot.ben and runs it
        ▼
   build/c/bender.c           amalgam of src/core/*.c + marshalled image
        │  cc -O2
        ▼
   build/bender               native host binary
                              C compiler + VM + embedded core image
```

`bender_boot` is **not** a general CLI: its `main` is
`src/boot/boot.c`, which reads `src/boot/boot.ben` and prints the
amalgamation. Use `build/bender` to compile ordinary Bender files.

Bootstrapping the *core library* is what `boot.ben` does. Bootstrapping
the *compiler* is the subject of this note.

## 2. Where each stage lives

| pipeline stage | implementation | notes |
|---|---|---|
| read source → forms | `src/core/parse.c` (C) | exposed as `parser/*` |
| macroexpand | `src/boot/boot.ben` (`macex`, `macex1`) | **already Bender** |
| forms → bytecode | `compile.c`, `specials.c`, `emit.c` (C) | **the missing piece** |
| bytecode → funcdef | `asm.c` (C) | exposed as `(asm …)` / `(disasm …)` |
| execute | `vm.c`, `gc.c` (C) | stays C |

The minimal viable self-hosting target is therefore: **a Bender program
that takes expanded forms and emits assembly tuples, installed with
`(asm …)`.** It can keep the C reader and C assembler for now. The code
generator is the part that must move.

## 3. The ladder

| stage | produced by | gate |
|---|---|---|
| **S0** | C compiler (frozen seed) | `bootstrap/verify.sh` passes |
| **S1** | S0 compiles `experiments/selfhost/compiler.ben` (subset: literals, `if`, `do`, `let`, binary arithmetic) | differential harness agrees with the C compiler |
| **S2** | S1 compiles `compiler.ben` again | S2 runs and passes the same corpus |
| **S3** | S1 vs S2 | fixpoint: same behavior, ideally same `disasm` |
| **S4** | port `asm.c`, then `parse.c` | C shrinks to VM + GC + OS + FFI |

S4 is optional for the first milestone. Self-hosting the compiler does
not require self-hosting the runtime; the VM, GC, OS layer, and FFI
stay C.

## 4. Definition of done for S1

For a named corpus of forms:

- `(asm (compile-bender form))` and `(compile form)` return functions
  with identical observable behavior: same results, same errors, same
  arity;
- the corpus covers literals, `if`/`do`/`let`, binary arithmetic, and at
  least one closure;
- the differential harness fails loudly on any divergence.

The current harness (`experiments/selfhost/`) covers the first four and
19 cases. It does not yet cover calls or closures.

## 5. The harness

```sh
BENDER_NO_PROFILE=1 ./build/bender experiments/selfhost/run-tests.ben
```

Every case is compiled twice: by `compiler.ben` (asm tuples) and by the
C compiler (`(compile form)`). Both functions run, results are compared,
and any disagreement aborts.

`(compile …)` is the behavioral oracle. `(disasm …)` becomes the
structural oracle once the subset is large enough that behavior alone
is too weak.

## 6. Risks and non-goals

**Determinism.** Byte-identical stage1/stage2 requires deterministic
compilation: `gensym` counters, table iteration order, source maps.
Behavioral equivalence is the realistic first gate; byte-identity is a
later goal.

**Performance.** The Bender compiler will be slower than the C
compiler. Keep the C compiler as the development path until the Bender
one is fast enough to build the core library in reasonable time.

**Long tail.** The subset is easy. The hard parts are closures and
upvalues, varargs, destructuring, `try`, fibers, `quote`/quasiquote,
macro definitions, and source maps.

**AOT is not the path.** The AOT pipeline is a fail-closed numeric
kernel compiler; a compiler is table/string/symbol-heavy and will not
pass its gate. The Bender compiler will run as bytecode.

**ABI.** `bender_asm`/`bender_disasm` are `BENDER_API`. If/when `asm.c`
moves to Bender, keep the symbols as trampolines and keep the C
implementation behind an opt-in flag until the trampoline is proven.

## 7. Non-goals

- Rewriting the VM, GC, OS layer, or FFI in Bender.
- Replacing the C compiler before stage 3 fixpoint.
- Targeting LLVM or another backend as part of this effort; the
  self-hosting chain emits Bender bytecode.

# HANDOFF — self-hosting: seed frozen, subset compiler green

**Status:** paused 2026-11-01. Nothing is broken; the next session can
resume from `experiments/selfhost/` and `bootstrap/`.

**Milestone:** `bootstrap-seed-v1` → commit `6ebed424`, seed source
`884daa74`. `./bootstrap/verify.sh` passes; tree clean; `make` up to
date.

## What exists now

| path | what it is |
|---|---|
| `experiments/selfhost/compiler.ben` | Bender compiler: literals, `if`, `do`, `let`, binary `+ - *` → asm tuples |
| `experiments/selfhost/run-tests.ben` | differential harness: subset compiler vs the C `(compile form)` |
| `experiments/selfhost/README.md` | how to run and extend the harness |
| `bootstrap/README.md` | the stage-0 chain, what `bender_boot` is |
| `bootstrap/SEED_VERSION` | `884daa74` — the source commit the seed was built from |
| `bootstrap/seed.sha256` | reference checksums (host/toolchain-specific) |
| `bootstrap/build-seed.sh` | clean rebuild + checksums |
| `bootstrap/verify.sh` | version stamp + checksums + smoke test |
| `docs/internals/self-hosting.md` | S0–S4 ladder, definition of done, risks |

## Verify the state

```sh
cd /Users/pankajdoharey/Development/Projects/janet
./bootstrap/verify.sh
BENDER_NO_PROFILE=1 ./build/bender experiments/selfhost/run-tests.ben
```

Expected:

```
seed ok: 884daa74
...
19/19 cases agree
```

Generated assembly for `(if true 10 20)`:

```
@{:bytecode @[(ldt 0) (jmpno 0 :L0) (ldi 2 10) (movn 1 2)
              (jmp :L1) :L0 (ldi 3 20) (movn 1 3) :L1 (ret 1)]
  :constants @[] :slotcount 4}
```

## Lessons already paid for

- **`jmpno`, not `jmpif`, for the else branch.** `jmpif` jumps on
  truthy; the first version inverted every `if`.
- **Bender truthiness:** only `nil`/`false` are falsey. `(if 0 …)` is
  true. A compiler must not copy C semantics. The harness pins this.
- **Forward declarations:** Bender resolves globals at compile time;
  mutual recursion between `cg` and its helpers needs `(var cg nil)`
  before the helpers, then `(set cg (fn …))`.
- **`BENDER_NO_PROFILE=1`**, not `JANET_NO_PROFILE=1`, silences the
  profile-merge line.
- **Version stamp vs HEAD:** the binary embeds `BENDER_BUILD` at build
  time. After a commit that adds files, HEAD no longer matches the
  seed source; `bootstrap/SEED_VERSION` pins the source instead.
- **Stale stamp:** the build does not track `BENDER_BUILD` changes, so
  a non-clean build can report the previous commit. Always
  `make clean` before freezing/verifying a seed.

## Next rungs, in order

1. **S1 breadth — calls and `fn`/`defn`.** Extend `cg` with:
   - `fn`/`defn` → `clo` (closure creation), arity, environment table;
   - calls → `push` args, `call`;
   - upvalues (`ldu`/`stu`).
   Add a case to `run-tests.ben` per feature; the C compiler remains the
   oracle. This is the largest single rung.
2. **Structural oracle.** Once behavior alone is too weak, diff
   `(disasm …)` output of both compilers for the same form.
3. **S2 — self-compile.** Have `compiler.ben` compile `compiler.ben`;
   run the same corpus through stage 1 and stage 2.
4. **S3 — fixpoint.** Stage 1 and stage 2 must agree. Only then remove
   the C compiler from the default build; keep the seed.
5. **S4 — shrink C (parallel, optional).** Port `asm.c` to Bender
   (`bender_funcdef_raw` / `bender_make_funcdef` primitives, keep the
   `BENDER_API` symbols as trampolines). Then `parse.c`.

## Not on the critical path

- LLVM or another native backend. The self-hosting chain emits Bender
  bytecode; the existing AOT-to-C path covers numeric kernels.
- Rewriting the VM, GC, OS layer, or FFI. Those stay C.
- AOT-compiling the compiler. It is table/string/symbol-heavy and will
  not pass the fail-closed numeric gate.

## Housekeeping

The trinecraft repo still has four untracked items
(`implementation_plan.md`, `test/__pycache__/`, `tools/__pycache__/`,
`worlds-v1/`). Unrelated to this milestone; clean them before the next
repo-wide checkpoint.

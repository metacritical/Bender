# Bytecode increment 2: one-argument call superinstructions

**AI-authored.** An agent implemented this increment and wrote this note.
The project owner chose the scope from the earlier agent-generated audit
(`tmp/bytecode-quality-audit.md`, rank 1: callable-data access `(x :k)` /
`(x 3)` compiled as `ldc/ldi + push + call`) and set the requirements:
exact `push + call` semantics, new code in new modules, PGO evidence kept
correct, the legacy kill switch unchanged.

## The instructions

| Op | Format | Replaces | Example source |
|---|---|---|---|
| `callk A B C` | `JINT_SSC` (new): slot, slot, constant index 0..255 | `ldc T C; push T; call A B` | `(a :cur-fg)`, `(t "key")` |
| `calli A B C` | `JINT_SSU`: slot, slot, unsigned 0..255 | `ldi T C; push T; call A B` | `(p 9)` |
| `call1 A B C` | `JINT_SSS`: three slots | `push C; call A B` | `(row c)`, `(f x)` |

`A` is the destination, `B` the callee, `C` the argument. The opcodes are
appended after `JOP_MAKE_SCRATCH_TUPLE`, so every older opcode number and
marshalled image is unchanged. The `A` field is the destination exactly as
in `JOP_CALL`, so a callee's `ret`, a resumed signal (`stack[A] = in`) and
`bender_native_ret_pop` write the result into the same slot.

No tail forms: `ldi/ldc + push + tcall` and `push + tcall` together were
0.1% of the measured dispatches; tail calls keep `push + tcall`.

## Semantics (`src/core/vm_superops.h`)

Each op is exactly its legacy sequence without the write of the temp `T`:

1. The argument is materialized as the load would (`callk` keeps `ldc`'s
   "invalid constant" check).
2. `JOP_CALL`'s prologue: the native-stack overflow check and its single
   quantum poll. An interrupt re-executes the whole op; nothing has been
   pushed yet, so the argument is pushed once.
3. **Container fast path.** Callee TABLE, STRUCT, ARRAY, TUPLE, STRING or
   BUFFER, no pending argument (`stacktop == stackstart`) and room for the
   one push: `vm_profile_receiver` at this PC, commit, the callable-array
   in-range read, else `bender_in(callee, key)`; no GC check. This is
   `JOP_CALL`'s non-function branch with argc 1 (`bender_method_invoke`).
4. **Everything else** (functions, cfunctions, keywords, symbols, abstract
   types, nil, numbers, a pending argument, a push that would overflow):
   `bender_fiber_push(key)` and a jump into `JOP_CALL` right after its poll
   (`BENDER_VM_SUPEROP_CALL_ENTRY`). Frames, arity errors, method lookup,
   traces, `vm_profile_receiver`, `bender_profile_call`,
   `bender_profile_calledge` (at this PC) and the stack-overflow error are
   therefore the ordinary ones.

Observable differences, all inherent to removing instructions:

- PCs are renumbered (fewer instructions). Error PCs point at the
  superinstruction, which carries the `call`'s sourcemap entry, so source
  lines, columns and stack traces are unchanged. `debug/fbreak` at an
  explicit PC offset and single-instruction stepping see fewer PCs.
- While a fiber is suspended at the poll of a superinstruction, its
  argument is not yet on the fiber's argument stack (`push` already ran in
  the legacy sequence). Resuming gives the same result.
- The temp slot is never written, so a debugger never sees the key in it.

## Compiler (`src/core/superops.c`, hook in `benderc_call`)

A non-tail, non-specialized call with exactly one non-spliced argument
uses a superinstruction when the argument is:

- an integer constant that `ldi` would load and that fits 0..255: `calli`;
- any other constant except nil and booleans, at pool index <= 255: `callk`
  (the key is pooled where `ldc` pooled it, before the callee, so the pool
  order is unchanged);
- a local slot <= 255: `call1`.

Upvalues, `var` (ref) bindings, far slots, nil/boolean keys and integers
outside 0..255 keep the legacy sequence. `:optimize 2` inlining refuses a
callee whose shifted `callk` indices could leave 8 bits.

### Codegen generations and switches

- Default: generation **2** (FuncDef flag bits 29-30).
- `BENDER_CODEGEN_SUPEROPS=0`, or a truthy `:no-superop-codegen` in the
  compile environment: generation 1, byte-for-byte master's (increment 1)
  bytecode.
- `BENDER_CODEGEN_LEGACY=1` / `:legacy-codegen`: generation 0, unchanged.

Verified on 5,135 dumped definitions (ttfx sources and several tools):
branch with `BENDER_CODEGEN_SUPEROPS=0` equals master default and branch
with `BENDER_CODEGEN_LEGACY=1` equals master with the same switch, including
flags, slot counts, constants and sourcemaps.

Profile rows carry `:codegen 2`; generation-1 cached profiles are treated
as stale for their per-PC evidence (increment 1's machinery).

## Bytecode consumers

| Consumer | Change |
|---|---|
| `bender_instructions`, `bender_verify` | new `JINT_SSC` (slot, slot, constant < constants_length) |
| asm / disasm (`asm.c`) | mnemonics `callk`, `calli`, `call1`; `JINT_SSC` parse/decode |
| LVN, move optimization | read `B` (and `C` for `call1`), write `A`, side effects |
| unused-constant removal | marks and remaps `callk`'s constant |
| slot compaction | `JINT_SSC` like `JINT_SSU` |
| `bender_bytecode_inline_chunk` | shifts `callk`'s constant index |
| debugger stepping | unchanged (next PC, as for `JOP_CALL`) |
| `native_structure_matches` | allowlisted (exact words) |
| `bender_native_ret_pop` | accepts a superinstruction as the caller's call word |
| site profile (`BENDER_TTFX_SITE_PROFILE`) | counts them as calls |
| marshal | none (bytecode is verified on load) |

## Tools

- **Tier-B executors.** The call ladder moved verbatim from
  `tools/loop-executor.ben` into `tools/loop-executor-call.ben`
  (test-callgraph-golden byte-identical at that commit) and is shared by
  `call` and the superinstructions. For a superinstruction the argument is a
  C local; a pending argument or a push the VM would grow or refuse exits
  before any effect. The FFI-alias and native-continuation paths push it
  (and take it back on refusal), the container, core-predicate, S3-lite
  field-read and S1-a inline paths read it from the local.
  S3-lite field-read sites now include `(callk a t :kw)` at any PC; the S1-a
  region run lengths treat `callk`/`calli` like `ldc/ldi + push + call`.
- **S1-a inline** (`tools/native-inline.ben`): sites are `ldc r f` followed
  by `call`/`callk`/`calli`/`call1 r`; inside an inline body a
  superinstruction is the push of its argument plus the planned call.
- **Tier-A** (`tools/callgraph-superops.ben`): kernels are standalone C, so
  Tier-A translates an expanded copy of the definition (legacy sequence,
  one fresh temp slot, retargeted jumps, PC-keyed facts moved).
- `callgraph-walk` (call map, arity 1), `callgraph-dce`, `infer` (push then
  call at the same PC), the PGO field-read census and `mkimage`'s protected
  placeholder proof (`ldc P; call1 A P x`).

## Tests

- `test/suite-codegen-superops.ben` (in `make test`): differential over
  every callee type and key shape in generations 2, 1 and 0 (results, error
  values, every frame's name/line/column/tail flag and kind of faulting
  op), stack overflow, verifier/asm/marshal round trips, inlining,
  breakpoints, stepping, quantum interrupt points and the profiler's
  receiver and call-edge evidence at the superinstruction PC. Removing the
  poll or the receiver hook from the VM handler fails it.
- `test/native-superops.c` + `test/fixtures/native-superops.ben` in
  `test/suite-native-diff.sh` (`make NATIVE_EXECUTORS=1 test-executors`):
  native-vs-VM results, errors and interrupt PC traces under the whole
  build matrix; container superinstructions never leave the executor.
- `test/suite-codegen-inc1.ben` now pins superinstructions off (it checks
  increment 1 alone); `test/suite-codegen-pgo-stale.ben` expects generation 2.

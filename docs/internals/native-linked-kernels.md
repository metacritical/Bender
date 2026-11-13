# Linked imported-module Tier-A kernels

AI-authored design note and implementation (agent-implemented under the
user's Track A direction). It makes no speed claim.

## Problem

`tools/mkimage.ben` makes Tier-A kernels reachable by stripping the entry
file's `defn` and prepending `(def name <wrapper>)`. That only reaches call
sites compiled in the entry file. A module loaded through `import` was
compiled at build time, and every caller inside it, or in any other module,
baked the function value into its constant pool. For example,
`C/round-half-even` in ttfx `scene.ben` calls the bytecode closure. The
emitted kernel `round_half_even` was registered but recorded 0 calls
(tmp/codegen-diff-8a1d0d8c/REPORT.md §4.1).

## Mechanism

Rebinding names cannot reach baked constants. The definition itself has to
change, which is the same approach the FFI alias tier takes
(`bender_ffi_alias_install`).

1. `tools/callgraph.ben --emit-native-lib` writes `native-linked.jdn`. Each
   entry identifies the real module function. That function is the one
   registered through the real-import channel, not the one-thunk analysis
   copy. The entry records the function's name, compiled source string,
   fixed arity, exact bytecode words and a constants key. It is emitted only
   when that real function's bytecode and constants equal the analysed copy
   the kernel was compiled from.
2. For each entry, `native.c` gets a guarded wrapper `n_link_<id>_wrapper`
   and one installer, `native-link-install`.
   - If the argument count is right and every argument is a NUMBER, the
     wrapper calls the kernel.
   - For any other input it calls the preserved boxed original.
3. `tools/mkimage.ben` finds the unique function object across all loaded
   module environments (`module/cache`) that matches every manifest fact.
   It then prepends `(native-link-install '<function> <id>)`.
4. At image start, `bender_native_link_install` (src/core/bytecode.c)
   rewrites the definition in place into `push args; ldc wrapper; tcall`
   and sets `BENDER_FUNCDEF_FLAG_FFI_ALIAS`. As a result, JOP_CALL and loop
   executors call the wrapper directly. The original body's contents
   (bytecode, constants, sourcemap, bitsets) move into a new funcdef. A new
   function built from that funcdef becomes the wrapper's fallback, held
   per VM and GC-rooted. The rewritten definition keeps its name, source,
   exact arity bounds and first source line.

## Why bindings and captures stay correct

The install changes how the function object computes its result, not which
object any binding holds.

- **Module tables and importer aliases:** untouched, so module identity is
  unchanged.
- **Values captured before the install:** the same object. It now dispatches
  natively, with identical results.
- **A later redefinition or rebind of the name**, such as `(def L/f ...)` in
  the entry file or `set` on a `var` binding: the new value is used from
  then on, exactly as before. Callers that baked the old value keep calling
  the old object, as before.
- **Wrong argument count:** the call goes through the normal frame path and
  fails with the original's arity error, because the arity bounds are
  preserved.

`test/suite-native-linked.ben` checks each of these: a module-internal
caller, the import alias, a pre-captured value, a rebind, a guard-failing
input, and byte-identical stdout against the interpreter.

## Refused classes (stay boxed, reported as `native-link-skip`)

| Class | Why it cannot be made safe here |
|---|---|
| No real-channel registration (private `defn-`, functions reachable only through closures, entry-file kernels) | There is no module function object to identify. Entry-file kernels keep the existing rebind path. |
| Real bytecode/constants differ from the analysed copy | The kernel was compiled from a different body. |
| Parameters other than `:double`/`:number` | Integer widths wrap under `:wrap` and must be guarded to stay in range. Arrays and tuples alias, and they abort on out-of-bounds. Float32 rounds. A type tag alone cannot select exactly the inputs where the kernel equals the boxed body. |
| Returns other than `:double`/`:number`/`:nil` | Integer returns re-box through `bender_wrap_integer` (int32). |
| The kernel, or any kernel it calls, contains `abort`/`bender_panic*`/`printf`/`exit`, or calls extern C | A process abort or a differently worded panic is not the boxed function's catchable error. |
| Closures, vararg, struct or named args, nested definitions | No standalone boxed original can be preserved. |
| More than one matching function object, for example a module loaded under two paths | Ambiguous identity; mkimage refuses rather than guessing. |
| Names owned by the protected-leaf, dispatch or executor tiers | Those tiers keep their own fallback and installer contracts. |

## Remaining observable differences (documented, not refused)

- `disasm` and debugging introspection of a linked function show the shim.
  The original body runs only through the fallback. The same is true of FFI
  aliases.
- Fallback errors carry an extra C frame (`bender_call`) in stack traces.
  The error value itself is the original's.
- A linked shim marshalled into another VM (for example ev/thread) has no
  boxed original in that VM. A guard failure there panics with "boxed
  original not installed in this VM". That is the same contract that
  entry-file kernel wrappers have today, which panic on wrong types.
- Telemetry builds print `native-linked id=<id> name=<c-name> calls=<n>
  fallbacks=<m>` at exit. Kernels built with `BENDER_NATIVE_TELEMETRY=0`
  print nothing.

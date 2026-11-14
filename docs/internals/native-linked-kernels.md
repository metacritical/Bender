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
4. At image start, `bender_native_link_install` (src/core/native_link.c)
   rewrites the definition in place into `push args; ldc wrapper; tcall`
   and sets `BENDER_FUNCDEF_FLAG_FFI_ALIAS`. As a result, JOP_CALL and loop
   executors call the wrapper directly. The original body's contents
   (bytecode, constants, sourcemap, bitsets, symbol map) move into a new
   funcdef. A new function built from that funcdef becomes the wrapper's
   fallback. It is stored as the VM-owned leaf original keyed by the
   wrapper (`bender_native_leaf_install` / `bender_native_leaf_original`,
   the same storage the pure-fallback tier uses: rooted, and it travels with
   the heap in `vm_save`/`vm_load`). If that storage is refused (an isolated
   or strict heap), the rewrite is undone before returning. The rewritten
   definition keeps its name, source, exact arity bounds and first source
   line.
5. The prelude ends with `(native-link-install nil -1)`, which seals the
   installer for the rest of the process. No program code can run an
   install, so no definition is ever rewritten while one of its frames is
   live.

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
- Fallback errors carry an extra C frame in stack traces: the wrapper
  cfunction `native/native-link/<id>`. The error value itself is the
  original's.
- **Semantic restriction for other VMs.** A linked shim marshalled into
  another VM (a lane, or ev/thread) has no boxed original there, because the
  original lives in the main VM's leaf table. In such a VM a guard failure
  panics with "boxed original not installed in this VM" instead of running
  the boxed body. For a kernel whose `:number` parameters were inferred
  rather than declared, a non-number argument may be legal in the boxed body
  (for example under `<` or `=`), so a valid program can behave differently
  in a non-main VM. Entry-file kernel wrappers already have this contract;
  linking extends it to imported functions. Tracked to fix by shipping the
  original with the code cache, or by refusing linking for programs that
  spawn VMs.
- With profiling or tracing on, the FFI_ALIAS fast path is disabled and the
  shim body runs instead (push, constant load, tail call to the same wrapper).
  The profiler keys rows by definition, and the shim and the fallback share
  name, source and line, so a profiled fallback call is counted twice: once
  for the shim, once for the original.
- `debug/fbreak` on a linked function sets the breakpoint on the shim, and
  a line breakpoint can resolve to either the shim or the moved original.
- The image prelude seals the installer whenever the linked manifest is
  non-empty, even when every install was refused, so program code can never
  rewrite a live definition. The build log reports
  `mkimage: native link installer sealed`.
- Imported linking adds `-ffp-contract=off` to the AOT compile line, which
  also applies to user extern C sources compiled into the binary: they no
  longer get floating-point contraction either.
- Telemetry builds print `native-linked id=<id> name=<c-name> calls=<n>
  fallbacks=<m>` at exit. Kernels built with `BENDER_NATIVE_TELEMETRY=0`
  print nothing.

## Self-review of the in-place rewrite (AI-authored, source reading only)

Written before the first build, at the parent agent's request. Two fixes
came out of it and are in the follow-up commit: VM-owned original storage
with undo, and the installer seal. Everything else below is reasoning to
be checked by review and by the gated tests.

1. **GC and ownership.** The struct copy moves every `bender_malloc`'d
   array (`bytecode`, `constants`, `sourcemap`, `closure_bitset`,
   `symbolmap`; `defs` and `environments` are required to be empty) from the
   old definition `d` into the new funcdef `o`. `d` then receives freshly
   allocated arrays, so the GC finalizer (`gc.c` `BENDER_MEMORY_FUNCDEF`)
   frees each array exactly once. Shared GC objects (`name`, `source`,
   constant values) are traced from both defs, which is safe.
   `bender_gcalloc` never collects (`gc.c`), and the GC is not incremental,
   so no collection can observe the half-moved state. Other holders of
   pointers into the old arrays:
   - live frames' `pc`: none, by the seal (point 3);
   - Tier-B `native_code` / `native_verified`: cleared on `d`; `o` starts
     unattached and may attach a descriptor lazily;
   - lane code-cache entries and profile caches (keyed by the def):
     impossible, because the prelude runs before any call, profile row or
     lane start;
   - debugger breakpoints: none can exist before the prelude.

   The marshal `HASSYMBOLMAP` bit, which `bender_def_addflags` does not
   manage, is cleared on the shim explicitly.
2. **Threads and lanes.** Lanes and ev/thread are share-nothing VMs; they
   receive marshal-copies of functions, never the main VM's object
   (proc-lanes.md). The install runs once on the main VM, before any other
   VM exists, so it cannot race with another VM executing the old bytecode.
   A copied shim in another VM keeps the FFI_ALIAS flag and the wrapper
   constant. Proven inputs run natively there; a guard failure panics
   because that VM has no leaf original (see the differences above). The
   seal flag is a process-global `int` written once before any thread
   exists.
3. **Re-entrancy.** Previously, `native-link-install` stayed in the
   environment, so program code could have called it while the target was
   on a stack. The frame would then have resumed with a `pc` into the moved
   array against the shim's one-entry constant pool. Fixed: the prelude
   seals the installer after the last install, and the installer also
   refuses a wrapper that already owns an original. The prelude itself runs
   as the first forms of the main thunk, when no other frame exists.
4. **Image round-trip.** Marshalling a linked function after the install
   serializes the shim. Its flags word includes FFI_ALIAS, and its only
   constant is the wrapper cfunction, which marshals by registry name
   (`native/native-link/<id>`, registered by `native_init`). The boxed body
   is not part of the serialized shim:
   - unmarshalled in the same VM: full semantics (the original is found by
     wrapper key);
   - in another VM of the same binary: native results for proven inputs,
     panic on a guard failure;
   - in a binary without that `native_init`: unmarshal fails on the unknown
     cfunction.

   That is the same contract as FFI alias shims and entry-file kernel
   wrappers. AOT images themselves are marshalled at build time, before any
   install, so the shipped image always carries the full boxed body.
5. **FFI_ALIAS flag consumers.** There are exactly two:
   - the JOP_CALL fast path (`vm.c`);
   - `bender_native_alias_cfun` for loop executors (`vm.c`).

   Both require `constants_length == 1`, a CFUNCTION `constants[0]`,
   `arity == argc`, no trace flag and no active profiler, and they then
   call `constants[0]` with the caller's arguments. That is exactly the
   linked shim's meaning. With tracing or profiling on, the shim body runs:
   `push args; ldc; tcall` reaches the same wrapper. `FFI_ALIAS_DECL` (the
   compile-time marker in `compile.c`/`specials.c`) is a different bit; the
   install refuses definitions that carry either bit, so FFI-alias and
   linked shims never overlap. Tier-B structural descriptors compare flags
   and bytecode, so the shim never matches a descriptor, and continuation
   entry refuses it (no `native_code`).

Additional observable difference found: a debugger breakpoint on the
`defn`'s first line can resolve to the shim definition, whose
instructions all map to that line. The fast path never executes shim
bytecode, so such a breakpoint does not fire.

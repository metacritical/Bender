# Compiler module map (compile.c and specials.c)

AI-authored note for the agent-implemented split of the former 1,745-line
`src/core/compile.c` and 1,777-line `src/core/specials.c` (branch
agent/split-compiler-1f2e9f47, rebased onto master 80eb1acf). The user directed the
split under the AGENTS.md "Code organization" rule (aim for 500 lines or
fewer per file, 1,000 at most). It follows the method of the bytecode.c
split (`docs/internals/bytecode-module-map.md`). The code moved verbatim,
and the original code keeps its authorship and license header. No behavior,
bytecode, ABI or exported symbol changed.

| File | Lines | Contents |
|---|---:|---|
| `src/core/compile.c` | 486 | default fopts, compiler errors and lints, slot naming and allocation, scope push and pop, shadow checks, `benderc_resolve` (symbol resolution, upvalue capture) |
| `src/core/compile_call.c` | 463 | return and target slots, argument slot lists (`benderc_toslots[kv]`, `benderc_pushslots`, splices), `benderc_throwaway`, frontend inlining, `(string ...)` literal folding, `benderc_call` with the superinstruction hook (bytecode increment 2) |
| `src/core/compile_value.c` | 413 | the form compiler: data constructors (constant folding, FFI-alias tuple scratch, table and buffer constructors), `macroexpand1`, `benderc_value` |
| `src/core/compile_funcdef.c` | 226 | `bender_def_addflags`, `benderc_pop_funcdef` |
| `src/core/compile_api.c` | 319 | optimization level and the increment 1 legacy-codegen switch, compiler init/deinit, `benderc_optimize_funcdef` with analysis retention, `benderc_pin`, `bender_compile_lint`, `bender_compile`, the `compile` and `compile/escape-report` core library |
| `src/core/compile_selftail.c` | 253 | AI-authored (added after the split): self tail calls of a named fn with fixed plain-symbol parameters compile to parameter moves plus a backward `jmp` to the instruction after `ldself` (`benderc_selftail_begin`/`_try`); falls back to `tcall` for variadic, `&opt`, `&keys`, `&named`, destructured or spliced calls and once a closure has captured the frame. Suite: `test/suite-self-tail-jump.ben` |
| `src/core/specials.c` | 163 | jump-range checks, `quote`, `splice`, `quasiquote`, `unquote` |
| `src/core/specials_destructure.c` | 318 | `destructure` (tuples, arrays, structs, tables, `&` rest, `:keys`/`:or`) |
| `src/core/specials_def.c` | 511 | `set`, `var`, `def`: attribute tables, dohead destructuring, local naming, the var and def leaves, increment 1 def coalescing, the def analysis-retention sidecar (one cohesive family, just above the preferred size) |
| `src/core/specials_cond.c` | 221 | branch-condition lowering for `if` and `while`: the legacy `(= nil x)` matcher and the increment 1 classifier with its jump-opcode selection |
| `src/core/specials_ctlcond.c` | 499 | AI-authored (bytecode increment 3, added after the split): conditions compiled in control context, and the generation-3 switch (`docs/internals/bytecode-inc3-coalesce.md`) |
| `src/core/specials_ctlflow.c` | 221 | AI-authored (bytecode increment 3): generation-3 `if` (from its condition on) and `while`, which call into `specials_ctlcond.c` |
| `src/core/specials_control.c` | 452 | `if`, `do`, `upscope`, `benderc_addfuncdef`, `break`, `while` |
| `src/core/specials_fn.c` | 274 | `fn` |
| `src/core/specials_table.c` | 62 | the special-form table and `benderc_special` |
| `src/core/compile_internal.h` | 100 | private interface between these modules (see Linkage) |

Superinstruction planning stays in its own module, `src/core/superops.c`.
The increment 3 modules sit right after `specials_cond.c` in every build
list. In the boot.ben amalgamation list they share its line, so that
boot.ben's line numbers (and so the boot image's sourcemaps) do not move.
`macroexpand1` and `benderc_negate_cond` became `BENDERC_PRIVATE` for
them.

## Linkage

The helpers that the split modules share were `static` before the split:
the 13 special-form compilers (the table references them), `destructure`,
`defleaf`, `benderc_addfuncdef`, the two jump-range checks, the three
branch-condition entry points and `benderc_call`. `compile_internal.h`
declares them with `BENDERC_PRIVATE`, which works like `SQLITE_PRIVATE` in
SQLite's amalgamation. In the amalgamation (`BENDER_AMALG`, one translation
unit, which builds the shipped runtime) it expands to `static`. When the
core is compiled file by file (the bootstrap compiler, meson) it expands to
nothing, so the helpers get external linkage there. Every other helper stays
`static` in the module that uses it.

These are the only source edits:

- 22 definitions changed `static` to `BENDERC_PRIVATE` (the continuation
  lines of `destructure`'s parameter list keep their old indentation);
- the `BendercCondKind` enum moved verbatim from specials.c into
  `compile_internal.h`, because `while` reads it;
- the `bender_core_string` declaration moved with its only user into
  compile_call.c.

The bodies were not touched. Rejoining the modules in amalgamation order and
diffing them against the originals shows only these lines.

## Build lists

The modules are listed in the Makefile (`BENDER_CORE_SOURCES`, and the
header in `BENDER_LOCAL_HEADERS`), in `meson.build` and in the amalgamation
lists in `src/boot/boot.ben`. `build_win.bat` and `plan9.mk` glob
`src/core/*.c`. The pure-fallback runner and the C0 fixture source read
these lists or glob `src/core`, so they needed no change.

In the amalgamation each family's modules come directly after the
original, in the original's order: compile.c, compile_call.c,
compile_value.c, compile_funcdef.c, compile_api.c; then specials.c,
specials_destructure.c, specials_def.c, specials_cond.c,
specials_control.c, specials_fn.c, specials_table.c. The translation unit
therefore holds the same code in the same order. Because the shared helpers
are still `static` there, the compiler generates the same code. Measured on
arm64 macOS for both the plain and the `NATIVE_EXECUTORS=1` builds, every
text symbol, including `run_vm` and `bender_native_trampoline`, keeps its
address, and `__text` has the same size. The only instruction differences
are these:

- `__LINE__` immediates in `bender_assert` calls;
- `adrp`/`add` offsets into `__cstring`, which grows because `__FILE__`
  now differs per module;
- in two intermediate commits, two 24-byte linker-outlined stubs in ev.c
  error paths swap their numbering;
- four const-data symbols placed after `__cstring`
  (`bender_ffi_type_info`, `bender_growstack_segv` messages,
  `bender_slab_classes`) shift by 8 bytes, with the 22 `add` instructions
  that address them.

Keep this ordering when adding or renaming modules here. A layout shift
before `run_vm` can move whole-program timings
(`docs/internals/bytecode-module-map.md`).

## Observable differences

`bender_assert` failure messages report the new file names and line
numbers. Nothing else is observable: the compiler emits byte-identical
bytecode. The proof dumped canonical bytecode on master and on the branch:
words, flags, slots, arity, constants, sourcemaps and symbol maps of 12,234
functions from the ttfx port modules, the boot image (`root-env`) and
fly-compiled `tools/*.ben`, test suites and examples. The dumps are equal by
default, with `BENDER_CODEGEN_SUPEROPS=0` and with `BENDER_CODEGEN_LEGACY=1`.
The only difference is the `bender/build` string constant.

# tools/callgraph.ben module map

AI-authored note. The user asked for `tools/callgraph.ben` (a 6,228-line
single script at `6281c1ff`) to be split into cohesive modules with an
explicit shared-state module, keeping the CLI and every output byte-identical.
The split below is agent-implemented and was gated commit by commit with
`make test-callgraph-golden` (see *Verification*).

Line references in older internals notes (`callgraph.ben:NNNN`) point at the
single-script layout; use the table below to find the code today.

## Entry point and phase order

`tools/callgraph.ben` is the entry point and the phase driver. Its CLI is
unchanged:

    bender tools/callgraph.ben FILE [FILE...] [--emit-native DIR]
        [--emit-native-lib DIR] [--dce] [--externs FILE] [--profile FILE]
        [--int-policy wrap|promote]

It runs the phases in the order the single script ran them:

1. `parse-args` (cli) — options, `--externs` load, usage/`--int-policy` exits.
2. `load-retention-rows` (profile-identity), `analyze-all` (units), then the
   unanalyzed dynamic-require report.
3. `walk-program`, `print-graph`, `graph-fixpoint` (graph).
4. `load-profile-index`, `filter-profile-identities` (profile).
5. `run-inference`, `print-inference-summary` (inference).
6. `dce-gate` (dce), `shape-report` (profile).
7. `emit-native-all` (emit-native) when `--emit-native`.
8. `emit-native-lib` (native-lib) when `--emit-native-lib`.

## Modules

| Module | Lines | Owns |
|---|---:|---|
| `callgraph.ben` | 109 | entry point, phase driver, compile-order contract |
| `callgraph-state.ben` | 201 | every value shared between phases, as `var`s (see below) |
| `callgraph-cli.ben` | 49 | `parse-args` |
| `callgraph-ctypes.ben` | 196 | hint vocabulary and aliases, int/float families, kernel C type map, wrapper ABI sets, atom constants, C string literals, FP prologue |
| `callgraph-registry.ben` | 66 | `register-def`: dense pre-order ids, name buckets, two-channel site dedup |
| `callgraph-ffi-census.ben` | 234 | `extract-ffi-aliases`: fail-closed `ffi/defbind[-alias]` census |
| `callgraph-hints.ben` | 194 | `extract-intrinsics`, `extract-hints`, `check-hints` |
| `callgraph-walk.ben` | 310 | pass-2 bytecode walk: call resolution, call map, arity audit |
| `callgraph-profile-identity.ben` | 95 | early PGO retention parse, recorded-source matching, per-unit retention selection |
| `callgraph-units.ben` | 223 | unit loading: import pre-execution, real-import registration, `analyze-unit`, `analyze-all` |
| `callgraph-graph.ben` | 198 | contracts + walk + duplicate-channel unification, listing, fixpoint, `reachable-from` |
| `callgraph-profile.ben` | 302 | `profile-rows` validator, `profile-index`, identity filter, `BENDER_SHAPE_REPORT` |
| `callgraph-inference.ben` | 74 | `infer/analyze` glue and its report lines |
| `callgraph-superops.ben` | 116 | AI-authored (bytecode increment 2): legacy expansion of callk/calli/call1 for Tier-A (`with-expanded`) |
| `callgraph-tier-a-ops.ben` | 258 | Tier-A opcode tables, C names/types/numbers/slots, flat-struct helpers, `dead-key-ldc?` |
| `callgraph-tier-a-flow.ben` | 542 | `flow-check` and the operand/guard/call-shape/loop-bound analyses |
| `callgraph-tier-a-deopt.ben` | 56 | `deopt-finish`: the kernel deopt epilogue (store undo, `*nxta_dp`) for out-of-domain inputs (AI-authored) |
| `callgraph-tier-a.ben` | 1284 | `:kernel` intrinsic lowering and `emit-fn-c` |
| `callgraph-emit-native.ben` | 339 | `emit-native-all` (`--emit-native` sampling harness and oracle) |
| `callgraph-wrappers.ben` | 177 | pure-leaf certificate/wrapper, `wrapper-for` |
| `callgraph-dce.ben` | 291 | dce-reachable gate, `dce-dead-ids`, `dce-excluded.txt` |
| `callgraph-dispatch.ben` | 206 | Phase-4 dispatch and joint wrappers |
| `callgraph-ffi-alias.ben` | 376 | FFI alias C emission |
| `callgraph-executors.ben` | 231 | Tier-B glue around `tools/loop-executor.ben`: executor selection, continuation narrowing, registration/stat cfunctions, `native-executors.txt`, `native-continuations.txt`, work-profile template |
| `callgraph-linkage.ben` | 162 | linked imported-module kernels and the sealed installer |
| `callgraph-native-lib.ben` | 505 | `emit-native-lib`: Tier-A selection and dependency rounds, dispatch kernels, native.c assembly, `native_init`, manifests |
| `sa-cfa.ben` | 479 | AI-authored S1 diagnostics (Stage 1): flow-insensitive 0-CFA target sets over the unified graph, imported last by the driver (after native-lib) so load gensyms cannot shift golden output; prints only under `BENDER_SA_REPORT`. See `static-analysis-design.md` §4/§10. Stage 3 moves its import to the consumer phase. |

The modules still use `tools/infer.ben`, `tools/loop-executor.ben` and
`tools/native-pure-leaf.ben` as before. `tools/mkimage.ben` does not import
callgraph; it reads the files callgraph writes.

## Shared state

`callgraph-state.ben` declares every binding that one phase writes and a later
phase reads: CLI options, the definition registry and edge stream, per-unit
tables, the FFI census, call-site audit and the static call map, unit-loading
bookkeeping, the graph/fixpoint sets, `profile-index`, the inference results
(`res rts nnp pts tshapes taccs topened`), and the interned atom constants.
Modules import it with `:prefix ""`, so the moved code reads and `set`s the
same names. An imported `var` is a shared ref cell, so a `set` in any module
updates the single value. Anything used by only one phase is local to that
phase's function. `args` is assigned by `parse-args` at run time: `(dyn :args)`
must be read while the entry point's environment is current, because
`bender --aot` dofiles the tool in-process with its own `*args*`.

## Compile order is part of the output contract

The gensym counter is process-wide, and an analyzed program's gensym-named
locals appear in callgraph output (for example `extern 9 _0000nm$0`) and in
generated C. So callgraph's own code must consume the same number of gensyms
before each compile of user code: the `--externs` file, the analyzed units and
their imports, and the `--emit-native` oracle `eval`s. For this reason the
entry point imports each module at the phase boundary where that module's code
compiled in the single script. Analysis modules are imported after
`parse-args`. Whole-program modules are imported after `analyze-all`.
Native-library modules are imported after the `--emit-native` call. Importing
every module at the top changed `extern` lines in the golden gate. The
dynamic-require report stays a top-level form of the entry point for the same
reason.

Every `callgraph-*` module is imported `:fresh true`, with state first, so a
second in-process run starts from fresh state and recompiles, as the single
script did. The module cache outlives a `dofile`.

`emit-native-all` (the `--emit-native` test oracle only; production `--aot`
uses `--emit-native-lib`, which does no eval) evaluates kernel forms in
`(curenv)`, the entry point's environment. Only literal defs of the analyzed
unit are rebound before the eval, so a kernel that references another unit
global (a var, a computed def, or a helper that was not emitted) is resolved
in that environment. Compared with the single script: names that were
callgraph's own private helpers or top-level counters (`i`, `j`, `filtered`,
`reachable`, ...) are no longer there, so such a kernel now fails closed with
"oracle eval failed" instead of silently reading callgraph's binding; and the
driver's phase functions (`parse-args`, `run-inference`, ...) are new names
that could bind. Both cases only affect the oracle comparison, never emitted
production code.

## Verification

`test/callgraph-golden.sh` (`make test-callgraph-golden`,
`CALLGRAPH_GOLDEN_BASE=<rev>`) runs a baseline revision's tools and the
working-tree tools with the same `build/bender` in every mode. The modes are
plain listing, `--emit-native`, `--emit-native-lib` with and without
`BENDER_NATIVE_EXECUTORS=1`, `--dce`, `--externs`, `--int-policy`, recorded
and malformed profiles, executor thresholds, debug diagnostics, and two runs
in one process. The inputs are the `test/fixtures` programs. The gate
compares stdout, stderr, exit status and every emitted file. It normalizes
only two things: tool stack-frame locations and printed heap addresses. Use
`CALLGRAPH_GOLDEN_EXTRA` to add out-of-tree programs.

Behaviors preserved from the single script, not changed: `BENDER_CALL_DEBUG=1`
fails inside `emit-fn-c` on some inputs (an `(ins 2)` index past the end), and
the `unknown-edge` line prints a raw tuple.

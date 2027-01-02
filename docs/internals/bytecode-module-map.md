# Bytecode and native-descriptor module map

AI-authored note for the agent-implemented split of the former 3,066-line
`src/core/bytecode.c` (rebased onto master 025b55fd, merged as b02ec627). The split was done at the
user's direction (AGENTS.md "Code organization": aim for 500 lines or fewer
per file, 1,000 at most). The code moved verbatim: the only source edit is
that the five bitset helpers became `static inline` in the shared header.
No behavior, ABI or exported symbol changed. The original code keeps its
authorship and license header.

| File | Contents |
|---|---|
| `src/core/bytecode_capture.c` | Diagnostic classification of stable captured bindings. |
| `src/core/bytecode.c` | `bender_instructions` operand-format table, bootstrap counters, `bender_verify` (AI-authored verifier-safety checks added after the split: nested-def environments, reserved `sig` ids, arity/slot/named-arg bounds), `bender_verify_message`, `bender_funcdef_alloc`, `bender_thunk` |
| `src/core/bytecode_internal.h` | private optimizer interface: `BytecodeBB`, bitset helpers, prototypes of the (already extern) pass entry points |
| `src/core/bytecode_optimize.c` | `bender_bytecode_optimize[_for_analysis]` driver, basic-block construction, unused constant/closure removal, slot compaction |
| `src/core/bytecode_lvn.c` | local value numbering (one cohesive pass; above the preferred size, under the ceiling) |
| `src/core/bytecode_flow.c` | dead-code marking, noop removal with symbol-map rewrite, jump threading |
| `src/core/bytecode_movopt.c` | move optimization (unused-write removal); since bytecode increment 3 also the AI-authored kill set (mode 2) and the generation-3 driver |
| `src/core/bytecode_liveness.c` | AI-authored (bytecode increment 3, added after the split): kill-aware liveness for generation-3 dead-store removal and the debug symbol-map maintenance for removed stores (`docs/internals/bytecode-inc3-coalesce.md`) |
| `src/core/bytecode_inline.c` | `bender_bytecode_inline_chunk` |
| `src/core/bytecode_inventory.c` | bounded C0 inventory diagnostic `bender_bytecode_inventory` |
| `src/core/native_registry.c` | executor descriptors: exact structural match (`native_structure_matches`, the verifier opcode allowlist read by `test/native-executor-allowlist.py`), `bender_native_matches`, revalidation, registration, registry and buckets, lazy attach, epochs, stats |
| `src/core/native_predicates.c` | core-predicate recognition (`bender_native_register_predicates`, `bender_native_core_predicate`); AI-authored poll accounting added after the split: `bender_native_core_predicate_polled` (the executor fast path, charging the VM's exact polls) and `bender_native_core_predicate_vm_polls` (the per-predicate VM poll count derived at registration) |
| `src/core/native_link.c` | linkage installer `bender_native_link_install` |

The S1-a inline identity and poll machinery (`bender_native_inline_ok`,
`bender_native_poll_room`/`consume`) lives in `src/core/vm.c`, not here.

## Linkage

Every helper that was `static` stays `static` in the module that uses it:
the basic-block builders and the closure-analysis helper sit beside the
optimizer driver, which is their only caller. Cross-file calls go only to
functions that were already extern before the split; `bytecode_internal.h`
just declares them. The descriptor registry state is private to
`native_registry.c`, so no native internal header is needed.

## Build lists

Use `BENDER_CORE_SOURCES` in `Makefile` and `core_src` in `meson.build`
for the separately compiled units. Check the amalgamation list in
`src/boot/boot.ben` for inclusion order. The table describes responsibilities;
it does not prescribe link order. Files included by another C file must
not also be linked as independent units. See [code placement](code-layout.md)
for the observed sensitivity to changes in layout.

## Observable differences at the original split

`bender_assert` failure messages report the new file names and line
numbers. Nothing else is observable.

# Goose #12: local dead-capture audit

AI-authored diagnostic, counterexamples, and measurements. **NO-GO for
production lowering on the measured corpus.** Across 22 extended benchmark
sources, the probe found no unused environment descriptor and no stale
retention bit. It found both in targeted controls. This is a static opportunity
measurement; it does not establish dynamic frequency or a performance delta.

## What the compiler and VM already do

- `benderc_resolve` in `src/core/compile.c` records the parent slot and adds
  environment descriptors across intervening functions before final bytecode
  exists. A dropped symbol expression can therefore leave capture metadata
  even when it emits no read.
- `bender_bytecode_remove_unused_closures_for_analysis` in
  `src/core/bytecode_optimize.c` already removes definitions with no `clo`
  site, except for explicitly retained analysis definitions. It remaps child
  indices but does not recalculate the parent's capture bitset. Closure bits
  pin slots in the optimizer before final slot compaction.
- At each `JOP_CLOSURE`, `src/core/vm.c` creates a fresh function instance.
  Its descriptors either attach to the current frame (`-1`) or inherit an
  indexed shared environment. Both `ldu` and `setu` access that environment.
  `src/core/debug.c` also reads it: an upvalue symbol-map row uses its second
  field as an environment index and can expose a value never read by bytecode.
- `bender_env_detach` in `src/core/fiber.c` allocates and copies the entire
  slot array, then nils entries whose bit is clear. A null bitset keeps the
  entire array. Dropping a bit alone does not shrink that allocation. An
  attached environment keeps its owner fiber alive; detached values remain
  GC roots. `marshal` also uses the mask when materializing a copy of some
  attached environments. Capture removal can therefore change what a weak
  table observes or what a closure serializes, even with identical return
  values.

## Read-only probe

[`tools/local-capture-audit.c`](../../tools/local-capture-audit.c) runs on
a closed, finalized source definition and follows only its lexical child
definitions. It counts each capture descriptor once per definition occurrence
and each `clo` instruction separately. It takes the union of reads, writes, and
debugger rows, resolves their owner slot through environment inheritance, and
propagates child demand to each forwarding descriptor. It scans all words
that survived the compiler; it performs no control-flow analysis.

An **unobserved edge** has no bytecode or debugger use, including uses through
descendants. A **debug-only edge** has debugger demand without executable
demand. An **orphan bit** is a set retention bit with neither kind of demand.
The probe separately counts orphan bits in frames a surviving child can
attach to; only those have a possible detached-storage retention effect in
this model. These are structural counts, not authority to erase edges or
references. For example, removing an unobserved edge can change the lifetime
of its owner fiber, and retaining debug rows preserves even debugger-only
values.

The probe uses real, readable compiler/runtime metadata. It is not a verifier
for arbitrary input. It declines open lexical roots, attached native
descriptors and FFI aliases, definitions without a `clo` site, invalid
environment indices, and limit violations. Its bounds are 32 lexical levels,
4,096 definition occurrences, 65,536 words, 65,536 symbol-map entries,
16,384 descriptors and 256 slots per function. A refusal publishes no partial
counts. There is no compiler hook, runtime write, whole-program S5/S6
analysis, or dependency on `tools/sa-*`.

## Census

[`test/local-capture-census.ben`](../../test/local-capture-census.ben) compiled
each complete source as one unit at the compiler's default optimization level,
without executing the benchmark thunks. Source checkout: `baa58271b`.
Prebuilt macOS arm64 CLI: `1.43.0-dev-9a02b1eee`, SHA-256
`d03c3e0a36397d27afd54bbf8fbf6f30edf6d1d876c19240b98e1f709c1d6661`.
Between that CLI revision and the source checkout, the only `src/` diff was in
`src/core/io.c`; no extended benchmark input changed.

| Static count | Original, 11 sources | Idiomatic, 11 sources | Total |
|---|---:|---:|---:|
| Definitions / bytecode words | 71 / 2,459 | 130 / 2,738 | 201 / 5,197 |
| Closure instructions | 60 | 119 | 179 |
| Environment descriptors with bytecode demand | 36 of 36 | 115 of 115 | 151 of 151 |
| Forwarded descriptors with bytecode demand | 0 | 28 | 28 |
| Executable reads / writes | 165 / 0 | 217 / 0 | 382 / 0 |
| Set capture-mask bits | 68 | 130 | 198 |
| Debug-only or unobserved descriptors | 0 | 0 | 0 |
| Debug-only or orphan mask bits | 0 | 0 | 0 |
| Refused source units | 0 | 0 | 0 |

Per workload, the descriptor and mask-bit counts were:

| Workload | Original descriptors / bits | Idiomatic descriptors / bits |
|---|---:|---:|
| binarytrees | 1 / 2 | 5 / 5 |
| merkletrees | 1 / 4 | 7 / 8 |
| nbody | 3 / 14 | 16 / 18 |
| spectral-norm | 4 / 4 | 16 / 12 |
| fannkuch-redux | 2 / 2 | 9 / 13 |
| nsieve | 1 / 1 | 3 / 4 |
| lru | 4 / 8 | 8 / 13 |
| coro-prime-sieve | 2 / 4 | 3 / 4 |
| json-serde | 8 / 12 | 18 / 22 |
| sha256 | 5 / 8 | 16 / 17 |
| opensimplex | 5 / 9 | 14 / 14 |

This covers this compilation route and these files, not startup libraries,
alternate optimization levels, dynamically loaded functions or native/AOT
rewrites. No runtime instruction or RSS A/B was run: there was no candidate
rewrite to compare. Reconsider with a real workload showing observed stale
retention or needless environment attachment. Any future lowering needs
independent review of indexing, debugger and marshal behavior, the owner
fiber and GC roots, shared writes, and compiler optimization ordering.

## Reproduce

From the repository root on macOS, with Apple Clang and the `bender` executable
and `bender.h` from the same build directory:

```sh
build=/private/tmp/bender-cluster2/build
scratch=$(mktemp -d "${TMPDIR%/}/local-capture-audit.XXXXXX")
clang -std=c99 -O2 -Wall -Wextra -Werror -bundle -undefined dynamic_lookup \
  -I "$build" tools/local-capture-audit.c -o "$scratch/audit.so"

export BENDER_NO_PROFILE=1
"$build/bender" test/suite-local-captures.ben </dev/null
BENDER_LOCAL_CAPTURE_AUDIT="$scratch/audit.so" \
  "$build/bender" test/suite-local-captures.ben </dev/null
BENDER_LOCAL_CAPTURE_AUDIT="$scratch/audit.so" \
  "$build/bender" test/local-capture-census.ben </dev/null
```

The ordinary suite passed **13/13** assertions. It covers identity, two
lexical levels, live roots across collection, write sharing, marshaling,
debugger visibility and redefinition. The probe suite passed **33/33** in
default, two-lane, legacy-codegen/zero-lane, and `BENDER_GC_VERIFY=1` invocations; it additionally
checks breakpoint decoding, write-only captures, a stale rooted bit, an
unused edge, fail-closed limits, and byte-identical marshaling before and
after inspection. The focused compile, asm, debug, fiber-capture, marsh and
hinted-export suites also passed using the prebuilt CLI.

`make test` already discovers the ordinary suite. If the integration owner
wants the specialized checks in the build, add an opt-in Make target to
compile the probe against the generated header and run the probe suite and
census. The probe does not belong in the compiler build, amalgamation, or
installed tools. No production rebuild or full suite was run for this audit.

# Binary-trees native executor refusal analysis

**AI-authored investigation, read-only apart from isolated scratch experiments.** Baseline: `35801dfe64a6b15d4025f451b1302d105b6d9ce7`; generated artifacts and scratch instrumentation under `/private/tmp/btree-native-analysis.c8hOke`. This is an admission/coverage analysis, not a performance measurement or an implementation proposal approved for shipping.

## Verdict

**The emitted `main` executor is published but cannot attach: its ordinary descriptor contains `JOP_SHIFT_LEFT` at PC 35, but has a zero `shift_boundary_contract`.** The registry requires that contract for every shift word, regardless of its region mask. The ordinary emitter accepts and emits shifts but initializes that descriptor field only for the separate opt-in boxed main-region implementation. The incompatibility is between emitter and admission contract; it is not an ambiguity, registry capacity, verifier failure, or bytecode size limit. A contract bit must not simply be asserted without proving its meaning for the generated body.

The two recursive functions receive no executors in this no-PGO build because their straight-line control flow has no backward branch, their `lds` (`JOP_LOAD_SELF`) is not accepted by ordinary eligibility, and the optional no-loop leaf tier requires profile call counts as well as eligibility. The allocation is a call to `array/new-filled`, **not** a `mkarr` instruction. Recursive calls are not by themselves a blanket opcode rejection: call instructions are admitted but execution may fall back to the VM, and native chaining is guarded and profile-selected.

**GO for a bounded generic design and correctness investigation; NO-GO for production enablement, changing a descriptor flag alone, or assuming this will close the 17× gap.** Explicitly exclude reopening the stopped Fannkuch PC20 continuation track.

## Reproduction and exact admission path

From `git archive HEAD` into the unique scratch root, ran `make -j4 NATIVE_EXECUTORS=1`, then `BENDER_NATIVE_EXECUTORS=1 build/bender --aot bench/benchmarksgame/binary-trees.ben --native --no-auto-pgo -o <root>/binary-trees`. The AOT log reports four definitions, the two recursive functions, and only `native-executor 3 main`; `native-executors.txt` contains `3 main`. Running the generated executable with argument 10 gives correct benchmark output and stderr:

```text
native_init: available 1 frame executors
native executor registration refused id=3
```

Generated `<root>/binary-trees-native/native.c:76–89,1557` contains 68 words, 17 slots, arity 0, min 0, max 2147483647, flags `0x60dc0000`, 10 constants and a two-word region mask. The initializer ends `...,1625030656,10,2}`: C zero-initializes the omitted `shift_boundary_contract` and capture pointer (`src/include/bender.h:1356–1365`). It has a shift at PC 35; generated code at lines 941–947 implements it with int32 guards and a masked count, and PC 35 is also an allowed entry bit. The input source spells `main [&]` at `bench/benchmarksgame/binary-trees.ben:36`, but the actual descriptor and live definition have no VARARG flag (`0x10000`, `src/include/bender.h:1281`); do not infer a vararg refusal from the source spelling.

Publication via `native_init` calls `bender_native_registry_add` and the availability message reflects the registry count, not attachment (`native.c:1703–1720`; `src/core/native_registry.c:343–376,388–400`). The generated explicit registration cfunction calls `bender_native_register`, logging the refusal on false (`tools/callgraph-executors.ben:437–450`); `bender_native_register` calls `bender_native_matches` (`src/core/native_registry.c:188–190,219–233`). Structural matching checks all words including those outside allowed entry regions, then admits shifts only with `shift_boundary_contract` (`src/core/native_registry.c:93–106,126–182`, especially 171–177). The separately emitted boxed-main contract is opt-in (`tools/native-main-select.ben:4–12`, `tools/native-main-region.ben:6,13–18,67–86`); ordinary emission does not set it (`tools/loop-executor.ben:445–453,981–986`), despite admitting/emitting `sl` (`tools/loop-executor.ben:130,175–180,934–952`).

The lazy registry's unique-match/ambiguity logic is a different path (`src/core/native_registry.c:425–450,472–489`), not the explicit refusal. This one-descriptor image is far below the 4096 registry cap (`src/core/native_registry.c:248–253`). A scratch-only diagnostic in the archived copy of `bender_native_matches` printed live and descriptor scalar fields equal, environments 1, nested defs 0, named args 0, mask words 2, word `memcmp` 0, `bender_verify` 0, and shift contract 0. A separate scratch decoder found all 68 opcodes in the registry switch, with the sole contract-gated instruction `JOP_SHIFT_LEFT` at PC 35. Thus the observed failing structural check is precisely the shift contract, not an unrecognized opcode or verifier mismatch. These scratch changes were not made in the repository.

## Why the recursive work is not emitted

Static scratch disassembly, obtained with `build/bender tools/bender-codegen/disasm.ben bench/benchmarksgame/binary-trees.ben`, shows:

* `bottom-up-tree`: 19 instructions; PC 0 `lds`, then equality/conditional, `array/new-filled` via `ldc` plus `call` or `tcall`, two recursive `call1`, and two `puti`. No backward jump.
* `item-check`: 13 instructions; PC 0 `lds`, three possible container `calli`, two recursive `call1`, arithmetic and returns. No backward jump.

`lds` is absent from ordinary allowed-op sets (`tools/loop-executor.ben:132–156,175–188`), and the registry allowlist also omits `JOP_LOAD_SELF` (`src/core/native_registry.c:126–182`). Loop eligibility requires both base eligibility and a backward branch (`tools/loop-executor.ben:182–195`). The alternative straight-line route still requires base eligibility, an entry region, and enough profiled calls (`tools/loop-executor.ben:197–201,285–299`; `tools/callgraph-executors.ben:110–123,130–153`): with no profile the count is zero and the default threshold is infinity. Removing only `lds`'s restriction would not select them in this build.

The emitter already admits `mkarr` as a **VM boundary**, not a native allocation (`tools/loop-executor.ben:134–148`); `call`, fused calls, and pushes have guarded fast paths with VM fallback (`tools/loop-executor.ben:149–162`; `tools/loop-executor-call.ben:297–310`). The benchmark actually uses the C function `array/new-filled` (`bench/benchmarksgame/binary-trees.ben:19–25`), so implementing native `mkarr` alone would not make this allocation native. The AOT log also says `native-skip ... return type not proven` and `param type not in the ABI set` for the two functions; these are the distinct typed-kernel selection path, not proof that the frame-executor rejection is an array opcode or recursion ban.

## Scratch counts, scope, and limitations

The diagnostic above dynamically confirms the admission failure; the opcode scan is static. As a cheap dispatch-mix estimate, scratch arithmetic weights the actual static disassembly by perfect-tree paths for N=10. From the benchmark output and source, there are 1,362 tree roots, 135,854 nodes, 67,246 interior nodes and 68,608 leaves. Assuming each of the two functions runs once per node, their **predicted**, not instrumented, opcode retirements are:

| Function | Total | Notable predicted opcode counts |
|---|---:|---|
| bottom-up-tree | 1,490,308 | `lds`, `eqim`, `jmpno`, `ldi`, `ldn`, `push2`, `ldc`: 135,854 each; `call1` and `puti`: 134,492 each; allocation `tcall`: 68,608 and `call`: 67,246 |
| item-check | 1,082,746 | `calli`: 270,346; `lds`, `jmpno`, `ldi`, `ret`: 135,854 each; `call1` and `add`: 134,492 each |

These estimates exclude main, runtime/library execution, error paths and dynamic instrumentation effects; they are not a whole-program profile. Earlier measured N=16 totals were 285,370,985 interpreted dispatches and 29,971,806 interpreted calls, with zero native entries (`docs/internals/binary-trees-ceiling-attribution.md:43–45`). Existing allocation attribution and the rejected coallocation candidate do not prove a native speedup.

## Generic design track and safety gates

1. **Unify shift eligibility and contract.** Either reject unsupported ordinary shift descriptors at selection time, boundary them under a proven contract, or design and verify an explicit ordinary-shift contract. Review all allowed shift variants, int32 domain, masked counts, signed shifts, exits, interrupt PCs and re-entry. The existing boxed-main contract is not automatically valid for ordinary emitted code. Add admission-negative and differential positive tests; measure entries and exits, not just successful registration.
2. **Investigate generic recursive frame-executor eligibility.** Add a proven `LOAD_SELF` implementation that reads the *current function object* from the active frame, not a cached definition (`src/core/vm.c:2856–2858`); preserve closure identity and environments. Admit eligible hot straight-line recursive functions under an explicit measured policy. First permit correct VM boundaries; consider guarded native-to-native calls only after live callee identity, arity, stack limits, frame initialization, current epoch and GC proofs. Existing call chaining commits the caller PC and constructs a frame only on its guarded path (`tools/loop-executor-call.ben:297–307`). Recursion alone must never bypass VM stack overflow, errors, debugging or tracing.
3. **Treat allocation as a separate generic contract.** With VM allocation boundaries first, correctness precedes native allocation optimization. If later adding native array constructors or C-function specialization, root all live values before GC, commit PC/argument/result state in VM order, reload fiber/frame pointers after anything that can move or resize state, preserve errors and barriers for array writes, and never replay an already committed allocation or mutation. The interpreter's array constructor consumes the argument stack, installs the result, then checks GC (`src/core/vm.c:3285–3298`). The benchmark's `array/new-filled` call needs its own generic supported call path, not an assumption that `mkarr` applies. Poll at the correct call/backedge/interrupt points and preserve fiber yields and resumptions, including post-effect PCs.
4. Differentially test GC stress, barrier/minor and major collection, deep recursion and stack overflow, closures sharing definitions, invalid types and arities, tracing, interrupts/fibers, fallback before versus after effects, and exact verifier/descriptor mismatches. Measure representative no-PGO and PGO coverage, dispatches, correctness and speed independently. Do not reuse or reopen the stopped Fannkuch PC20 continuation experiment.

## Pre-existing interpreter C shift issue

The AI-authored follow-up found that `src/core/vm.c`'s immediate and register
bitop macros apply raw C shifts (approximately lines 645–655 and 696–716).
Negative or too-large counts, and signed left shift of negative or overflowing
values, have undefined C behavior; signed right shift of negative values is
implementation-defined. This interpreter correctness issue is separate from
native admission and is not fixed by routing shifts to VM boundaries. It needs
a separately reviewed language-semantics and VM correction.

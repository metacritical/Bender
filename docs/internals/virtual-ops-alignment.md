# Virtual operations alignment: register VM, typed opcodes, and residency

AI-authored read-only assessment. “Followed” means the mechanism exists; “partially followed” means a related property exists with important limits; “not followed” means the design choice is absent. Comparison target is the discussion's LuaJIT-style register VM / typed-opcode / native-residency model. No code, build, or tests were run for this note.

## 1. Bytecode format — partially followed

The VM uses fixed-width 32-bit instruction words, with opcode in the low byte and operand fields in the remaining bytes. `src/core/vm.c:59-79` documents the `CC | BB | AA | OP` and related formats and extracts A/B/C from 8-bit fields. The dispatch loop reads the opcode from the low byte (`src/core/vm.c:121-133`). `tools/bytecode-types.ben:104-126` independently decodes the original 32-bit word into operand formats, including signed 24-bit jump, 16-bit branch/immediate, 8-bit immediate and 3-byte register forms. `LDU` is an exception: the common register bytes do not hold its complete capture operands, so it consumes a subsequent word; see `tools/bytecode-types.ben:119-126` and `src/core/bytecode.c`'s `JINT_SES` format table at lines 79, 241-246. The decoder checks raw word versus symbolic bytecode agreement (`bytecode-types.ben:127-130`).

`tools/bytecode-compat.ben:1-10` canonicalizes `addd/subd/muld/divd` only for analysis; it explicitly preserves stored disassembly and raw words. So the format is compact and fixed-word, but not identical to LuaJIT's encoding. Operand widths are currently 8 bits, not 7.

## 2. Register-based rather than stack-based — followed

`src/core/vm.c:59-70` calls the fields “Virtual registers”; A/B/C select slots directly. The bytecode format table identifies three-register `JINT_SSS` instructions (`src/core/bytecode.c:39-46`), including `JOP_ADD` as `JINT_SSS` at line 40. The tooling decodes arithmetic uses as B/C and destination as A (`tools/bytecode-types.ben:131-143`). Thus operations have register-style explicit destinations and sources, e.g. `add dst a b`; the VM operand stack is not the bytecode's execution model.

## 3. Typed opcode variants — partially followed; not LuaJIT-style numeric typing

There are operand-shape variants such as `addim/subim/mulim` (`src/core/bytecode.c:39-46`), and compatibility spellings `addd/subd/muld/divd` (`tools/bytecode-types.ben:42-43`). The latter are aliases, not proof of number-only semantics: `tools/bytecode-compat.ben:1-10` says the spelling is not numeric evidence, and `tools/bytecode-types.ben:25-26, 42-43` assigns these aliases the same generic arithmetic/dispatch semantics.

There are also VM opcodes named `JOP_ADD_NUM`, `JOP_SUBTRACT_NUM`, etc. (`src/core/bytecode.c:119-122`), but their execution handlers call the same `vm_binop` paths as generic opcodes (`src/core/vm.c:2754-2769`); the source comment says declarations guide selection but do not authorize unchecked unboxing (`vm.c:2757-2758`). Accordingly, the repository does contain numeric-named aliases, but not LuaJIT's `ADDVV/ADDVN/ADDNV` family with distinct statically specialized number-only arithmetic semantics. `addim` is immediate-shaped, not a “number + number” typed variant.

## 4. `:hint` to slot-type flow — partially followed for compiler specialization; absent from proof authority

`tools/infer.ben:288-330` reads function definitions' `:hint` parameter metadata and seeds inference parameter types; `tools/infer.ben:331-338` distinguishes PGO observations from fixed hint seeds. `tools/callgraph-inference.ben:10-20` describes the hybrid policy: hints are direct contracts, while unhinted types use call-site widening/fixpoint inference. This flow informs callgraph/native emission; it should not be described as a universal per-bytecode-slot type map.

The scalar-loop emitter does not simply trust a hint: `tools/native-scalar-loop.ben:134-185` uses MUST-definition, explicit type guards, and bytecode verifier contracts; its entry guards check `BENDER_NUMBER` before unboxing (`:385-395`). The numeric-loop emitter similarly checks its exact bytecode contract and emits runtime number guards (`tools/native-numeric-loop.ben:33-51, 75-89`). These are separate guarded-lowering mechanisms, not the new region verifier importing `:hint`.

The region verifier expressly excludes hints as facts: `tools/bytecode-types.ben:1-3` says its semantics contain no infer facts, profile hints, or representation facts. `tools/native-region-proof.ben:11-16, 27-44, 59-83` computes from descriptor identity, raw decode, CFG, explicit guards, and transfer. Therefore the requested proof tool follows the design boundary: guard obligations only, not `:hint`-derived facts.

## 5. Genuine FP-register residency across a backedge — partially followed

The Mandel residency experiment demonstrates actual loop-carried FP state in hardware FP registers across a poll, not merely a source-level claim. `docs/internals/mandel-residency-cohort/verification.md:28-37` describes linked assembly: arithmetic uses carried FP registers without reloading original `zi/zr/i` slots (`:30-32`); all semantic slots are stored to the VM frame before `bender_native_poll(1)` (`:33-34`); FP registers are permuted/preserved across the call and backedge (`:35`); and the continuing path republishes before environment validation and rereads captures (`:36`). The note explicitly calls this loop-carried FP-register residency with observation-seam stores, not zero memory traffic or eliminated poll/capture costs (`:37`).

This is an experimental, narrow native region, not a general property of interpreter execution. Mandatory frame publication before poll is part of the contract, not contrary evidence to residency between observation points.

## 6. What shrinking a “7-bit register field” would cost — premise mismatch; design remains open

The current format does not have a 7-bit slot operand. `src/core/vm.c:66-70` extracts A/B as `& 0xFF` and C as the high byte; `tools/bytecode-types.ben:115-126` decodes the same fields. A hypothetical reduction from 8 bits to 7 would shrink the direct field range from 0–255 (256 encodings) to 0–127 (128 encodings): slots 128–255 would be unaddressable in every affected slot operand unless an escape/extension encoding were introduced or register allocation constrained those operands below 128.

The impact is operand-format-specific. For `SSS` arithmetic, all three byte-sized fields encode slots; for `SSI`, A/B are slots while C is an immediate; branch/jump formats use other bytes for offsets. LDU's following word must be reviewed separately. A field-width change would require coordinated updates to encoder/assembler, decoder, VM operand extraction, verifier and raw-word identity, optimizer/rewriter, disassembler, tests, and compatibility/versioning. A constrained allocator could increase moves/spills or force a wider encoding; an escape format could grow bytecode and decoder complexity. No 7-bit format change is present in the inspected implementation, and precise migration cost needs a separate design/inventory.

## Summary

| Recommendation / property | Status | Evidence |
|---|---|---|
| Fixed-width compact instruction words | **Partially followed** | 32-bit words, 8-bit opcode/operands; LDU has an extra word. `vm.c:59-79`; `bytecode-types.ben:104-130`. |
| Register VM with explicit three-operand arithmetic | **Followed** | Virtual-register fields and `JINT_SSS` arithmetic. `vm.c:59-70`; `bytecode.c:39-46`; `bytecode-types.ben:131-143`. |
| LuaJIT-style type-specific numeric opcodes | **Not followed** as distinct semantics | Numeric aliases route through generic `vm_binop`; no `VV/VN/NV` typed family. `vm.c:2754-2769`; `bytecode-compat.ben:1-10`. |
| Hints guide optimized compilation | **Partially followed** | Inference consumes hint contracts; emitters still use runtime guards and bytecode verification. `infer.ben:288-338`; scalar/numeric emitters cited above. |
| Proof facts derive from validated code and guards, not hints | **Followed** | Explicitly stated and implemented by the region proof path. `bytecode-types.ben:1-3`; `native-region-proof.ben:11-16, 27-44`. |
| Hot values resident in FP registers across backedge | **Partially followed** | Demonstrated for Mandel residency cohort; mandatory frame stores before poll. `verification.md:28-37`. |
| 7-bit register field | **Open / not implemented** | Current fields are 8-bit; requires an encoding and compatibility proposal. `vm.c:66-70`. |

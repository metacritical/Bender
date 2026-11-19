# AOT region proof v0 implementation handoff

AI-authored handoff for the paused verifier implementation. The current `tools/native-region-proof.ben` is deliberately a fail-closed placeholder exporting `prove`; it always returns `{:refused :not-implemented ...}`. The paired `test/suite-native-region-proof.ben` contains one refusal assertion. This is not a partial verifier or a certificate producer.

## Work attempted

The delegated scope was a standalone, under-500-line V0 bytecode-region verifier plus tests for the 23-word Mandel witness, num-kernel's mandel-iter descriptor, unsupported loop invariants, IEEE constants, and destination/source aliasing. I explored using the existing bytecode semantics and implementing decoded CFG validation, finite/exact interval transfer, join/widening, theorem recognition, and certificate output. Those drafts were discarded and reset to the fail-closed placeholder at the parent agent's instruction; none should be treated as valid or sound implementation.

## What broke / unresolved boundary

`tools/bytecode-types.ben` provides a useful `identity` and `decode` pair (`identity` at lines 58-102; `decode` at 104-172). It checks exact raw-word/symbolic-instruction agreement, slot uses/defs, and successor bounds. However, `identity` explicitly requires zero environments (`bytecode-types.ben:85-90`), while the exact Mandel witness descriptor from `tools/native-mandel-region.ben:3-8` has one environment (`native-mandel-region.ben:18` checks this). Therefore direct reuse of `bytecode-types/identity` refuses the requested capture-bearing witness before analysis.

An attempted workaround that stripped the descriptor environment metadata and a storage flag before invoking the helper was rejected: it weakens the identity contract unless the verifier independently proves those fields irrelevant and still validates all environment indices/uses. That proof was not completed. The decoder also obtains instruction rows from `d :bytecode` and verifies them against `d :bytecode-words`; it therefore cannot safely be bypassed by inventing a second parser or silently normalizing a descriptor without preserving exact original identity. The next implementation should either extend the reusable decoder/identity contract in a reviewed way to allow bounded environment metadata while validating every LDU environment index, or provide a dedicated decoder wrapper whose checks are proven equivalent and preserve the raw/symbolic binding.

## Useful decoder/analysis entry points

- `tools/bytecode-types.ben:58-102` — `identity`: exact raw-vs-symbolic descriptor contract, constants, arity/flags/layout, but rejects any environment list.
- `tools/bytecode-types.ben:104-172` — `decode`: original-PC decoder for instruction formats, operands, uses/defs, successors, poll classification and raw/symbolic agreement.
- `tools/bytecode-compat.ben:6-10` — canonicalization for guarded `addd/subd/muld/divd` aliases; stored words remain unchanged.
- `tools/bytecode-range-verify.ben:30-78` — useful precedent for cutting a unique backedge into a forward DAG and checking edge dominance, but it handles a simpler unit-increment range theorem, not the requested sum-of-squares theorem.

## Prepared test descriptors / intended assertions

1. **Mandel witness:** the test builds `mandel-fn` at `test/native-mandel-region-proof.ben:3-12`; `tools/native-mandel-region.ben:3-8` contains the exact 23-word witness. Intended guards cover input coordinates, carried `zi/zr`, and integer iteration slot; expected certificate includes finite-bounded slots 2 and 3 and exact-i32 iteration slot 4 on the loop backedge.
2. **Num-kernel mandel-iter:** must be located and passed through exactly the same recognizer/rule. Test should assert either a certificate or an explicit structured refusal, based on actual bytecode preconditions—not function name.
3. **No-bound loop:** a small bytecode loop with no post-update bound must refuse specifically with `:unsupported-loop-invariant`.
4. **IEEE constants:** NaN, infinity, negative zero and positive zero must classify consistently; finite proof facts must not be assigned to NaN/Inf, and signed zeros should retain exact constant identity if the certificate binds constants.
5. **Aliasing:** a destination-equals-source arithmetic instruction must transfer operands read-before-write and must not yield unsound ranges or crash.

The stub test does not implement these cases and only checks fail-closed behavior. The verifier work remains for Sol after Capability 1c closes. No emitter integration, runtime code, builds, timings, or benchmarks are part of this handoff.
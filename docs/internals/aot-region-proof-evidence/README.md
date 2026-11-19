# Capability2b V0 conditional verifier evidence

AI-authored standalone verifier under user direction; **no emitter integration/runtime changes, benchmarks, timings, commits or pushes**. Review required before any lowering consumes these certificates. Host released by Terra before implementation/tests. Source hashes and test command in `manifest.json`; completed log `test.log`; scratch `/tmp/aot-region-proof-U3atfqA9`.

## Module boundaries and decisions

- `tools/native-region-proof.ben`130lines: guarded original-PC CFG analysis/certificate/replay and stable refusal interface.
- `tools/native-region-core.ben`100lines: original metadata/raw-word binding, LDU decoder, finite/exact/bool/nil/dynamic/unreachable lattice, read-before-write transfer and conservative rounding envelopes.
- `tools/native-region-loop.ben`99lines: generic post-update squared-norm and exact unit-counter induction recognition. No workload names, fixed PCs, fixed encoded witness or hand-generated kernel body.

`prove(descriptor,guards)` returns `{:ok true :certificate ...}` or `{:ok false :refused <keyword> :detail ...}`. Guard schema is `{pc,slot,predicate:ordered-range,lo,hi}`. These are **runtime-check obligations**, not trusted observations/hints or proof that current arguments satisfy them. PC0 guards apply only to arguments; nonzero-PC guards apply only immediately after a fresh LDU defining that destination, with no alternate predecessor bypass. Guard failure must retain the boxed read and fallback at the original unexecuted successor; LDU facts are invalidated on every read.

Mandel23-word actual source disassembly certifies backedge21→3 slots2/3 finite[-4,4], slot4 exact-i32[0,INT32MAX]. Initial values, original updates, norm relation, branch polarity, continuing-edge dominance and sole increment are checked mechanically. A shifted-PC/reallocated-real/imag/spare source variant certifies with the same rule, disproving fixed-PC/slot matching. The **actual** preexisting num-kernel definition is loaded from its source text up to driver boundary and passed to the same recognizer: deterministic refusal `:unsupported-loop-invariant` because pre-update escape does not satisfy V0 post-update dominance/update obligations. No second algorithm theorem or slot-renamed witness.

## Soundness boundary

Identity validates original words, decoded symbolic operands, finite/IEEE constant bit identities (including signed zero/NaN payload snapshot), arity/slots/known flags/defs/environment metadata. Non-LDU decoding delegates unchanged `bytecode-types/decode`; LDU validates original word bytes against all symbolic operands and environment index/slot/successor. It does not erase metadata to pass the old zero-environment identity gate.

The single backedge is cut into a forward DAG. Every original word/edge is validated, including unreachable instructions. Loop-written header facts are widened to dynamic except two independently checked induction facts; one forward join pass then verifies the backedge is closed. This is equivalent to an inductive post-fixed-point proof for this restricted DAG, **not optimistic fixed-point convergence capped after a few iterations**. No arbitrary/nested loops: fail `:unsupported-loop-invariant`. V0 additionally requires a straight-line initialization prefix/update block; conservative joins remain elsewhere. A future general worklist implementation may accept more CFGs, but is not implied by V0.

Squared-norm theorem checks last definitions of both square operands, distinct component versions/temps, sum and comparison dependencies, no intervening component/temp/sum writes, updated components before squares, ordered `>R` test with false continuing edge and true exit, edge dominance and only one backedge. R≥1. Radius is power-of-two ≥2sqrt(R). The explicit RN normal/zero-underflow/nonzero-subnormal derivation is in [ieee-norm-proof.md](ieee-norm-proof.md): monotonic RN gives rounded square≤R; the normal square's inverse relative-error bound and subnormal absolute-error bounds give |component|<2sqrt(R)≤radius. The certificate's `:fp-mode :strict-binary64-no-contraction` specifically requires RN/ties-to-even, FLT_EVAL_METHOD=0, gradual underflow and separate rounded operations/no FMA; it does not authorize other rounding modes. Finite body arithmetic is established separately from the assumed header radius using outward intervals; the continuing norm edge then tightens components and closure is checked. The counter theorem requires initialization exact0, unique exact +1, dominating `i<bound` true edge with freshly finite bound≤INT32MAX and distinct condition/counter slots; exact integer branch upper bound≤INT32MAX−1 makes increment exact.

General arithmetic uses all endpoint operations only to obtain a computed magnitude, then expands to at least twice that magnitude/min-normal; with |result|≤2^500 restriction, this encloses binary64 rounding in the certificate's required RN mode and avoids overflow. Broader historical wording about all modes is not an execution permission. Exact-i32 arithmetic is retained only for integer operands and resulting endpoints inside i32 (products there are exact binary64). No finite claim from mere number tags or NaN/Inf constants. Unknown comparisons that might dispatch user methods refuse. Calls/division/allocation/heap effects/unknown opcodes refuse via decoder; proof does not permit state across those effects. Output explicitly requires strict binary64/no contraction, original polls, all-slot materialization, original-PC fallback and fresh guards.

## IEEE review amendment

Luna's Q1 documentation gate is addressed by `ieee-norm-proof.md`, including the often-missed nonzero-subnormal rounded-square case. Test-only `native-region-norm-ieee.c` adds13 RN edge cases to the existing180 original-PC cases: exact encodings sqrtR*(1±2^-52), ±minimum subnormal, ±minimum normal, ±0, nonzero-y sums rounding exactly toR, largest x with square≤R and its escaping successor, and negative boundary symmetry. It asserts expected continuing-edge classification and certified radius for every continuing case. Evidence `ieee-boundary-test.log`, scratch `/tmp/region-norm-ieee-kWdW11mv`; reproducible runner `test/suite-native-region-ieee.sh`. **Verifier source hashes are unchanged**; no test case failed and no emitter/runtime code changed. The oracle explicitly checks RN/evaluation mode and gradual underflow rather than assuming those modes from a number tag.

## Tests and limitations

Green `BENDER_NO_PROFILE=1 ./build/bender test/suite-native-region-proof.ben`:

- Mandel certificate + replay and num-kernel/no-bound structured refusal.
- Same theorem with shifted original PCs and different carried-slot allocation.
- All23raw-word mutations; branch reversal; counter condition alias; component overwrite; missing/nonfinite capture guard; certificate tampering; mixed-class joins; overflow; NaN/Inf and signed-zero constant identity.
- Destination==source add reads original operand fact before write.
- Original poll edge21→3 retained as obligation.
- Independent original-PC concrete bytecode oracle over180finite coordinate/fractional-limit cases checks every claimed numeric edge interval/exact-int fact against executed values.

Concrete oracle tests are corroboration, not a substitute for the mathematical induction/rounding argument or independent code review. No emitter/runtime lowering was exercised; all-slot/interrupt/GC differential behavior belongs to later integration. Raw/metadata budget validation is bounded, but malformed user-supplied cyclic certificate comparison is not a hardened external serialization protocol—`verify` recomputes locally and canonical-compares normal immutable outputs. No native speedup claim. All execution work stopped at freeze for parent/Luna review and future2d host use.

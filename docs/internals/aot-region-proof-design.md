# Design: conservative decoded-bytecode region proofs

AI-authored design under user direction. This is a proposal, not an implementation or a claim of soundness already established. The original bytecode and raw encoded words remain the sole program representation. A proof certificate is derived afresh from the live descriptor and guards; it is never accepted as authority merely because it was serialized or supplied by an emitter. Unknown opcodes, unsupported CFG shapes, unsupported floating-point modes, and uncertain joins refuse to the existing generic executor.

## Goal and boundary

Build a reusable forward dataflow verifier for bounded scalar regions over decoded bytecode CFGs. It should be able to prove per-edge facts such as (a) a slot is a finite binary64 value in a closed interval `[lo, hi]`; (b) a slot is an exact integral value in `[imin, imax]` representable as int32; and (c) where useful, a slot is a boolean derived from an identified comparison. Keep numeric value facts separate from representation/residency and from effect/visibility obligations. Proofs may justify a selected lowering only; they do not themselves permit deleting polls, frame writes, retirement, error behavior, or capture reads.

Initial supported domain should be intentionally narrow: fixed-arity definitions with bounded PCs/slots, exact decode/raw-word agreement, known arithmetic/control/move/constant instructions, and no calls, tailcalls, allocation, collection access, writes to captured state, callbacks, or unknown effects in the certified subgraph. `bytecode-types.ben` already offers a useful decoder/identity baseline and conservative unsupported-op policy, but its ordinary `:number` fact is not a finiteness/range proof (`tools/bytecode-types.ben:1-3, 104-172`). Reuse original-PC facts rather than create an execution IR.

## V0 scope

The first implementation proves only one generic natural-loop pattern: a unique loop header controls entry/continuation with an ordered numeric comparison; the body computes a post-update ordered comparison over a sum of squares for the carried component slots; and the comparison's continuing edge is the sole backedge. It recognizes this shape from decoded CFG and operand dependencies, not workload names or fixed PCs, and mechanically checks branch polarity/dominance, no intervening writes, guarded finite input intervals, initialized carried values, exact arithmetic/update dependencies, operation order, and every poll/exit/materialization edge. Both the 23-word Mandel witness and `num-kernel` must be analyzed by the same recognizer and theorem; either can be refused if a precondition is unmet.

V0 does not prove arbitrary loops, multiple/nested backedges, arbitrary nonlinear recurrences, division/sqrt, calls or effects inside a region, mutable captured-value caching, generic escape/control-flow equivalence, or relaxed polling/materialization. It does not claim int32 facts unless exact integrality and range are separately proved. Unsupported cases return stable refusal reasons; no manually authored per-workload theorem or kernel body is accepted as a certificate. This is the concrete target for a first implementation; later proof families require separate designs.

## CFG and fixed-point procedure

1. Recompute descriptor identity from exact encoded words, decoded instruction operands, constants, arity/layout/flags and nested/environment metadata. Validate every instruction and every successor, including unreachable words and outside predecessors, before analyzing a selected region.
2. Build explicit nodes keyed by original PC and edge records `{from,to,kind,poll}`. Include conditional fallthrough and branch edges; classify the taken backward edge poll exactly as VM semantics require. Reject malformed targets and any unmodeled edge. A selected region has one declared entry (or explicit edge-specific entries) and no hidden entry from outside its certified boundary.
3. Seed facts only from checked runtime guards or language-defined literal facts. In particular, hints and profile observations are never guards. At joins, intersect facts: an interval join is the convex hull only if both incoming paths prove the same finite numeric class; otherwise drop the fact to dynamic. Exact-int proof survives only when both inputs remain integer/range-safe. Keep predecessor-specific edge facts so a comparison may refine only the branch it actually controls.
4. Iterate transfer functions to a monotone fixed point. Finite lattices: dynamic/unknown, nonfinite-possible number, finite interval, exact-int interval, bool, nil, unreachable. Bounded widen intervals on loop backedges to top unless a recognized induction proof or invariant scheme independently proves a stable bound. No optimistic convergence from an iteration cap; cap exhaustion is refusal.
5. Record both pre-state and post-state for each PC and each outgoing edge, plus effects and materialization/observation obligations. Before lowering, independently replay and canonical-compare the claimed certificate against a fresh verifier result and current descriptor identity.

## Fact transfer rules (v0)

- Guard: a tag test establishes numeric representation only. Ordered comparisons `x >= lo && x <= hi` establish finite `[lo,hi]` because NaN makes ordered comparisons false and infinities fail finite endpoints. Guard control-flow must dominate the region entry and remain unmodified through use. Range bounds must themselves be trusted exact finite constants/guard values.
- Move: copy the full semantic fact. Literal integer, scalar constant: decode exact value/bits and derive finite interval or exact int if valid. Unknown constant kind refuses.
- Add/subtract: only derive finite range if operand intervals imply finite exact-real bounds with a proved floating-rounding envelope and no overflow; strict binary64 and target evaluation mode must be known. Do not infer result finite merely because both operands are finite. Until a formally bounded rounding rule is implemented, permit only conservative cases with exact power-of-two/integer structure and checked overflow, otherwise drop to unknown/refuse.
- Multiply: finite product interval candidates from four endpoint products are insufficient around NaN, infinity, signed zero, overflow and rounding. Require finite operands and a result bound with rounding margin strictly inside max-finite, or refuse. If a mathematical bound only proves operands finite but not output finite, not enough.
- Compare: numeric comparison produces bool, and on the true/false edge refine the compared slots only if both are numeric finite and the comparison is ordered. NaN behavior must be modeled exactly; truthiness/nil branches refine only boolean/tag facts, not numeric ranges without a matching instruction predicate.
- Exact int32: track interval and integrality together. Add/sub by exact integers preserve integrality only if resulting rounded binary64 is exact and within int32. Multiplication requires exact-product proof and range check. Do not equate “integral double” to VM integer tag; Bender numbers are boxed doubles. Native integer representation is a separate lowering fact.
- Aliasing: compute all source facts from the pre-state before killing/writing destination. Overlapping source/destination slots are legal; definition kills old destination fact after transfer.
- Capture/upvalue reads: invalidate any fact about the destination unless a dynamic guard at the actual read establishes it. Do not cache an environment value across iterations/callback/observation. If captured source can mutate, dependent facts expire at that read or effect boundary. `ldu` may be admitted as a fresh boxed read, but no value/range is assumed absent a guard.
- Calls, tailcalls, cfunction/keyword dispatch, allocation, collection read/write, heap mutation, resume/signal, and unknown instructions are effect barriers: either they are outside the region with all values materialized and proofs invalidated, or the region is refused. No frame pointer, raw data pointer, or unboxed state can be assumed live across a frame-moving call/GC unless separately justified.
- Loop polls: preserve original poll edges and their exact conditions/PC. An interruption leaves at the original unexecuted/re-executed PC and requires state publication. Proof facts do not authorize changing poll frequency or interrupt semantics.

## Certificate shape (illustrative)

```text
{
  schema: "aot-region-proof-v1",
  identity: {words, constants-bits, arity, slots, flags, env-shape, defs-shape},
  entry_guards: [{pc, predicate, slots, exact_bounds}],
  region: {entry_pc, pcs, exits, backedges},
  cfg: [{from, to, edge_kind, poll, branch_condition}],
  facts: [
    {pc, in: {slot: fact}, out: {slot: fact}, effects: effect_summary}, ...
  ],
  edge_facts: [{from,to,facts}, ...],
  invariants: [{header_pc, slots, induction_rule, preconditions, proof_edges}],
  obligations: {materialize_slots, invalidate_at, original_poll_edges, fallback_pc},
  refusals: []
}
```

Facts encode `kind` (`finite-f64`, `exact-i32`, `bool`, etc.), bounds in exact binary64 bit form or integer literals, and provenance rule/PC/guard. Do not store NaN as a numeric bound. Certificate consumes only allowlisted facts and stable original PCs. Emitter still emits checks and fallback from verified obligations; certificate must not prescribe arbitrary generated code. Any changed bytecode/constants/flags/layout invalidates it.

## Required oracle reproductions

### Exact-witness Mandel region

The current 23-word witness (`tools/native-mandel-region.ben:3-8`) is the positive oracle; existing detailed correctness proof is `docs/internals/mandel-residency-proof.md`.

- Entry guards establish numeric finite `cr,ci ∈ [-2,2]` (ordered comparisons; lines 44-46 in witness lowerer).
- Initial `zi,zr,i` are +0.0 at original PCs 0–2. At each loop head, live captured limit is reread at PC3 and must be numeric in `[0,INT32_MAX]` before this optimized execution; no hoisted capture fact.
- `i < limit` true branch dominates the update. On continuing iteration the post-update magnitude test ensures square-sum `<=4` before next head. The previous bound implies finite components and bounded next products/sums; exact statement and conservative margins are in `mandel-residency-proof.md:15-19`.
- Preserve exact update order, strict FP/no contraction, slots/ticks/PCs, live capture semantics, all-slot publication before validation/poll/exit. The verifier must produce a certificate or explicit refusal matching this witness. It must not recognize by name or accept only a serialized hand-assertion.
- The V0 recognizer applies one generic CFG theorem pattern: a natural loop has a loop header with a live ordered comparison controlling entry/continuation, its body computes a post-update ordered comparison on a sum of squares, and the continuing edge is the only edge back to the header. It identifies carried component slots and exact update equations from decoded instructions, not names or fixed PC numbers. Mechanically check all preconditions (dominance, edge polarity, no intervening writes to compared values, guarded finite input ranges, initial carried values, exact square/sum/update dependencies, strict operation order, and all exits/materialization/poll edges). Run both Mandel and `num-kernel` through this same recognizer and theorem; if either fails a precondition, refuse it explicitly. Reusing a hand-coded region body as a “proof” is not an acceptable verifier.

### `num-kernel` pre-update escape

`bench/cross-runtime/num-kernel.ben:6-13` has a related Mandel recurrence but is not a bytecode-equivalent witness (`docs/internals/mandel-residency-reuse/README.md:19-27`). It checks `<4` **before** updates and initializes/reorders slots differently; it uses immediate bound 255, different commit/update order and poll/branch history. A sound verifier must either derive a distinct proof from that decoded CFG—showing the pre-update test establishes bounded components for the operations it then performs, and separately handle zero iterations, escape frontier, exact updates/return and every poll/visible slot—or refuse with an explicit reason such as `:unsupported-loop-invariant` / `:unsupported-materialization-schedule`. It must never map the current 23-word certificate by slot renaming or treat common mathematical recurrence as same semantics. The reuse audit's differing PC3+ contract and grid coverage limitations are documented in `mandel-residency-reuse/README.md:19-38`.

## Refusal and validation policy

Refuse by default on unknown opcode/effect, call/effect in region, multiple uncontrolled entries, unsupported join, range bound written, stale capture, unsupported FP/evaluation mode, division, uncertain overflow/rounding, unproved loop widening, malformed raw-vs-decoded words, or mismatched materialization/poll schedule. Reasons should be structured and stable. Tests should independently compare proof decisions against exhaustive small finite inputs where feasible, adversarial NaN/±Inf/±0/subnormal/overflow edges, branch diamonds, slot aliasing, all loop entry/resume PCs, quantum budget 1/2 and complete frame slots at every refusal/poll/exit. Test oracle decisions do not replace semantic proofs or production runtime differential tests.

No code, build, test, timing, or benchmark work is part of this design note.

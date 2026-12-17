# Ideas from Goose

Goose is a separate systems language by Wouter van Oortmerssen. Bender
borrowed ideas about where data lives and how cheaply it can be traversed.
Bender still has a garbage-collected heap, dynamic values, and observable
object identity. It does not implement Goose's heap-free execution model.

This AI-authored status audit was checked on **18 December 2026** against
the Bender [task tree](../todos.md) and [integration notes](recovery/goose.md).
“Integrated” means the implementation landed on Bender's local integration
branch; it does not mean every historical release includes it.

## What Bender took from Goose

| Idea | Status in Bender | What you can use today |
|---|---|---|
| Inline small arrays (#1) | **Integrated.** Small arrays can keep elements in the object instead of allocating separate storage. | Ordinary `@[...]` arrays; no new syntax. |
| C-layout records (#2) | **Integrated.** `defrecord`, record serialization, and guarded native construction and field access through C6. Native record Merkle and LRU costs remain open. | [Records](records.md), with optional unboxed fields such as `:f64`. |
| Packed row columns (#3) | **Stopped.** An agent-implemented `defcolumns` prototype supported builders, freeze, slices, and marshalling. It failed the construction-cost gate and wasn't shipped. | Use one [typed vector](typed-vectors.md) per column. [Gate results](internals/defcolumns-gate.md). |
| Compact representations (#4) | **Integrated for concrete types.** Typed-vector elements and typed record fields store raw numeric values. This is not automatic layout selection for arbitrary objects. | `tvec/from`, `tvec/new`, and typed record fields. |
| Return unused pages and shrink stacks (#5–6) | **Integrated.** Arena page return and smaller, shrinkable fiber stacks. | Automatic on supported builds; program values and lifetimes don't change. |
| Scoped arenas (#7) | **Design only.** Compiler-selected loop scopes with automatic bulk reclamation are not shipped. | The integrated GC nursery can bulk-reset eligible young pages, but it is not the proposed scoped-arena optimization. |
| Narrow links (#8) | **Not shipped.** Automatic 32-bit record links are deferred; explicit index pools stopped with `defcolumns`. | Explicit `:u32` typed vectors can store indices. Existing record references keep their current representation. |
| Destination passing (#9) | **Experimental.** Candidate exit and deoptimization work is retained; there is no general direct-to-destination optimization on the integration branch. | Regular calls and guarded native paths keep existing identity and effect semantics. |
| Bounds-check elimination (#10) | **Partial.** Selected native regions can prove a range before entering. General bounds elimination across mutable aliases, calls, or resize is still open. | Existing native loop specialization; checks still apply where the proof is missing. |
| Escape analysis (#11) | **Diagnostic only.** Reports identify some short-lived arrays and tables; they do not imply object elimination. | `compile/escape-report` and the engineering [analysis notes](recovery/analysis.md#s5). |
| Compact closure captures (#12) | **Stopped in the tested form.** The local audit found no unused slots to remove; the debugger can observe captures. | Normal closures. No new representation to enable. |
| Cache the allocation top (#13) | **Partial.** Per-size-class nursery bump pointers and selected inline native births landed. Keeping the top in a register across several births is still open. | Automatic for eligible objects. |

## Garbage collection: integrated versus experimental

Nursery bump allocation, young-page reset, promotion in place, and the
generational collector through **G1 Step 5.5** are integrated. The allocator
and cross-owner write-barrier improvements are also integrated. G1 Step 5.6
and the combined spawn work still need joint qualification; Step 5.7 follows
only after a default cycle with 5.6. See the
[GC and process engineering notes](recovery/gc.md).

## What the measurements show

The [AI-run C6 comparison](recovery/goose.md#2) matched all 48 output
pairs. On that workload, native record N-body fell from **171.48 billion to
30.64 billion retired instructions** (−82.13%). Record Merkle trees used
11.38% more instructions, and the first record LRU comparison used 12.24%
more. Instruction counts are not wall-clock speedups. These are Bender
results; none are taken from Goose's benchmark suite.

For a concrete Bender example, try the [record guide](records.md) or
[typed-vector guide](typed-vectors.md). The owner's original
[Goose background notes](notes/goose-background.md) are preserved separately
as historical context.

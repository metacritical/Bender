# Ideas from Goose

Goose is a separate systems language by Wouter van Oortmerssen. Bender
borrowed ideas about where data lives and how cheaply it can be traversed.
Bender still has a garbage-collected heap, dynamic values, and observable
object identity. It does not implement Goose's heap-free execution model.

This AI-authored review builds on the [18 December engineering notes](recovery/goose.md).
See [compiler and runtime architecture](architecture.md) for the current
WPO analysis, representation choices and guards.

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
| Escape analysis (#11) | **Partial.** WPO can replace some local aggregates with scalar fields. A diagnostic alone does not establish that the allocation disappeared. | `compile/escape-report` and [scalar replacement](architecture.md#what-each-wpo-pass-needs). |
| Compact closure captures (#12) | **Stopped in the tested form.** The local audit found no unused slots to remove; the debugger can observe captures. | Normal closures. No new representation to enable. |
| Cache the allocation top (#13) | **Partial.** Per-size-class nursery bump pointers and selected inline native births landed. Keeping the top in a register across several births is still open. | Automatic for eligible objects. |

## Garbage collection: integrated versus experimental

The runtime supports nursery bump allocation, young-page reset, promotion
in place and generational write barriers. A nursery page can contain
values from different scopes. Collection must preserve reachable values
and account for references across generations. See the historical
[GC and process engineering notes](recovery/gc.md).

## Choosing a representation

When testing a record layout, include construction, field access and
collection in the measurement. Check the output of each representation
against the VM. The [application benchmarks](benchmarks.md) use the
ordinary array implementation of N-body.

For example, in a separate [array pairing experiment](internals/application-measurements-15a83767d.md#controlled-compiler-experiments),
the generated code processed two values per instruction in parts of
N-body. At five million steps, the median fell from 192.193 to 167.589 ms.
That experiment disabled profile feedback and used an opt-in compiler
pass. The production table uses its own build and measurements.

The [million-hop wave](benchmarks.md#million-hop-trampoline-wave)
illustrates a different cost. Fiber construction took longer than
passing the token. Most of the chain must remain live until the wave
starts. Reusing the stack of a **finished** fiber helps repeated short
tasks, but it cannot recycle a stack still needed by a suspended task.
Measure peak live memory and the time spent constructing the chain before
choosing a new storage layout.
<!-- AI-authored by OpenAI GPT-6.3 Astra. -->

For a concrete Bender example, try the [record guide](records.md) or
[typed-vector guide](typed-vectors.md). The owner's original
[Goose background notes](notes/goose-background.md) are preserved separately
as historical context.

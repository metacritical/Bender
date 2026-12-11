# Goose-style memory ideas: what Bender actually provides

AI-authored assessment against public runtime `31b8e34f0`. The
[Goose-derived design](goose-derived-design.md) includes proposals as well
as implemented work. This is the status of the four proposed user-facing
capabilities, not a claim that Goose's benchmark speedups transfer.

| Idea | Implemented | Missing or intentionally restricted |
|---|---|---|
| Bump allocation and scoped arenas | [Small allocations](../../src/core/gc_alloc_fast.h) can bump a size-class nursery page owned by the running fiber. Other paths reuse free slots, claim pages, or allocate large objects separately. | This is not an entire copying nursery reset at every collection. No general lexical `with-arena` that promotes escaping objects. A value can escape through a table store, suspended fiber, closure, or FFI handle without ever being returned. Promoting just a return value would break reachability and identity. |
| Packed records and strings | [Typed vectors](../typed-vectors.md) store unboxed numeric elements; `ffi/defstruct` describes native fields. The [G0a string change](../../bench/results/g0a-279a20e6/README.md) removed temporary GC buffer allocations in builders. | Neither is a managed array of fixed-layout records or a packed string column. An explicit byte buffer plus offsets can represent such a column today. A library should own its bytes and define view lifetime, bounds, encoding and offset overflow before exposing it. |
| Virtual address reservation | The [per-VM arena](../../src/core/arena.h) reserves address space, commits on growth and supports page reuse/trim. [Small fiber stacks](../../bench/results/g1c-lane-pages/README.md) use pooled runs; [larger ones](fiber-stack-shrink.md) grow in place in 1 MiB windows, and parked stacks shrink at major collections. The slab arena defaults on for supported non-ASan macOS builds; it is compiled out on iOS and 32-bit targets. | This does not make a Bender array or buffer grow at a stable address. `array` and `buffer` backing stores can relocate; typed vectors are fixed length. An FFI borrow needs an owner and an explicit lifetime even when the address cannot move. |
| Narrow links for trees/graphs | A `:u32` typed vector can already hold indices, and payload-only numeric elements don't require tracing as object references. | No general managed node-pool API with validated handles. Halving link *width* doesn't double the density of a node that also has payload, and pool owners or external references still need lifetime management. Reusing a slot requires stale-handle protection or a no-reuse contract. |

**Suggested order:** benchmark a columnar feature batch using the existing
numeric vectors and an immutable byte buffer/offset pair against ordinary
records, including packing and full result consumption. Measure warm time,
allocation count, and peak memory separately. If conversion dominates, build
straight into the destination rather than adding a new collector. Compare an
array of records with columns before fixing the layout API. Introduce an index
pool only for a workload that actually traverses graphs; reserve virtual space
for user buffers only if relocation is measured and a maximum capacity is
acceptable. None of these experiments requires removing dynamic values.

**Experiment update:** [the measured feature batch](../../bench/micro/aot-parity/feature-batches/README.md)
was faster in columns but used more peak process memory when built from records.
The direct-construction follow-up reduced both end-to-end time and peak RSS
in a bounded VM experiment. No API or allocator change has been qualified.
An imported clipping macro preserves the same semantics in the VM and AOT
images for all tested inputs; no native kernels were emitted for this workload. The
[scoped-borrow proposal](scoped-borrow-experiments.md) sets separate proof and
measurement gates for compiler-internal views.

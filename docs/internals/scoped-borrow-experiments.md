# Scoped borrow experiments

AI-authored proposal under user direction. A borrow here is a temporary
compiler fact, not a Bender value, ownership transfer, or new source syntax.
Use ordinary dynamic execution as the oracle. Start with read-only array scans.

| Hypothesis | Experiment | Evidence that would support it |
| --- | --- | --- |
| H1: tracking a rooted owner and a checked index range can eliminate repeated type and bounds checks without retaining an address. | Compare dynamic indexing with a verified owner-and-range variant that still loads the current backing pointer at each access. | Fewer executed guards per element and lower scan time, with identical observable results. |
| H2: reusing an interior view (base plus length) within a verified region helps beyond H1. | Compare H1 with the same guards, polls and inputs, changing only whether the backing pointer is reused. | Fewer executed backing-pointer loads **and** a measurable gain over H1. If the C compiler already hoists the load, prefer H1. |

**Admission and control flow.** Follow the [boxed-array proof design](boxed-array-residency-proof-design.md):
the verifier must check the actual instructions and all edges of a single-entry
region. Guard the ordinary array type, rooted owner identity, live count and
index range before deriving any address. At a join keep only facts true on
every incoming edge; prove induction and bounds on every backedge. No jump,
handler or resume may enter past the guards. End a view on every exit,
including break, return and exceptional unwind. Never store, capture, return
or pass an interior pointer; a lexical block alone proves none of this.

**Invalidation and fallback.** End the view *before* any resize, reserve,
shrink, backing-store replacement or owner rebind, even if the address happens
to stay the same. Track aliases on every path; refuse unknown escapes or a
possible concurrent writer. A read-only use through one name does not make
the underlying array immutable. For H2 admit only regions free of allocations,
GC safepoints, calls (including callbacks and FFI), polls, park/yield, and
debugger observation. Keep existing polls and interrupt points. At a boundary,
publish live boxed state and the original PC, discard the view, and run the
dynamic operation exactly once. Never restart a scan with committed effects.
After resume or reentry obtain a fresh proof/guards and reload from the rooted
owner. Run dynamically when debugging or single-stepping; a breakpoint must
not be skipped. Unknown effect, edge or proof failure means dynamic execution.

**C lifetimes and cleanup.** A GC-visible owner keeps the object alive; it
does not pin its backing allocation or extend the lifetime of a C stack slot,
foreign buffer or handle. Neither experiment grants C a pointer it can retain.
A synchronous FFI use would need its own documented validity interval and
pin/copy contract; an asynchronous consumer needs independent ownership.
Borrow end does not `free`, `close` or unlock anything. The owner still needs
explicit cleanup on success, error and cancellation.

**Decision gates (proposed, not measured):**

1. Require zero mismatches against the dynamic interpreter in results, side
   effects, errors and debugger PCs, including ordinary AOT runs. Include
   empty and out-of-range scans, alias resize on one branch, loop exits, and
   forced GC/park/resume. Count admissions and refusals: at least one genuine
   scan must use each candidate; no invalidation fixture may use a stale view.
2. Compare dynamic, H1 and H2 on the same short and long scans and an
   alias-heavy fallback control. Record guards, pointer loads, fallback counts
   and time per element. In at least 20 interleaved paired runs, require a
   median gain of at least 5% on long scans versus the previous variant
   (paired 95% interval above zero) and no median regression over 2% on
   short scans or the fallback control. Drop a variant that misses its gate.

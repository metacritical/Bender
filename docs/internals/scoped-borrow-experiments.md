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

## Would immutable collections or type hints change this decision?

**Immutability helps with mutation, not lifetime.** Several readers can share
an immutable vector without invalidating one another by resizing it. A
persistent update can still share most of the old vector's nodes; neither
version uniquely owns those nodes. An immutable container can also contain a
mutable value. Finally, a GC implementation can move even an immutable object.
Stable contents, a live owner, a stable address, and permission to write are
four separate facts. In Bender, an ordinary array or buffer does not even
promise stable contents.

Consider two names for the same array. A `:mut` hint on the first would not
stop a closure from using the second to grow its backing store. A hint can
**request** a fast path; it cannot certify uniqueness, disjoint ranges, lane
confinement, bounds, or the effects of a callee. Dynamic values can continue
to be ordinary traced, boxed values. There is no need to switch them to
reference counting. An unproved optimization must fall back with the same
observable semantics, rather than turn a previously legal alias into an error.

[Clojure transients](https://clojure.org/reference/transients) are an instructive
API: construction can share structure, callers must use the transient returned
by an operation, access must be isolated, and using the transient after
`persistent!` is invalid. This is not a proof that exactly one reference exists
or that it dies at the end of a `let`. Likewise a Rust move transfers a value;
moving a handle is not a proof that the allocation it refers to can be freed.
An atom mediates changes to its reference; it does not confer an exclusive
borrow of every object reachable through it.

**Where the verifier would sit.** For Bender's register bytecode, try facts
about existing slots in a native-region plan before adding any serialized
`Borrow`/`Drop` opcodes. For example, after a checked entry a transient
compiler fact might read `read(owner=slot A, index in [lo,hi))`. Drop it at
an unknown call, overwrite of A, incoming edge without that proof, or a park;
rederive it from the actual frame on resume. A write needs a separate proof
about conflicting access and all store effects. A local that cannot escape
and is freshly allocated is a better first write candidate than a mutable
parameter with unknown aliases.

The [eBPF verifier](https://docs.kernel.org/bpf/verifier.html) is a precedent
for tracking pointer provenance, ranges and invalidating operations in a
restricted instruction set. Move's reference safety is backed by its value
and bytecode rules. Neither implies that arbitrary dynamic calls, untrusted
native code, or FFI pointers become safe, or that every bounds check or GC
write barrier disappears. For Bender, also measure verifier time, retained
metadata and cold startup; there is no universal quadratic verification cost.
The practical decision remains H1 then H2, on a real kernel, before adding
ownership syntax, changing persistent collections, or widening the unsafe FFI
boundary.

# G1c: lane pages and small fiber value stacks

Design recorded before implementation; base 0fdb2fd9. Scope stops at fiber
value stacks. Mailboxes, P1 directory chunks and registries remain unchanged.

## Ownership and lifetime

The owning VM thread alone gets/puts lane pages. Arena pages use the existing
free/trim/bump machinery, with first-fit contiguous runs for multi-page gets.
A side pool bitmap marks every raw page before exposure. Slab lookup checks
this bitmap (and handed-back state) BEFORE touching any header: stack bytes
can imitate slab magic, and Windows trimmed units may be inaccessible.
Raw allocation metadata carries run lengths separately; fallback aligned
allocations are tracked too. Pool pages never enter slab class lists or GC
freelists. `debug/arena-stats :pool-pages` accounts for raw pages separately.

A read-once per-VM `BENDER_LANE_PAGES=0` restores original fiber malloc/realloc
paths. Raw get/put remains usable with arena off (aligned malloc/free), so
consumer code has one ownership protocol on both page backends.

Small stack size classes are 256/512/1024/2048 bytes. Pool runs group pages
into OS-trim-friendly units (at least 16KiB), with page metadata, occupancy
bits, and separate all-page/available-page lists. Occupied slots contain
Bender values and remain scanned only through the owning fiber's existing
stack tracing. Free slot bytes are never scanned as GC roots. A fiber holds
an explicit opaque allocation handle for pool ownership; large stacks use
malloc. Both ordinary allocation and unmarshal initialize this handle.

Growth allocates the next fitting class or large malloc block, copies the
old contents, frees the old slot, and immediately swaps fiber->data and its
handle; growth semantics are unchanged. No callback, GC, yield, or recoverable
panic can occur between free and swap, so a fiber cannot die mid-grow. On
allocation failure the old slot remains intact and OOM is fatal. Debug
refresh follows the same protocol even when the source page is full; the
new slot is marked occupied before the old slot is returned. The explicit
handle always identifies the allocation currently owned by the fiber. VM interior stack pointers are transient and reloaded after
growth; closures retain (fiber, offset), not an interior data pointer. No
allocation path here collects or yields, so relocation cannot race a GC or
expose a half-transitioned slot to the verifier.

On last-slot return, unlink BOTH all-page and available-page lists before
raw put. No freelist node survives the put (free slots are occupancy bits,
not a linked chain through returned memory). Raw put clears pool ownership
and sets the existing arena free bits. Only completely handed-back OS units
can trim. Reuse clears those free bits and untrims before claiming pool
ownership. Thus occupancy, raw-page ownership and trim state agree: an
occupied slot cannot be handed back or trimmed, and a returned page has no
remaining stack-pool pointers. Slabs and pools may reuse each other's fully
returned pages only after their respective ownership/list removal completes.
The authoritative pool/free/trim bitmaps are external malloc metadata, never
inside a returned OS page, so trimming cannot erase ownership information.
Raw runs are tracked with exact base/length records and a hashed put lookup;
wrong-length/double puts abort rather than silently returning a partial run.
A stack page can become a slab page (or vice versa) only after all former
occupancy and list references are gone and the free/trim protocol completes.

HEAP_VERIFY audits each pool page and slot against every census fiber,
including dead-but-unswept fibers, checks uniqueness and capacity fit, verifies
pool bits and nonfree/nontrimmed backing pages, and checks both pool lists.
ASan poisons free slot payloads, unpoisons allocations, and unpoisons whole
runs before backend return/reuse. Teardown frees pool pages only after all
fiber deinitializers have returned their stacks.

# Limited unmarshal proposal (not implemented)

AI-authored design note, requested for independent review. The current changes
validate wire-element minima, arithmetic and semantic slot limits. They do **not**
close aggregate allocation/resource exhaustion risk. No new API or default limit
is deployed by this proposal.

## Existing contract and compatibility

`bender_unmarshal(bytes, len, flags, reg, next)` has no resource parameter. Public
flags are `BENDER_MARSHAL_UNSAFE` and `BENDER_MARSHAL_NO_CYCLES`; internal channel
flags also manage reference ownership. Function slot metadata may legitimately
exceed remaining encoded bytes (a sparse 4096-slot function has a short image).
Fiber `maxstack` is a future budget, default `BENDER_STACK_MAX` (INT32_MAX), not an
immediate allocation. The producer serializes frame values below stackstart minus
the frame header, but not pending cells [stackstart, stacktop); the current decoder
restores the latter as nil. Do not infer one wire byte per stacktop slot.

## Recommended additive design

Add a reviewed limits structure and `bender_unmarshal_with_limits` entrypoint,
retaining the exact legacy wrapper with unlimited behavior for existing embedders.
Use explicit `max_total_bytes` and `max_stack_slots` (plus a documented unlimited
sentinel, not an accidental zero interpretation). Reject over-budget requests with
an ordinary deterministic `unmarshal resource limit exceeded` error **before**
allocation. A total is cumulative allocated bytes for one decode, not only live
bytes: freeing/replacing a temporary does not refund budget and enable churn.

All decoder allocation sites must reserve checked sizes before allocation:
GC object headers/flexible arrays, strings/symbols/buffers, dictionary rounded
capacity and load-factor expansion, funcdef arrays/maps/bitsets, fiber allocated
capacity including slack, and temporary lookup/deferred vectors. A resizing vector
reserves only the capacity delta, not its full old+new capacity; conservatively
account transient realloc peak separately if a peak-memory guarantee is promised.
The same limits context follows recursive decoder calls. Metadata `maxstack` is
not charged unless allocated; stack capacity is separately bounded by slot count.
Native fiber stack mappings/committed pages need an explicit charge policy (the
current decoder primes a native mapping too), not only value-stack slots. Shared
and nested callback decodes must propagate the same limits context, rather than
resetting their budget on reentry. GC overhead/page rounding must either be included conservatively or explicitly
excluded from the advertised decoder-byte accounting contract.

Abstract callbacks can allocate outside decoder control. A strong resource claim
requires a context reservation helper for callback-requested allocations and an
audit of every registered safe-unmarshal callback. Until that exists, document the
callback exclusion; unsafe pointer/foreign callbacks remain a trusted boundary,
not sandboxed by a byte budget. Similarly, registry references borrow existing
objects rather than charging their transitive graph as newly allocated storage.

## Cleanup and rooting

Keep the current operation-wide GC suspension and try/restore discipline. Deferred
checks hold stable GC-object pointers, never pointers into resizable vectors.
Free all temporary vectors on success and signal paths before restoring/unlocking.
Budget rejection must not publish partial objects into caller-visible registries
or caches. Review code-cache DEFINE installation separately: current decoding can
register a def before later graph checks finish; limited decoding must not imply
transactional rollback unless that is implemented. Channel cleanup consumes
ownership claims under locks and must retain its non-execution placeholder rules.
Do not introduce a limit-induced unwind while a channel lock is held without
matching the channel's existing cleanup protocol.

## Rollout and benign tests

First opt in at external-data entrypoints: `cfun_unmarshal` in marsh.c, load-image
in boot.ben (currently delegates to unmarshal), and embedding/file/network callers
that accept untrusted bytes. Select documented defaults with compatibility tests
rather than an arbitrary global cap. `corelib.c`'s built-in image is trusted;
worker-lane/control-channel decode sites in ev.c/proc.c need a separate protocol
budget and claim-cleanup audit, not a blanket external-input default.

Test using small budgets: exact-boundary normal array/function/fiber roundtrips,
one-byte over-budget rejections before allocation, nested aggregate exhaustion,
realloc delta accounting, callback reservations, malformed short encoded counts,
registry borrowing, successful cleanup after a rejected decode, and legacy sparse
slot / multi-frame / closure-registry-cycle compatibility. No giant allocations,
corruption payloads, crash/hang probes or benchmark timing are required.

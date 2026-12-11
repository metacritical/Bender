# Inline small-array storage (work item 3)

AI-authored note (agent-implemented change and measurements, 2026-12-08),
done at the user's direction for work item 3 of
[tree-gc-memory-phase.md](tree-gc-memory-phase.md), pulled forward after
[gc-promotion-policy.md](gc-promotion-policy.md). Branch
`perf/inline-small-arrays`, based on master `583b04528`.

## Problem

A Bender array was a 32-byte GC header plus a separately `malloc`'d element
buffer: two allocations per array, two frees when it dies. Since minors free
dead blocks immediately (work item 1), merkletrees paid for `free()` of every
dead node's buffer (`_xzm_free` 23 → 66 samples, +5.6% time).

## Design

- An array created with a capacity of 1 to `BENDER_ARRAY_INLINE_MAX` (8)
  elements keeps them in its own GC object, right after the header, and
  `data` points there. The object fills the slab size class its size rounds
  to, and `capacity` is the number of elements that fit (with 64-bit values:
  2 slots in the 48-byte class, 4 in 64, 8 in 96). Constructors:
  `bender_array`, `bender_array_weak`, `bender_array_n` (so `@[...]`,
  `array/new`, `array/new-filled`, `array/slice`, unmarshal, the VM's
  `MAKE_ARRAY` and every native constructor). Capacity 0, negative and above
  the maximum keep separate storage.
- `gc.flags` bit `0x20000` (`BENDER_ARRAY_FLAG_INLINE`, array types only)
  marks inline storage. Ownership is decided by the flag, never by comparing
  pointers (a separate buffer could sit right after its header).
- Growth past the inline capacity (`bender_array_ensure`, so `array/push`,
  `array/insert`, `array/concat`, `put` past the end, ...) copies the elements
  to a separate buffer, charges the whole buffer to GC pressure (the inline
  tail was charged with the object) and clears the flag; the inline tail then
  stays unused until the object dies. `array/trim` leaves inline storage as
  it is. The sweep's `bender_deinit_block` frees `data` only without the flag.
- The sizes come in three compile-time-constant tiers, so the bump
  allocation (`bender_gcalloc_inline`) still inlines into the constructors.
- Nothing else changes: `data` stays a valid pointer to `count` elements, so
  the VM, the native tiers (generated C and runtime helpers that cache
  `data`), marshal, the GC mark/verify/barrier code and `tvec` interplay read
  it as before. Objects never move, so a cached `data` is valid until the next
  growth, exactly as with a separate buffer. The barrier is keyed on the
  array header, and the elements are now in the same slab slot.
- One latent assumption was fixed: `debug/arg-stack` copied `capacity`
  elements instead of the requested count.
- A 48-byte slab class was added (9 classes:
  32, 48, 64, 96, 128, 192, 256, 384, 512; `BenderFiber.nursery_cur` has 9
  entries). Without it a 2-element array (32 + 16 B) rounds to 64 B, more
  than the old 32 B header plus 16 B buffer. Tables (48 B) and 2-element
  tuples land there too.
- The default-off fixed inline8 layout (`BENDER_EXPERIMENTAL_ARRAY_INLINE8`,
  VM `MAKE_ARRAY` with exactly 8 values, see
  [array-inline8-experiment.md](array-inline8-experiment.md)) is kept as a
  supported layout option for other targets (bare-metal/kernel, 8/16-bit
  ports, future type-inferred homogeneous layouts). The two coexist: inline8
  keeps its own bit `0x10000` and its trim semantics, growth spills either
  layout (`BENDER_ARRAY_FLAGS_IN_OBJECT`), and the sweep skips both. With
  inline8 births on, a VM n8 birth takes the inline8 path; every other small
  array uses this layout.

## Tests

- `test/c/test-array-inline.c` (run by `make test-array-ensure`): births and
  capacity rounding per class, spill with its pressure charge, trim, weak
  arrays, collections; the allocator hooks fail the test if `free` or
  `realloc` ever receives a pointer inside a GC slab page.
- `test/suite-array-inline.ben` (extended from the inline8 suite, which is kept):
  every size 0..19 through every constructor, push growth across the limits,
  ensure/trim, insert/remove, self join/concat, weak arrays, marshal, lanes.
- `test-array-ensure-validation.c` keeps its separate-storage contract with
  `-DBENDER_ARRAY_INLINE_MAX=0`; `test-gc-pressure` charges an inline birth
  and its spill; `suite-array.ben`'s nonpositive-growth check now asks for a
  capacity above any inline size (it assumed `capacity == count`).

## Rebase onto master and inline8 coexistence (2026-12-11)

AI-authored follow-up. Branch `perf/compact-isa` re-applies this change on
current master. Phase-1 measurements are in
[compact-arrays-evaluation.md](compact-arrays-evaluation.md).

- At the user's direction, the inline8 layout, its Make targets, C tests and
  docs stay. This layout moved to bit `0x20000` so inline8's bit and its
  compiled-out "legacy custom bit" contract are unchanged.
- Master's nursery-pages experiment (`BENDER_NURSERY_PAGES=1` builds)
  hardcoded 8 slab classes, so `make test-gc-nursery-pages` aborted with the
  48-byte class. `BENDER_SLAB_NCLASSES` now lives in the dependency-free
  `gc_slab_classes.h`, included by `gc.h` and `gc_nursery_pages.h`, and every
  per-class array and loop there is sized from it.
- `make test-array-inline-promotion` ports inline8's promotion witness to
  this layout: the same eight-element VM cohort built with inline storage and
  with `-DBENDER_ARRAY_INLINE_MAX=0`.

## Collection pacing parity (2026-12-11)

AI-authored fix after phase-2 timing showed native merkletrees 5.2% slower.
A coordinator `sample` profile pointed at the cause: `bender_mark` time
doubled, and the extra `_tlv_get_addr` time was inside `bender_mark`, not in
the constructor. Inline births had changed when collections run:

- **Minor triggers.** The requester's nursery bytes and the global young
  bytes were charged the whole slot (48/64/96 B). Classic arrays charged
  only the 32 B header, because their elements were malloc'd. On merkletrees
  that doubled the scoped minors (10 to 20).
- **Major trigger.** `bender_array_n` (used by VM `MAKE_ARRAY`, `@[...]`) never
  charged its elements to `next_collection`. Its inline births charged them,
  which doubled the majors (2 to 4).

Inline births now charge exactly what the classic constructor charged:
- The allocator takes an explicit major charge (`bender_gcalloc_inline_charge`,
  `bender_gcalloc_slow_charge`).
- `bender_array`/`bender_array_weak` charge header plus requested elements.
  `bender_array_n` charges the header only.
- The minor counters are credited back to the header's slot, on whichever
  allocator path grew them.

The census (`memory-census/census.py`) now shows majors, minors and fiber
minors equal to base on binarytrees, merkletrees, lru and json-serde (VM and
AOT). Peak RSS returns to about base, because the earlier RSS reduction came
from the extra collections, not from the layout. The malloc/free traffic is
still gone (about 15 million pairs per tree program).

The isa spill charge is unchanged: the whole new buffer is charged.

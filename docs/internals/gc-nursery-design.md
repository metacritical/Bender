# G1/G2: nursery pages with bump allocation, and reclamation at minor collections

**Revision 2** addresses the independent review of `a3ccea7a8`
(section 14) and records the owner's answers (section 13).

**AI-authored design note.** An agent wrote this document and ran the
measurements and scratch prototypes behind it, at the direction of the
coordinating agent. The owner chose the GC track (G1 first, G2 with or
straight after it) on 2026-12-13 (`todos.md`, section C). No human wrote or
reviewed this note. No runtime source was changed; only this file is
committed.

- **Base.** `master` at `58784d68d`, worktree `/private/tmp/bender-gcn`,
  branch `design/gc-nursery`. Line references are to that commit.
- **Companion.** The general native tier design (B1–B3), rev 2 on `master`
  (`docs/internals/native-general-tier-design.md`, section 6.10, "interface
  needed from the GC track"). Section 5 of this note answers that interface
  point by point.
- **Earlier GC notes this builds on (reused, not repeated).**
  [copying-nursery-design.md](copying-nursery-design.md) (options a/b/c, root
  inventory),
  [nursery-n7a-implementation-plan.md](nursery-n7a-implementation-plan.md)
  and [nursery-c3b-plan.md](nursery-c3b-plan.md) (the default-off
  `BENDER_NURSERY_PAGES` experiment),
  [gc-generational-minor-skip-design.md](gc-generational-minor-skip-design.md)
  (barrier bypasses), [gc-promotion-policy.md](gc-promotion-policy.md)
  (minors that reclaim, promotion pacing), [gc-module-map.md](gc-module-map.md),
  [goose-derived-design.md](goose-derived-design.md),
  [tree-gc-memory-phase.md](tree-gc-memory-phase.md).

Evidence labels: **[S]** read from source at the cited lines; **[M]**
measured in this session; **[D]** derived arithmetically from [M] or [S];
**[E]** estimate from a stated model; **[H]** hypothesis to be measured by the
step that claims it.

---

## 0. Summary

1. **Choice: a non-moving nursery.** Objects never move, so the C API's
   raw-pointer guarantee is kept unchanged, and native code may keep raw heap
   pointers in C locals across safepoints. Copying with pinning is rejected:
   it needs a conservative C-stack scan, pin-on-hand-off and identity-hash
   migration, and it buys nothing on the allocation rows, where fewer than 1
   page in 10,000 is partially live at a minor (section 3).
2. **Layout.** Young objects are bump-allocated on per-fiber, size-classed
   4 KiB *young pages* taken from the existing per-VM arena. The pages are
   the same slab pages as today (same magic, same class table, same
   `bender_slab_page_for`), with a 64-byte header instead of 48 bytes. Every
   class capacity stays the same. Objects born there are **unlisted**: no
   `data.next` heap-list link, no per-object counters. A header bit
   (`BENDER_MEM_YOUNG`) marks them.
3. **Top-pointer caching (Goose #13).** The cursor is one word per size class,
   `top`, kept in the fiber and replacing `nursery_cur[9]` in place, so the
   fiber does not grow. The fast path is a load, a mask-and-compare, a store
   and a header store. Generated C receives the fiber pointer (no TLS) and
   may keep `top` in a register between calls. Measured on a tree-building
   microbenchmark: 104 instructions per node with today's fast path, 51 with
   a TLS bump, 42 with a passed pointer, 33 with register caching [M].
   Steps 1–2 carry a temporary 72-byte listed cursor array for types that
   are not yet eligible; Step 3 removes it.
4. **Minor collection.** Minors run at the same safepoints as today, and
   `bender_gcalloc` still never collects. Marking stays a full trace in G1,
   because the barrier is not complete enough for pruning (see
   gc-generational-minor-skip-design.md section 2.4). Marking counts marks
   per young page. At the sweep, a wholly dead page is reset in O(1), with no
   object visit. A partially live page is *promoted in place*: its survivors
   are listed as ordinary objects and its dead slots are freed. Old objects
   keep today's list sweep.
5. **G2.** Dead young objects that own resources (tables, spilled arrays,
   environments, plain abstracts) sit on pages flagged for a visit. Those
   pages are swept slot by slot. Finalizers of plain abstracts run at the end
   of the minor that proved them dead, after weak entries to them are
   cleared. Threaded abstracts keep major-time finalization (owner
   decision Q1, answered yes: section 13).
6. **What it buys** [H]. The fiber-minor sweep and page trim, now about
   58% of fiber-minor time (sweep 44%, trim 14%), drop to roughly the
   live set. The list no longer holds every object allocated since the last
   minor: dead young objects on reset pages are never listed. The allocation
   fast path loses about 8–10 instructions per object in Step 1 and 20–30
   more in Step 2. Step 1 is estimated at 5–7% of binarytrees wall time with
   an unchanged GC schedule (re-derived after the review, section 14). Peak memory falls only in Step 5, generational
   marking with a small fixed nursery: 115 MiB toward 40–60 MiB.
7. **Staged plan** (section 11). **Step 1:** unlisted young pages for
   no-finalizer types on plain fibers, with bulk reset and promotion in
   place; accounting unchanged, so the GC schedule is identical and
   measurable. **Step 2:** the one-word cursor, per-page charging and the
   exported `bender-native-alloc.h`. **Step 3 (G2):** resource-owning types
   and minor-time finalizers. **Step 4:** proc and strict fibers. **Step 5:**
   generational marking (sticky old bit, remembered set, barrier fixes) and a
   small fixed nursery. **Step 6:** retire the `BENDER_NURSERY_PAGES`
   scaffold. An optional **Step 0** hoists TLS reads out of the marker.
   The owner ordered Step 5 before Step 4. Section 14 records how each
   finding of the independent review was handled.

---

## 1. Evidence

### 1.1 Panel (supplied with the brief, quiet machine)

| Program | Julia (best) | C | Bender native | Bender peak RSS | Julia RSS | C RSS |
|---|---:|---:|---:|---:|---:|---:|
| binarytrees | 227 ms | 244 ms | 1566 ms | ~115 MB | 242 MB | 5 MB |

GC and allocation are about 25–30% of Bender's binarytrees and merkletrees
time (about 400 ms).

### 1.2 What the collector does on binarytrees today [M]

Interpreter, `binarytrees.ben 16`, this worktree's build (`-O2 -g`),
`BENDER_NO_PROFILE=1 BENDER_LANES=0 BENDER_JIT=off`, with `(gcstats)` printed at
the end. The load average was 3.8–6.4 (another agent was running), so
instruction counts are the stable figure.

| | |
|---|---|
| Wall / user | 1.50–1.53 s / 1.47 s |
| Instructions retired | 24.92 G (spread across 8 runs: ±0.02%) |
| Peak RSS | 115.2–115.4 MiB |
| Fiber minors | 10, 215.8 ms total, max 27.6 ms |
| Global minors | 2, 16.7 ms |
| Majors | 3, 22.2 ms |
| `:old-pages` at exit | 0 (scoped minors never age pages) |
| `:blocks` (listed objects) at exit | 2,108,782 |
| `:live-blocks` after the last major | 420,198 |
| Nodes allocated | ≈ 14.98 M two-slot arrays, 48 B each, ≈ 719 MB [D] |

The program spends 255 ms of 1.5 s in collections; 85% of that is fiber
minors.

**Profile.** `sample` at 1 ms over `binarytrees.ben 18` in the interpreter
(about 2,800 samples, file `/private/tmp/gcn-probe/bt18.sample`), top of
stack:

| Function | Samples | Share | What it is |
|---|---:|---:|---|
| `run_vm` + `.cold.*` | ~1,340 | 48% | interpreter |
| `bender_fiber_funcframe` | 212 | 7.6% | call protocol |
| `bender_sweep_list` | 194 | 6.9% | list sweep in minors |
| `bender_mark` | 172 | 6.1% | marking |
| `bender_array_inline_new` | 130 | 4.6% | inline fast path plus the counter credit (array.c:93–115) |
| `bender_gcalloc_slow_charge` | 101 | 3.6% | page refill (see below) |
| `bender_gc_barrier` | 81 | 2.9% | `put node 0 child` |
| `_tlv_get_addr` | 80 | 2.9% | Darwin TLS; about 60 of the 80 come from `bender_mark` |
| `bender_slab_page_for` | 61 | 2.2% | sweep filter, barrier |
| `bender_slab_trim_pages_ex` | 58 | 2.1% | minor trim pass |
| `bender_deinit_block` | 32 | 1.1% | per dead object |
| `bender_clear_memory_impl` | 26 | 0.9% | exit teardown |

Inside `bender_collect_fiber_minor` (call tree) [M]:

| Phase | Source | Samples | Share of fiber-minor time |
|---|---|---:|---:|
| Marking (`bender_mark_roots`, full roots) | gc_collect_scoped.c:294 | 203 | 40% |
| Sweep (`bender_sweep_heaps_owned`) | :428 | 226 | 44% |
| Trim (`bender_gc_minor_sweep_end`) | :430 | 71 | 14% |
| Rest | | 15 | 3% |

Collections are about 19% of the samples and allocation about 8%. The
barrier and TLS add 6%, and teardown 1%.

### 1.3 Prototype P1: is free-list reuse the slow path? No [M]

Today's fast path declines whenever the class free list is non-empty
(gc_alloc_fast.h:117). After a minor releases dead objects, that list is full,
so a "bump first, never pop" policy looked like a cheap win. Scratch copy
`/private/tmp/gcn-probe/p1`: the fast path ignores the free list, and the slow
path skips the pop for a fiber's own cursor route (`-DGCN_BUMP_FIRST`).

| binarytrees 16 | Baseline | Bump-first |
|---|---:|---:|
| Instructions | 24.92 G | 24.97 G (+0.2%) |
| Wall (3 runs after warm-up) | 1.50–1.52 s | 1.50–1.52 s |
| Peak RSS | 115.3 MiB | 115.5 MiB |

**No effect.** `atos` on the hot slow-path addresses resolves to
gc_alloc.c:290 and :318: the first write to the header of a freshly claimed
or recycled page. The slow path costs a cold miss on each new page, once per
84 objects, because the nursery cycles through about 50–100 MB of memory
between minors (the plain-fiber trigger is 8 MiB plus 96 B per live block,
vm_gc_gate_impl.h:16–20). A smaller, cache-resident nursery would remove
this cost. A small nursery only pays once minors cost what survives, not what
is live, which is Step 5.

### 1.4 Prototype P2: allocation fast-path shapes (microbenchmark) [M]

`/private/tmp/gcn-probe/allocbench.c` (AI-authored scratch, clang -O2,
arm64 Darwin). It builds and walks perfect trees of 48-byte nodes, depth 16,
100 repetitions; checksums are equal for all four variants.

| Variant | Fast path | Instructions per node (build + walk) | ns per node (load ≈ 5) |
|---|---|---:|---:|
| A | today: TLS VM, fiber cursor page, free-list test, `page->bump/live`, four counters, heap-list link, `block_count` | 103.7 | 5.6–5.8 |
| B | `top`/`limit` in the TLS VM struct, header store only | 51.3 | 3.7 |
| C | `top`/`limit` through a passed context pointer | 41.9 | 3.5–3.6 |
| D | as C, with `top` in a local across the two leaf allocations | 33.4 | 3.0–3.1 |

On binarytrees' ≈ 15 M nodes, A to C is about 0.9 G instructions, ≈ 3.6% of
the run [D]. The B–C gap is the Darwin TLS sequence (`adrp; ldr; blr` to the
TLV thunk, confirmed by disassembly) at one lookup per function activation.
A separate TLS-versus-global-versus-argument loop could not be timed reliably:
the load average reached 21–34 during that run.

### 1.5 Earlier evidence that still holds

- **Fragmentation on the tree rows is negligible.** The C3b census at
  `b850bea0a` saw 85,931 wholly-dead page incidences against 8 partially live
  pages over 8 binary-trees minors
  ([nursery-n7a-implementation-plan.md](nursery-n7a-implementation-plan.md)
  section 5). On k-nucleotide 6.5% of the swept pages were partially live
  ([copying-nursery-design.md](copying-nursery-design.md) section 1.2).
- **The blocker that stopped N7a is gone.** N7a found that every dead tree
  node still needed a backing free (`malloc` or cell return), so a page reset
  saved nothing. Inline small arrays (Goose #1, `6fe06423a`, on by default)
  keep a two- or four-slot node's elements in the object
  (array.c:82–120, `BENDER_ARRAY_INLINE_MAX 8`). Their deinit is a no-op
  (gc_sweep.c:116–118). A wholly dead page of tree nodes now needs no visit
  at all.
- **Minors already reclaim.** Since
  [gc-promotion-policy.md](gc-promotion-policy.md), minors release dead
  objects immediately and clear weak entries first
  (gc_minor_reclaim.c:178–210). Only abstracts stay quarantined until a
  major (gc_sweep.c:339–341), which is the remaining G2 timing gap.

---

## 2. The collector today: what is reused

- **Slab pages** (gc_internal.h:120–203). 4 KiB pages from the per-VM
  arena, with nine classes from 32 to 512 B. `bender_slab_page_for` maps a
  pointer to its page by mask plus arena membership (gc_slab.c:241). Objects
  larger than 512 B are `malloc`'d, carry no page, and count as old.
- **Per-fiber cursors** `nursery_cur[9]` (bender.h:1147) for a fiber that has
  allocated at least 4 KiB in total. Smaller fibers share `shy_cur`; spawn
  construction uses `cur` (gc_alloc.c:163–215). Every birth is linked into
  one of the fiber's three `heap_lists` (gc_alloc_fast.h:157–168).
- **Collections.** The plain-fiber trigger fires a *scoped fiber minor*
  (`bender_collect_fiber_minor`, gc_collect_scoped.c:231). In FULL mode, the
  default, it marks every root (`bender_mark_roots`) and sweeps only the
  fiber's own lists. Global minors (gc_collect.c:81, 219) mark everything
  but sweep **only the global lists**: `bender_sweep_heaps(0)` runs with
  `walk_fibers = 0` (gc_sweep_heaps.c:167–174, 440), so fibers' own lists are
  left to their own minors. Global minors also age pages. Majors sweep everything and reset ages
  (gc_trim.c `bender_slab_major_reset`). Promotion pacing turns a global
  minor into a major once promotions exceed the post-major live bytes
  (gc_minor_reclaim.c:218).
- **The barrier** (gc_barrier.c:63) dirties old pages and records
  cross-owner edges (xfb buckets) for scoped collections. It enforces the
  strict-proc export rule.
- **Weak containers** are registered in a per-VM set and cleared at minors by
  header reachability (gc_minor_reclaim.c).
- **The `BENDER_NURSERY_PAGES` experiment** (default off; gc_nursery*.c,
  about 1.5k lines, plus about 15 C tests). It has a side hash table of page
  states, owner records, generations, extents, a fail-closed reset ticket and
  "unlisted births" with materialization. It never enabled a reset outside
  tests (C3b decision: majors only). This design **reuses its lessons**: the
  inventory of list-walking paths that must also see unlisted objects
  (B5b), the mark-completeness oracle, and the mutation-test style. It
  **replaces its mechanism**: page state lives in the page header, there is
  no side hash, and the cursor chain links pages. Step 6 removes the
  scaffold once Step 1 has run as the default for one release cycle.

---

## 3. Moving or not: the decision

| | (a) Non-moving young pages, sweep in place, bulk reset | (b) Copying nursery with pinning (mostly-copying) | (c) Sticky mark bits, young allocation into holes anywhere |
|---|---|---|---|
| C API raw pointers | Kept | Kept only with a conservative scan of running and frozen C stacks, and pins for by-value `gcmark` and FFI hand-off | Kept |
| C stack scan | None (as today) | Required (today none exists) | None |
| Identity hashing (pointer-keyed tables) | Unchanged | Needs a stored hash or a pin on first hash | Unchanged |
| Native code | Raw pointers in C locals stay valid across safepoints | Must reload every raw pointer after each safepoint, plus a disguised-pointer residual risk | As (a) |
| Fragmentation | Partial pages promoted; holes freed to the listed free lists | Compacts except pinned pages | Holes reused for young allocation |
| Fast path | Pure bump; register caching possible | Pure bump | Bump on fresh pages; a free-list pop on recycled pages |
| Minor sweep | Young pages only; dead pages O(1) | Survivors only | Every page allocated into since the last minor, slot by slot |
| binarytrees gain over (a) | — | ≈ 0: no fragmentation to remove [M, 1.5] | ≈ 0 |
| Where it would help | — | k-nucleotide-like heaps (6.5% partial pages): RSS and sweep cost | the same |
| Risk | Medium | High | Medium-high |

**Decision: (a).** Objects never move.

- **(b) is rejected.** Its only gain is compaction, and the measured
  workloads that matter for parity have none to gain. It needs owner
  decisions D1–D8 of copying-nursery-design.md section 5: conservative scan,
  representation, header naming, pins, print stability. It would also change
  the native-tier contract.
- **(c) is not taken now.** It is kept as a later option for old-page hole
  reuse, triggered only by a fragmentation measurement (Q6; the owner chose hole reuse through the listed free-list pop instead).
  Step 5's sticky *old bit* on listed objects, which keeps the generational
  test in the header, is borrowed from it.

**Impact on the C API: none.** Raw `BenderArray *`, `const uint8_t *` and
abstract payload pointers stay valid as long as the object is reachable. That
is exactly today's contract, and `bender_gcroot` still pins.

**Impact on native code.**

- Raw heap pointers held in C locals stay valid across every safepoint,
  provided the tagged value is in a frame slot. That is native-tier rule 3,
  unchanged.
- The value stack may still move. It grows on demand, and a major shrinks
  only parked fibers (gc_stack_shrink.c:35–47). Minors in this design never
  move stacks, but native code must keep re-deriving `s` after every
  safepoint, as rev 2 section 2.5 already does. This design never hands out
  stable pointers into a value stack.

---

## 4. Nursery layout

### 4.1 Young pages

- **A young page is a slab page.** It has the same 4 KiB size and alignment,
  comes from the same arena (`bender_slab_page_alloc`), carries the same magic
  and `class_index`, and answers `bender_slab_page_for`. The barrier's
  same-page exit, owner queries, `debug/page-info` and ASan arena poisoning
  therefore work on it unchanged.
- **States**, held in a new `kind` byte in the page header:
  - `LISTED`: every page today, and every page after promotion.
  - `YOUNG`: unlisted objects, allocated by bump only, never from a free list.
  - `RESERVE`: an empty young page kept for reuse.
- **A young page is never on `ss->pages[cls]`.** The trim pass and
  `bender_gc_major_done` therefore do not see it. Promotion moves it onto
  `ss->pages[cls]` and makes it `LISTED`.
- **Owner chains.** Each young page links to the previous young page of the
  same owner and class through `owner_prev`. The chain heads are the fiber's
  nine cursor pages, so there is **no new per-fiber field**. A scoped sweep
  walks only its own nine chains, which keeps scoped minors O(own pages); a
  per-VM list would make them O(all young pages) per minor, the
  million-fiber hazard.
- **Global enumeration** (global minor, major, teardown, heap verify) walks
  the census (`ss->fibers`) chains plus `ss->young_orphans`. The orphan list
  holds chain heads handed over by dead fibers (section 6.7).
- **Reserve.** `ss->young_reserve` is a stack of reset pages linked through
  `next`, with a **small fixed cap**: 128 pages (512 KiB) by default, tuned
  within 64–256 by measurement (review finding 12). Excess pages are
  poisoned and go back to the arena (`bender_arena_page_put`), and majors
  keep returning arena units to the OS as today.

**Page header: 48 B to 64 B.** It gains:

- `owner_prev` (8 B);
- `marked` (u32): marks this collection;
- `mark_cycle` (u32): the `gc_visit_cycle` value that `marked` belongs to;
- `kind` (u8);
- `visit` (u8): a resource-owning object was born here (G2);
- six bytes spare.

The existing `int32` flag fields `dirty`, `mixed`, `isolated` and `cursor`
narrow to `uint8`. That change is mechanical and behavior-preserving. The
HEAP_VERIFY recount that borrows `dirty` as a counter
(gc_sweep_heaps.c:265, 292, 317) moves to a local counter, since a page can
hold up to 126 objects and a byte would be too tight for any later reuse
(review finding 13). The page mask is derived from `BENDER_SLAB_PAGE_SIZE`
everywhere, never written as `0xFFF`. Usable
bytes fall from 4,048 to 4,032, and **every class capacity stays the same**:
126, 84, 63, 42, 31, 21, 15, 10 and 7 slots [D]. A static assert pins the
header size at 64 B and the capacity table.

### 4.2 Object header

`BenderGCObject` (bender.h:1030) is unchanged: `int32 flags` plus a union of
`next` and `refcount` (16 B on LP64).

**Bits 16–31 are not free** (review finding 2; the first revision of this
note said they were). They carry:

- record descriptor ids (record.c:56, `bender_record_id`, record.h:94);
- array flags: `BENDER_ARRAY_FLAG_INLINE8` (0x10000) and
  `BENDER_ARRAY_FLAG_INLINE` (0x20000);
- `BENDER_BUFFER_FLAG_NO_REALLOC` and `BENDER_TABLE_FLAG_STACK`;
- fiber signal and ev GC flags (fiber.h:49–63, vm.c:4078).

**The bits used:**

- **`BENDER_MEM_YOUNG` = bit 8 (0x100).** That is the old
  `BENDER_MEM_REACHABLE` bit, unused since the epoch stamp replaced it:
  `gc_internal.h` redefines `bender_gc_mark` and `bender_gc_reachable`, and
  no code outside gc.h reads the constant. The plain macros at gc.h:42 and
  57–58 are deleted with it.
  - It is set at birth on a young page and cleared when the object is
    listed at promotion.
  - It lets the marker and the sweep find the page by mask alone, skipping
    the arena pool and free-bitmap checks of `bender_slab_page_for`: a
    young object's page is always a valid, committed slab page.
- **Step 5 bits** (old and remembered). They are freed by narrowing the
  epoch mask from 0xF800 to 0x7800 (frees bit 15; the epoch's values 1–15
  already fit in four bits, gc.c:206) and the type mask from 0xFF to 0x1F (frees bits 5–7; there are
  19 memory types). The exact assignment is fixed in Step 5's design review.
  *Proposed (AI-authored) in
  [gc-generational-step5-design.md](gc-generational-step5-design.md)
  section 1: `OLD` = 0x8000, `REMEMBERED` = 0x80, `AGED` = 0x40, 0x20
  reserved.*
- **Static asserts** check that each new GC bit is disjoint from the type
  mask, the epoch mask, `DISABLED`, `ISOLATED` and **every per-type flag**
  above. A future flag cannot then collide silently.

`data.next` of an unlisted object is written as NULL at birth (one store).
Diagnostic walkers therefore never follow garbage. The next link is not used
while the object is young.

### 4.3 Size classes, eligible types, large objects

- **Classes.** Unchanged (32–512 B).
- **Large objects** (> 512 B) keep the `malloc` path, stay listed and count
  as old, as today. They are rare on the target rows. Step 5 adds them to the
  always-scan set (section 7.2).
- **Eligible types.**
  - **Step 1** (no resource, no finalizer): ARRAY (inline or empty-backed),
    TUPLE, STRUCT, STRING (not SYMBOL), FUNCTION and RECORD.
  - **Step 3 adds:** TABLE, FUNCENV, BUFFER (only once the
    `BENDER_MEM_DISABLED` use in buffer.c:58/768 is shown never to apply to
    a GC-allocated buffer, or the page is flagged `visit`) and plain
    ABSTRACT.
  - **Never eligible:** FIBER, SYMBOL (interned; deinit edits the symbol
    cache), THREADED_ABSTRACT, the weak types (`>= TABLE_WEAKK`) and FUNCDEF.
- **Admission.** It is decided in the slow path, by type, so the fast path
  needs no type test. The VM's inline constructors (array, tuple, record) and
  the native emitter call the young fast path only for eligible types.
  Everything else goes through today's listed path.
- **Arrays with separate storage set `visit`.** Two cases:
  - an inline array that spills to `malloc`'d backing (the array.c growth
    path);
  - an array **born** with separate storage, because its capacity exceeds
    the inline maximum or it was created empty and grown. That covers
    `bender_array_impl` and `bender_array_ensure` (review finding 11).
  Either way `page->visit` is set while the array is young, so its backing
  is freed when it dies (6.4). A test checks that a young dead array with
  separate storage leaks nothing under ASan.

### 4.4 Which fibers get young pages

- **Step 1: plain fibers only** (`f->proc == NULL`), not strict, on the own
  route (`gc_total_bytes >= 4 KiB`), and with no construction override
  (`gc_alloc_ctx == NULL`). That covers the root fiber, which runs every
  benchmark row, and `ev/go` tasks.
- **Unchanged routes.**
  - Shy fibers (below 4 KiB), spawn construction and host births (no
    running fiber) keep today's listed routes and page stamping, so the
    million-process paths do not change in Step 1.
  - Proc fibers and strict procs join in Step 4.
- **Narrow mode.** `BENDER_GC_SCOPED_FULLROOTS=0`, a debugging mode with
  incomplete marking, turns young pages off at VM init. Every allocation is
  then listed.

### 4.5 The cursor, and where top/limit live (Goose #13)

**One word per class.** `char *young_top[9]` replaces `nursery_cur[9]` in
`BenderFiber`, at the same size and offset. For a header of H = 64 B, slots
run from `page + 64`, and the page is derived as `(top - 1) & ~0xFFF`:

- an empty page has top = page + 64;
- a full page may have top = page + 4096, the next page's base, which still
  maps back correctly.

So no `limit` word is needed. The fast path's room test is below. In this
note `0xFFF` abbreviates `BENDER_SLAB_PAGE_SIZE - 1`; the code derives it.

```c
uintptr_t off = ((uintptr_t) top - 1) & 0xFFF;   /* 63 .. 4095 */
if (off + SLOT > 0xFFF) -> slow path              /* no room */
```

NULL means no cursor: `(0 - 1) & 0xFFF` = 4095, so a NULL top always takes
the slow path. That covers a fiber that never earned a cursor, the shy route
and a cursor detached by promotion. A cursor page that was reset stays the
cursor, with top = slots start (the rule of 6.4). `page->bump` is written back when a cursor leaves
its page and at collection entry (section 6.2). It is not maintained per
allocation.

**Where the cursor lives, and what each choice costs**, for one allocation
when the cursor's location is not already in a register:

| Location | Darwin (arm64/x86-64) | Linux, AOT executable (runtime statically linked) | Linux, `libbender.so` | Windows (MSVC/MinGW) |
|---|---|---|---|---|
| TLS VM struct (`bender_vm.top`) | indirect call to the TLV thunk (`adrp; ldr; blr`), about 9 extra instructions per lookup (variant B−C in 1.4) [M]; can be hoisted within one function | local-exec: one `%fs:`/`tpidr_el0` access, ≈ free [K] | general-dynamic: a `__tls_get_addr` call, unless built `-ftls-model=initial-exec` (one GOT load) [K] | `gs:[0x58]` → TLS array → `[_tls_index]` → offset: three dependent loads [K] |
| Fiber struct through `vm->fiber` (VM path) | one TLS lookup per function (already paid by every runtime function that touches `bender_vm`), then one load | one load | as left | as left |
| Fiber struct through a passed pointer (native path) | one load, no TLS (variant C) | one load | one load | one load |
| C local / register across a run (native, between calls) | zero loads; flush before each call (variant D) | same | same | same |

([K] = documented platform behavior, not measured here.)

**Chosen.**

- **The cursor lives in the fiber.** Native code never switches fibers
  (rev 2 section 2.8), so `&f->young_top` is fixed for a whole native chain
  and can be cached once per entry.
- **A VM-resident TLAB is rejected.** It would need nine words saved and
  loaded at every fiber switch, and ev-heavy programs (coro-prime-sieve)
  switch constantly.
- **The VM path** reads `bender_vm.fiber` (one TLS lookup, hoisted by the
  compiler within the constructor).
- **Generated C** gets the fiber from `cx` and may keep a class's `top` in a
  local across a straight-line run with no calls. The emitter stores it back
  before every call, safepoint or exit stub, and reloads it afterwards.

### 4.6 The fast path (Step 2 form)

```c
/* src/core/gc_young_alloc.h (private); the exported subset is
 * src/include/bender-native-alloc.h, ABI-versioned (section 5). */
static BENDER_FORCE_INLINE void *bender_young_alloc(BenderVM *vm, BenderFiber *f,
                                                    uint32_t memtype, int cls) {
    char *p = f->young_top[cls];
    uintptr_t off = ((uintptr_t) p - 1) & 0xFFF;
    if (BENDER_UNLIKELY(off + bender_slab_classes[cls] > 0xFFF || vm->gc_alloc_ctx))
        return bender_young_refill(vm, f, memtype, cls);   /* out of line, never collects */
    f->young_top[cls] = p + bender_slab_classes[cls];
    BenderGCObject *o = (BenderGCObject *) p;
    o->flags = (int32_t) memtype | BENDER_MEM_YOUNG;
    o->data.next = NULL;
    return o;
}
```

With `cls` a compile-time constant this is about 8 instructions plus two
header stores. The refill path:

- writes back `page->bump`;
- charges the whole page to the counters (section 4.7);
- takes a reserve page or a fresh arena page, links it into the owner chain
  and sets `top`;
- routes non-eligible requesters (shy, construction, host, strict, proc in
  Step 1) to today's listed allocator, which is renamed but otherwise
  unchanged.

It never collects.

### 4.7 Accounting and triggers

- **Step 1 keeps per-object accounting exactly.** `gc_nursery_bytes`,
  `gc_total_bytes`, `gc_young_bytes`, `next_collection += charge` and
  `block_count++` stay in the fast path, and the inline-array credit
  (array.c:93–115) is kept. Three more rules keep the schedule identical
  (review finding 6):
  - **(a) No `bender_gc_promoted` call for promotion in place before
    Step 5.** Promoted pages stay age 0 in Steps 1–4, ordinary listed pages
    as today. Counting them would add 3–5k live pages per minor and turn
    global minors into majors, and the same bytes would be counted again
    when a global minor ages the page to 2.
  - **(b) Holes first.** An eligible birth pops a free-list hole first,
    listed exactly as today, and bumps a young page only when the class
    list is empty. That keeps today's hole reuse and its `gc_young_bytes`
    accounting. (The bump-first probe, 1.3, showed that hole reuse is not
    what makes the slow path slow.) Holes come only from listed objects and
    the dead slots of promoted pages, never from reset young pages, so they
    stay few on the tree rows.
  - **(c) Totals include young objects.** `block_count` includes young
    objects (incremented at birth, decremented by `extent / slot` at
    reset), and so do the heap verifier's totals (6.7).

  Collections then happen at the same points as on `master`, and Step 1's
  gain is measured with an identical schedule: the `gcstats` collection
  counts must match exactly.
- **Step 2 charges per page.** At refill, the page's whole capacity is added
  to each counter once. This is a deliberate schedule change, quantized to
  4 KiB per class, with no effect on what is collected.
  - The per-object `charge` argument and the inline-array credit go away,
    because the charge becomes real slot bytes. The native tier's
    requirement "accounting identical to the VM's" holds by construction:
    the VM's constructors and generated code call the same inline function.
  - `block_count` is adjusted at sweep time (survivors in, reclaimed out).
- **Triggers.** The formula in `vm_gc_due_at` (vm_gc_gate_impl.h:27) is
  unchanged in Steps 1–4. Step 5 replaces the plain-fiber term with a fixed
  nursery budget.
- **Promotion pacing.** It is unchanged in Steps 1–3; see (a) above. From
  Step 5, when promoted objects become old (sticky bit), bytes promoted by
  any minor count once, at the promotion that sets the old bit, and the
  next safepoint collection runs as a major when
  `bender_gc_promotion_due()`. Page aging and the old bit must then be
  reconciled so that no byte is counted twice.

---

## 5. The interface the native tier needs (rev 2 section 6.10)

1. **The inline bump fast path, from generated C.** It is
   `src/include/bender-native-alloc.h` (Step 2).
   - It exports `bender_native_young_alloc(BenderVM *, BenderFiber *,
     uint32_t memtype, int cls)`, the body of 4.6, and
     `bender_native_young_refill`, a `BENDER_API` symbol that is
     VM-parameterised and never collects.
   - It needs no TLS and never collects. Accounting is the VM's own, as the
     same function. The header carries `BENDER_NATIVE_ALLOC_ABI` (layout of
     `BenderFiber.young_top`, the page header size, the class table, the bit
     values), which `native_init` compares against the runtime: native code is
     refused on mismatch (fail closed).
   - **The heap-list link is gone.** The bump pointer is the only cursor.
   - Until Step 2 lands, the native tier keeps calling
     `bender_gcalloc_inline_charge`. Step 1 already makes that path cheaper,
     because it no longer links or counts per page.
2. **Minor-collection safepoint API.**
   - `vm_gc_due_at(vm, f)` stays the inline predicate, and
     `bender_native_collect_vm(vm, f)` runs exactly what `maybe_collect`
     runs.
   - The collector accepts light frames on the fiber: they are real frames,
     marked by `bender_mark_fiber` like any other.
   - **Preconditions:** every tagged value is in a slot (write-through);
     any `top` held in a register has been stored back; no pointer into the
     value stack is held across the call.
   - **Postconditions:** heap objects have not moved; `top` may have changed
     (a young cursor page may have been reset or promoted, giving a NULL
     cursor), so reload it; re-derive `s`.
   - The collector never runs inside `bender_gcalloc`, the refill path or the
     barrier. That contract is unchanged.
3. **The barrier contract.**
   - **G1, Steps 1–4.** Today's barrier is unchanged, with one fast exit
     added in **typed entry points only**: a store into a young container
     whose value is a young object of the same owner returns before any page
     lookup. Both headers carry `BENDER_MEM_YOUNG`, and owner equality is read
     from the two page headers found by mask.
     - `bender_gc_barrier` may be passed a container that is not a GC header
       at all (ev.c:5214, 5222 pass thread-handle payloads). So the fast
       exit cannot live in the generic entry (review finding 9).
     - It lives in new typed entries, `bender_gc_barrier_array/_table/_record`.
       Their callers (`bender_putindex`, table put, record put, the native
       put) know the container is a GC object. The generic entry keeps
       today's `bender_slab_page_for` path.
   - **"No safepoint since birth" still licenses skipping the barrier.** The
     container is then necessarily young: no minor has run since its birth,
     so it is on a young page. Old-to-young recording is not needed for a
     young container. The cross-owner (xfb) record is not needed in FULL
     mode, because a full-roots minor marks the container's referents
     through the container's own roots. Narrow mode disables young pages
     (4.4), so the case cannot arise there.
   - **Step 5 (generational)** keeps the same rule. Its old-to-young test
     reads the container's header bit `BENDER_MEM_OLD`, which is never set on
     a container born since the last safepoint.
4. **Stack moves.** Minors never move value stacks; majors shrink only
   parked fibers. Native code re-derives `s` after every safepoint anyway,
   and this design hands out no stable value-stack pointers.

**Moving question (asked by rev 2): nursery objects never move** (section 3).
Native code does not need to reload raw heap pointers after a safepoint,
only `s` and `top`.

---

## 6. Minor collection

### 6.1 When minors run

- **The same safepoints as today:** VM `maybe_collect` after calls, returns
  and allocating ops; the native `gc_due` checks
  (`bender_native_maybe_collect`, vm.c:442); explicit `gccollect`.
- **Never inside `bender_gcalloc` or the refill.** The refill only updates
  counters that `vm_gc_due_at` reads. The `gc_active` reentrancy guard
  (gc-module-map.md, "Collection callback reentrancy") also covers the new
  sweep and minor-time finalizers.

### 6.2 Collection entry

- **Cursor extents need no write-back hook.** Every walk of young pages
  starts from a fiber's cursor (section 4.1), so the head page's extent is
  read from that fiber: `young_top[cls] - slots`. Pages further down a chain
  had `bump` written back when the cursor left them, and orphan chains had
  theirs written back at fiber death (6.7). In Step 1, before the one-word
  cursor, `page->bump` is still advanced on every allocation, so the question
  does not arise.
- **No new collection id.** Page mark counts are keyed by
  `bender_vm.gc_visit_cycle`, which `bender_gc_epoch_next` already bumps once
  per collection (6.3).

### 6.3 Roots and marking (G1: full trace, unchanged)

- **Roots are unchanged:**
  - `bender_mark_roots`: the root array, shadow roots, census fibers'
    stacks in FULL mode, the VM's C-side pin set (`top_dyns`,
    `profile_table`, `proc_registry`, `native_leaf_originals`) and the ev
    queues;
  - the collecting fiber;
  - its xfb bucket;
  - deferred-root drains.
- **Native light frames are ordinary frames.** C locals hold only unboxed
  values or raw pointers whose tagged value is in a slot.
- **The one change is in `bender_gc_stamp`** (gc_internal.h:441). The page
  count is taken **only on a real epoch change**, inside the stamp itself,
  because several markers stamp without an already-marked test
  (`bender_mark_string`, gc_mark.c:179) and deferred roots are re-marked.
  Both would over-count if the count sat in the callers (review finding 3):

```c
int32_t old = h->flags & BENDER_MEM_EPOCH_MASK;
h->flags = (h->flags & ~BENDER_MEM_EPOCH_MASK) | (epoch << BENDER_MEM_EPOCH_SHIFT);
if ((h->flags & BENDER_MEM_YOUNG) && old != (h->flags & BENDER_MEM_EPOCH_MASK)) {
    BenderSlabPage *pg = (BenderSlabPage *) ((uintptr_t) h & ~(uintptr_t) (BENDER_SLAB_PAGE_SIZE - 1));
    if (pg->mark_cycle != bender_vm.gc_visit_cycle) { pg->mark_cycle = bender_vm.gc_visit_cycle; pg->marked = 0; }
    pg->marked++;
}
```

  `mark_cycle` reuses `bender_vm.gc_visit_cycle`, which
  `bender_gc_epoch_next` (gc.c:205–225) already bumps once at the start of
  every collection. No new counter is needed.
- **The count is a filter, not the verdict.**
  - `marked == 0` licenses a reset: the count never undercounts, because
    every path that keeps an object alive stamps it. Fibers are never young,
    DISABLED-capable types are excluded, and pruned containers are never
    young, so no other survivor route exists.
  - `marked > 0` sends the page to the promotion walk, which decides each
    slot from its header stamp and sets `page->live` from **its own count**,
    never from `marked`.
  - Under `BENDER_HEAP_VERIFY` the sweep re-checks every page it resets,
    slot by slot, and aborts on any stamped object.
  - **Cost budget.** The extra work is a test on every stamp and one
    page-header update per first mark of a young object. It must stay
    within 2% of marking time on binarytrees, measured in Step 1.
- **The header verdict and the page count always agree.** A scoped minor
  marks objects on other owners' young pages too, but it does not sweep
  them. Its stamp log (gc.c:172–203, `bender_stamp_log_begin/end` around
  every partial-sweep collection) zeroes every stamp it set once its own
  sweep is done. So "nonzero epoch stamp" still means "marked by this
  collection" for every young object, exactly as for listed ones, and a
  stale stamp can never make the weak pass keep an entry to an object whose
  page is then reset.
- **The other stamp-clearing path must cover young objects** (review
  finding 5). `bender_clear_all_reachable_bits` (gc_sweep_heaps.c:131–154)
  walks only heap lists. It is the major pre-clear, the stamp-log overflow
  fallback and the whole mechanism when `BENDER_GC_STAMP_LOG=0`. Step 1
  extends it to walk the census fibers' young chains and the orphan chains,
  every slot below each extent. Its cost stays O(heap), the same order as
  the major it serves.

### 6.4 Sweeping young pages

**Which collection walks which chains** (review finding 4):

| Collection | Young chains swept |
|---|---|
| Fiber minor | the collecting fiber's own nine chains |
| Global minor | **orphan chains only**. Today a global minor sweeps only the global lists (`bender_sweep_heaps(0)`, `walk_fibers = 0`, gc_sweep_heaps.c:167–174, 440), never fibers' lists; young pages keep that rule |
| Major | every census fiber's chains, plus the orphans |
| Per-proc collection | none in Steps 1–3 (proc fibers have no young pages until Step 4) |
| Teardown | every census fiber's chains, plus the orphans |

**Order inside a collection** (review finding 1).

1. The minor weak pass, as today.
2. **The young sweep, before any list sweep.** A survivor is pushed onto
   its owner's `heap_lists[kind]` with its **stamp intact**.
3. The list sweep, unchanged. It sees promoted survivors as stamped,
   keeps them and zeroes their stamps, exactly as for any other listed
   survivor.

If the young sweep zeroed the stamps itself, or ran after the list sweep,
`bender_sweep_list` would free the promoted survivors. It frees every
unstamped object on a sweepable page (gc_sweep.c:302–317), age-0
owner-pure pages are sweepable (gc_owner.c:108–116), and majors free every
unstamped object.

**In a major, young chains are swept before the globals sweep.** The globals
sweep can free dead fibers (gc_sweep.c:141–166), and a fiber's cursor pages
are the heads of its chains. The major's young sweep therefore runs first,
over all census chains, and any fiber that dies later in the same major
hands its (now resolved) chain heads to the orphans at deinit.

For each young page:

```
extent = page->bump (slots in [64, 64 + extent) are all allocated: bump-only)
live   = (page->mark_cycle == cycle) ? page->marked : 0
if live == 0 and !page->visit:
    reset: bump = 0, visit = 0; block_count -= extent / slot
    poison the slots (ASan arena; 0xDB fill under HEAP_VERIFY)
    a cursor page stays the cursor with top = slots start; others go to the reserve
elif live == 0 and page->visit:
    walk the slots; deinit each dead resource owner, or queue it for
    finalization (6.5); reset the page, or leave it pending until its queued
    finalizers have run
else (live > 0), or the page is mixed or not owned by the sweeping owner:
    promote in place: walk the slots; each stamped object loses
    BENDER_MEM_YOUNG and is pushed, STAMP INTACT, onto the owner's
    heap_lists[kind] (exactly what bender_gcalloc would have filed); each
    unstamped slot is deinit'd if needed and released with flags := NONE onto
    young_free (today's release path)
    page->live = the walk's own survivor count; kind = LISTED;
    unlink from the chain; push onto ss->pages[cls]
    a promoted cursor page detaches: young_top = NULL and page->cursor = 0
    (no bender_gc_promoted call before Step 5; see 4.7)
```

- **A scoped sweep never resets a mixed or foreign page** (review finding
  10). Young pages are owner-pure by construction (bump-only, one owner,
  never on a free list). If one is ever found with `mixed` set or with
  another owner, the scoped sweep promotes it.
- **Cursor pages, one rule** (review finding 13). A reset cursor page stays
  the cursor, with `top` = slots start. A promoted cursor page detaches
  (NULL `top`, `page->cursor = 0`). Section 4.5 follows this rule.
- **The reset count** comes from the extent and the class stride:
  `block_count -= extent / slot`.

- **Weak order.** The minor weak pass (`bender_gc_minor_sweep_begin`) runs
  before this sweep, as today. Weak entries to doomed young objects are
  cleared while their headers are intact. `bender_weak_doomed`
  (gc_minor_reclaim.c) answers "sweepable" for a young page of the swept
  owner.
- **The owner's listed objects** (earlier promoted survivors, shy-route
  objects) are swept by today's `bender_sweep_list`, unchanged. The list now
  holds roughly the live set rather than everything allocated since the last
  minor.
- **Trim.** Dead young slots never reach the global free lists, so they no
  longer feed the trim's free-list purge (gc_trim.c:68–79). The trim pacing
  counter `gc_pages_emptied` counts only listed pages.
- **Cost.** O(young pages + survivors + visit-page slots) instead of
  O(listed objects + free-list slots).

### 6.5 Finalizers and abstract types (G2)

**Today.**

- Minors release every dead object except abstracts, which wait in the
  quarantine for the next major (gc_sweep.c:339–341).
- Weak entries to abstracts are kept at minors (`bender_weak_doomed` returns
  0 for them).
- Finalizers (`gc`, `gcperthread`) run at the major's drain and at process
  exit.

**Proposal.**

- **Plain abstracts (`BENDER_MEMORY_ABSTRACT`) found dead by a full-trace
  minor** are finalized at the end of that minor:
  - young ones in Step 3, from pages flagged `visit`;
  - listed ones from Step 3 too, in `bender_sweep_list`.
- **The steps:**
  1. `bender_weak_doomed` includes plain abstracts, so weak entries are
     cleared before finalization, the same order as at majors.
  2. The sweep moves each dead plain abstract onto a minor finalization
     chain (`bender_vm.gc_minor_final`, linked through `data.next`, which is
     unused for unlisted objects). Its page is kept from reset (its `live`
     includes the pending object).
  3. After every sweep decision and every cursor update, still inside
     `gc_active` and the recorded signal boundary, the chain is drained in
     birth-page order, calling `bender_deinit_abstract`, then
     `bender_gc_release_on` (or the page-pending release).
  4. **A finalizer that allocates** bumps the current cursors, which point
     at reset or fresh pages, never at a page under decision. One that calls
     `gccollect` is a no-op (the guard). One that raises past the boundary
     aborts, as for major-time finalizers today.
- **Threaded abstracts keep major-time finalization.** Their registry pass
  (gc_sweep.c:414–470) needs the home VM's complete major verdict. They are
  never young.
- **Narrow scoped mode keeps quarantining abstracts.** Its marking is not
  complete.
- **Correctness conditions, each covered by a test (section 11, Step 3):**
  1. The object is unreachable: a full trace proved it.
  2. Its weak entries are cleared before the finalizer runs.
  3. The finalizer runs exactly once: the chain is unlinked before the drain
     and `type == NULL` poisoning stays.
  4. Memory is not reused before the finalizer returns: the page stays
     pending.
  5. No finalizer runs while marking or a sweep holds partial state: drains
     happen after both.
  6. Process exit still finalizes everything live or quarantined:
     `bender_clear_memory_for_exit` also walks young pages flagged `visit`.
- **Is earlier finalization allowed?** The language promises only that a
  finalizer runs some time after unreachability. The native tier already
  lists finalizer timing as observable but unspecified. The N7a plan's
  rule "no nursery policy may silently advance finalizers" is why this is
  an explicit owner question (Q1). The owner answered yes, once Step 1 has
  run green, with an opt-out property on the abstract type (section 13).

### 6.6 Weak tables

- **Weak containers stay listed and registered.** They are never young.
- **Weak entries pointing at young objects** are judged by header
  reachability before the sweep. That works for unlisted objects because the
  sweep has not touched their headers yet.
- **If the weak registry overflows** (`gc_weak_lost`), minors stop releasing
  (today's fallback). Promotion would not be safe either, because it frees
  the page's dead slots, which a weak entry could then alias (review finding
  8). So **minors leave young pages untouched** while `gc_weak_lost` is set:
  no reset, no promotion, no stamp changes beyond the stamp log's. The next
  major resolves them after its full weak-drop. The flag is an
  out-of-memory fallback, so the cost of deferring is rarely paid.

### 6.7 Fiber death, orphans, majors, teardown

- **Fiber death.** In `bender_fiber_drop_cursors` (gc_alloc.c:468) and
  `bender_fiber_gc_retire_lists` (gc_collect_scoped.c:206):
  1. write back the cursors;
  2. push the nine chain heads onto `ss->young_orphans` (O(1) each, no page
     walk);
  3. clear `young_top`.
  - The hand-over goes **before** the small-fiber early return in
    `bender_fiber_gc_retire_lists` (gc_collect_scoped.c:216). Otherwise a
    fiber under the attach threshold would strand its chains (review
    finding 13).
  - The next global minor or major sweeps the orphan chains. Their
    survivors are promoted and listed under owner 0 (shared), and dead pages
    go to the reserve.
  - *Agent-implemented follow-up (G4 review item 1):* an empty chain head
    (a reset cursor page) goes straight to the reserve at hand-over, and only
    the older pages, if any, become an orphan chain. A fiber freed by a
    major's globals sweep has had its chains resolved by that same major's
    young sweep, so it hands over nothing, and one major leaves no orphan
    (`test-gc-young-pages`, orphan scenario).
- **Majors.** Sweep every census chain and the orphans, before the globals
  sweep (6.4). A major resolves every young page (reset or promote), so
  after a major every live object is listed, as today, and
  `bender_slab_major_reset` and the trim run unchanged.
- **Teardown** (`bender_clear_memory`). Walk every census chain and the
  orphans. Pages flagged `visit` are walked for deinit and exit finalizers;
  all young pages then go back to the arena. Dead young objects are never
  walked, so exit teardown gets cheaper.
- **Arena off or full** (review finding 13). A young page from the fallback
  allocator (`posix_memalign`/`_aligned_malloc`) gets a directory entry like
  any fallback slab page, so `bender_slab_page_for` and the directory
  verifier see it. `bender_slab_free_pages` frees young and reserve pages as
  well as listed ones.
- **Heap verification** (`BENDER_HEAP_VERIFY`).
  - `bender_slab_live_verify` recounts listed pages as today.
  - For young pages it checks:
    - the extent is a multiple of the class size;
    - every slot below the extent has a non-NONE type and
      `BENDER_MEM_YOUNG`;
    - no young object is on any heap list;
    - no free-list slot lies on a young page;
    - the chains are acyclic and owner-pure.
  - It also checks that a reset page has no stamped slot.
  - **Totals include young objects** (review finding 6c). The heap
    verifier's object total adds the young objects counted from extents, as
    the experiment's `BENDER_NP_UNLISTED_TOTAL` hook already does for its
    unlisted pages.
- **Other verifiers** (review finding 7). The `BENDER_GC_VERIFY` minor
  verifier (gc_verify.c:102–219) and `BENDER_PROC_VERIFY` enumerate young
  chains and orphans as well as heap lists. Otherwise they would neither
  check young objects nor see young holders.

### 6.8 Promotion policy

- **Step 1: promote on the first survival** (page granularity, in place).
- **Why this is safe.** In Steps 1–4 a promoted page is an ordinary age-0
  listed page, and the owner's list sweep keeps freeing its objects when they
  die. Promoting early therefore costs one list entry per survivor, not
  floating garbage.
- **Step 5 makes promoted objects old**, never re-marked by minors. Premature
  tenuring then matters: a tree under construction when a minor hits dies
  soon after. Step 5 adds one aging minor: a partially live young page with
  `age == 0` stays young, is not allocated into and has `age = 1`. Its
  survivors are re-marked at the next minor and promoted then. This is
  measured on binarytrees and merkletrees against tenuring on first
  survival.

---

## 7. Write barrier and remembered set

### 7.1 G1 (Steps 1–4): no new remembered set

- **Minors trace fully, so no old-to-young set is needed.** That is the same
  argument that keeps today's minors correct
  (gc-generational-minor-skip-design.md section 2.2: inertness is what keeps
  them correct).
- **The barrier keeps its two current jobs:** strict-export enforcement and
  cross-owner xfb records, used by narrow mode and as a conservative extra
  root set.
- **Added: the young fast exit** in 5.3, in the typed entries only. Today
  `bender_gc_barrier` does an arena membership test with two bitmap probes
  for the container on every store (gc_barrier.c:148, gc_slab.c:247–261).
  For a young container known to be a GC object, the page is found by
  mask.
- **Native inline stores** use `bender_gc_barrier_value`, inline for
  immediates, and the same out-of-line barrier. The birth-store skip is as in
  5.3.

### 7.2 Step 5: generational marking

*The implementable form of this section, grounded in `master` `f4130522f`
(bits, every store path, the remembered set, minors, majors, triggers,
verifiers and the staged commits), is the AI-authored
[gc-generational-step5-design.md](gc-generational-step5-design.md). Where
the two differ, that note supersedes this sketch. In particular, large
objects need no always-scan list: they are logged at tenure. Abstracts and
fibers are never tenured instead of being always scanned.*

**The design is option D of the minor-skip note, adapted to young pages.**

- **Old bit.** `BENDER_MEM_OLD` is set when an object is listed by promotion
  and kept across majors. The bit is sticky, per object, and lives in the
  header.
- **The marker** does not traverse an object with `BENDER_MEM_OLD` during a
  minor. It already loads the header, so the test needs no page lookup.
- **Remembered set.** The barrier tests `container->flags &
  BENDER_MEM_OLD`; the container's header is in cache because it is being
  stored into. If the bit is set and the value is not old, the container is
  appended to a per-VM remembered log, deduplicated by a
  `BENDER_MEM_REMEMBERED` bit (one of the Step 5 bits of 4.2). Minors trace the logged objects'
  children as roots and clear the bits. Majors drop the log.
- **The always-scan set** covers holders whose stores bypass the barrier,
  from the minor-skip note's section 2.4:
  - fibers: census stacks, which FULL mode already marks;
  - abstracts with `gcmark`: kept on a per-VM list of old abstracts, each
    traced at every minor;
  - large reference-holding objects: a per-VM list.
- **Fixed in code instead:**
  - `JOP_MAKE_SCRATCH_TUPLE` (vm.c:3314–3327) and the native `mkscr`
    emission (loop-executor.ben:800–810) get barriers;
  - `JOP_SET_UPVALUE` and `bender_env_detach` (fiber.c:977–1006) record
    their FUNCENV.
- **C extensions** that store into `BenderArray.data` or table storage
  directly. A public `bender_gc_write_barrier(void *container, Bender v)` is
  added to `bender.h`, together with a documented rule. This is owner
  question Q4, answered yes, with an in-tree audit of raw stores before
  Step 5.
- **Verification.** The existing `BENDER_GC_VERIFY` minor verifier
  (gc_verify.c) checks that every young object reachable from all roots was
  marked. The minor-skip note's shadow remembered-set audit becomes a gate.
  Mutants that drop each fixed barrier must make the verifier abort.
- **Nursery size.** With minor cost proportional to survivors plus
  remembered objects, the plain-fiber trigger becomes a fixed budget of
  2–4 MiB (Q5) instead of 8 MiB plus 96 B per live block. The reserve keeps
  that budget cache-warm, which removes the cold-page misses of 1.3.

---

## 8. Threads, lanes, `ev`

- **One VM per OS thread.** Each lane is a VM, and so is each `ev/thread`.
  The slab state, arena, reserve, orphans and mark cycle are per VM. Young
  pages never hold objects reachable from another VM.
  - Values cross VMs by marshal, which copies, or as threaded abstracts,
    which are refcounted off-heap and never young.
  - Procs do not migrate between lanes
    ([proc-lanes.md](proc-lanes.md) "Why not steal procs").
- **No atomics.** The fast path, refill, sweep and reserve are used by one
  thread only. Threaded-abstract refcounts are untouched.
- **ev fibers.** Plain `ev/go` fibers get young pages in Step 1 (4.4) and
  hand them over at death (6.7). Queued wakeups in the ev queues are roots,
  as today.
- **Step 4: proc fibers.**
  - `bender_sweep_proc_owned` and `bender_collect_process` walk the
    proc's chains.
  - Strict procs' young objects carry `BENDER_MEM_ISOLATED` at birth. The
    refill copies today's page stamping (`page->isolated`), and the fast
    path writes `memtype | YOUNG | ISOLATED` from a per-fiber birth-flags
    word.
  - The million-process gates (spawn, wave, density, rss-flat) decide
    whether each proc keeps a cursor or the shy threshold rises. A young page
    per class per proc would cost 4 KiB times the classes in use.

---

## 9. Arenas (Goose #7) and escape analysis (S5)

- **S5 (escape analysis, C#11).** S2's allocation-site model proves sites
  whose objects never escape.
  - **Objects removed entirely** (scalar replacement) never reach the
    allocator.
  - **Objects that escape only within a native region** are allocated young
    as usual and die in the nursery, which costs nothing per object at the
    sweep: dead pages reset in O(1).
  - **S5 can also prove "no safepoint between birth and last store"**,
    widening barrier elision (5.3).
  - **No stack allocation of GC objects.** The C stack is not scanned, and
    every object must sit on a page that `bender_slab_page_for` knows.
- **Scoped arenas (#7).** A scope that S5 proves non-escaping can take a
  *checkpoint*: for each class, retire the current cursor (write back and
  detach) so the scope starts on fresh young pages, and remember the chain
  heads. At scope exit, if no collection ran inside the scope (the VM
  collection counter is unchanged), every page linked after the checkpoint is
  reset in O(pages) with no marking. This is the G4 region idea for one
  lexical scope.
  - If a collection ran inside the scope, the fast exit is cancelled and
    the pages are left to ordinary minors. This is conservative and needs
    no further proof.
  - The chain structure of 4.1 is what makes "pages after the checkpoint"
    enumerable.
  - This is future work, gated on S5. Nothing in Steps 1–5 depends on it.

---

## 10. Expected effects (hypotheses to measure)

Times are for binarytrees 16 unless stated. Baselines are those of 1.2:
1.50 s interpreter, 1,566 ms native, 115 MiB.

| # | Hypothesis | After step | How it is measured |
|---|---|---|---|
| H1 | Fiber-minor sweep plus trim (≈ 58% of 216 ms ≈ 125 ms) falls to 40–60 ms. Marking is unchanged, plus at most 2% for the page counts | 1 | `gcstats :fiber-minor-ms`, a sample split as in 1.2, **identical** collection counts |
| H2 | Step 1 removes about 8–10 instructions per young allocation (the list link, `page->live`, the free-list test), ≈ 0.15 G of 24.9 G. Step 2 removes another 20–30 (four counter updates, the state and init checks, the isolated-bit test, the inline-array credit), ≈ 0.3–0.45 G | 1, 2 | instructions retired, paired |
| H3 | binarytrees −5 to −7% in Step 1 (sweep and trim about −4 to −6%, allocation about −1%) and −2 to −4% more in Step 2; merkletrees similar | 1, 2 | 7-round paired timing with the contamination guard |
| H4 | Peak RSS unchanged within ±5% in Steps 1–4; 40–60 MiB in Step 5 (live ≈ 22 MB, plus a 2–4 MiB nursery, plus promoted garbage paced by majors) | 1, 5 | `/usr/bin/time -l` peak RSS and `gcstats :max-rss` |
| H5 | Step 5 marking falls from about 100 ms to ≤ 30 ms on binarytrees; minors become survivor-proportional | 5 | `gcstats`, sample |
| H6 | lru and json-serde (tables) gain less: their dead tables still need individual deinit (Step 3 visit pages) | 3 | panel |
| H7 | Numeric rows (nbody, spectral-norm, fannkuch, mandelbrot, perf.ben rows) stay within noise: they barely allocate, and the only change on their path is the fast-path code | 1, 2 | panel; any slowdown above 1% must be explained by a cause or the step is rejected |
| H8 | The million-process paths are unchanged in Steps 1–3 (their routes are untouched) and are re-qualified in Step 4 | 1–4 | spawn/wave/density/rss-flat gates |
| H9 | After all steps, binarytrees still spends about 150–200 ms in GC and allocation, against Julia's 227 ms total; parity also needs S5 and records (C#2 step 10) | 5 | panel |

---

## 11. Staged plan

Every step is separately mergeable and default-on when merged (automatic, no
user flag). Each has a compile-time kill switch for differential testing
only, in the style of `BENDER_GC_ALLOC_FAST=0`. No new runtime environment
variable is added.

### Common gates (every step)

- `make test`, including `test-layout`, `test-gc-alloc-fast-parity` and
  `test-array-ensure`.
- All 23 `test/suite-gc-*` suites and `suite-process-heaps`, under
  `BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1` (plus
  `BENDER_GC_VERIFY_OLD_HOLDERS=1`), in both arena modes and in
  `BENDER_GC_SCOPED_MODE` default and `global`.
- `gcsetinterval` stress: `suite-gc-stress` and the suites rerun with
  `(gcsetinterval 1)` set by a wrapper.
- `make asan-arena`, and the ASan plus UBSan GC suites.
- `test-lanes-matrix`, `fibertest`, `make test-executors` with native
  executors, `test-callgraph-golden`, `test-callback-refresh`.
- Every `expected/perf` and extended-panel oracle on the plain and native
  arms.
- Paired timing on the whole panel. Peak RSS, `gcstats` and the pause
  histogram on binarytrees, merkletrees, lru and json-serde.
- A strong-tier independent review (GC change, AGENTS.md model rule).
- Builds on GCC and Clang (Linux) and MSVC (`build_win.bat`), x86-64 and
  arm64.

### Step 0 (optional, independent): hoist TLS reads out of the marker

- **Change.**
  - `bender_mark` and the per-type markers read `bender_gc_epoch`, `depth`
    and `bender_vm` through TLS on every call. On Darwin each read is a TLV
    thunk call (about 60 of the 80 `_tlv_get_addr` samples in 1.2).
  - Pass a mark-context pointer, or read the epoch once per drain into a
    local.
  - This is a behavior-preserving refactor.
- **Files.** `gc_mark.c` (688 lines; a local change that does not grow it),
  `gc_internal.h`.
- **Gates.** Common gates, plus byte-identical oracle outputs.
- **Expected** [H]: 1–2% on binarytrees on Darwin, ≈ 0 on Linux AOT
  (local-exec TLS).

### Step 1 (detailed): unlisted young pages, bulk reset, promotion in place

**Scope.**

- Plain fibers on the own route (4.4).
- Types ARRAY, TUPLE, STRUCT, STRING, FUNCTION and RECORD. An array with
  separate storage (spilled, or born above the inline maximum) sets
  `visit`.
- Full-trace minors.
- Per-object accounting unchanged (4.7), so **the GC schedule is
  identical**.

**Changes.**

1. **Page header to 64 B** (4.1). Narrow `dirty`, `mixed`, `isolated` and
   `cursor` to `uint8`. Move the HEAP_VERIFY recount off `dirty`. Add `owner_prev`, `marked`, `mark_cycle`, `kind` and
   `visit`. Static-assert the header size and the capacity table. This can
   land first as its own behavior-preserving commit (Step 1a), proven by
   byte-identical outputs and identical `gcstats`.
2. **Header bit** `BENDER_MEM_YOUNG` = 0x100 (gc.h), replacing the unused
   `BENDER_MEM_REACHABLE` and its plain macros. Static asserts against the
   type mask, the epoch mask, `DISABLED`, `ISOLATED` and every per-type
   flag (4.2).
3. **Birth.** The free-list pop stays first for eligible types (holes
   first, 4.7 (b)). Only when the class list is empty does the fast path
   (gc_alloc_fast.h:97–170) bump the young cursor, skipping the list link
   and `page->live++`. It writes `flags = type | BENDER_MEM_YOUNG` and
   `data.next = NULL`, and keeps every counter. `nursery_cur` keeps its name
   and meaning in Step 1: it is still a page pointer, and page->bump is
   still advanced per allocation, which the one-word cursor replaces in
   Step 2.
4. **Refill.** In `bender_slab_alloc`'s own-route branch (gc_alloc.c:200–330)
   a young-eligible requester:
   - takes a reserve page or claims a fresh one with `kind = YOUNG`;
   - links it as the chain head (`owner_prev` = old cursor page);
   - leaves it off `ss->pages[cls]`.
   Non-eligible types from the same fiber (tables, buffers and environments
   until Step 3) keep a separate listed own-route cursor array,
   `nursery_cur_listed[9]`, so owner-scoped reclamation of tables (lru,
   json-serde) is unchanged. That is a **temporary** fiber growth of 72 B
   for every fiber.
   - Step 3 admits the resource-owning types. The remaining non-eligible
     types (fibers, symbols, weak containers, funcdefs, threaded abstracts)
     are rare, and they then go through the shared cursor, as fibers already
     do today. At that point `nursery_cur_listed` is deleted, and the fiber
     is back to its current size.
   - **Alternative to measure in Step 1.** Send non-eligible own-route
     births through the shy cursor (listed, owner 0) from the start. There
     is no fiber growth, but those objects wait for global collections,
     which risks lru's RSS. Keep it if lru's peak RSS and time stay within
     the gates.
5. **Marking.** Add the page mark count inside `bender_gc_stamp`, only on a
   real epoch change, keyed by `bender_vm.gc_visit_cycle` (6.3).
   `bender_clear_all_reachable_bits` also walks young chains and orphans.
6. **Sweep.** A new young sweep (6.4) runs **before** the list sweep in
   every collection that sweeps, and promotes survivors with their stamp
   intact:
   - in `bender_collect_fiber_minor`, after `bender_gc_minor_sweep_begin`
     and before `bender_sweep_heaps_owned` (its own chains);
   - in `bender_collect_minor_body` (orphan chains only);
   - in the major, before `bender_sweep_heaps` (all census chains and
     orphans);
   - in teardown.
   Each is a one-line call at an existing site. The sweep does nothing while
   `gc_weak_lost` is set (6.6).
7. **Death and orphans** (6.7), via `bender_fiber_drop_cursors` and the
   retire path, with the hand-over placed before the small-fiber early
   return.
8. **Verification** (6.7). The HEAP_VERIFY young checks and totals, the
   reset-page recheck, and young enumeration in the `BENDER_GC_VERIFY` minor
   verifier and in `BENDER_PROC_VERIFY`.
9. **`gcstats`** (owner answer to Q3). `:blocks` includes young objects,
   as `block_count` does. Add `:listed-blocks`, `:young-pages`,
   `:young-resets`, `:young-promoted` and `:young-orphans`. The stats live
   in `gc_stats.c`.
10. **Typed barrier entries** with the young fast exit (5.3):
    `bender_gc_barrier_array`, `_table` and `_record`, called from
    `bender_putindex`, table put and record put. The generic
    `bender_gc_barrier` is unchanged.
11. **Incompatibility.** `#error` if `BENDER_NURSERY_PAGES` and young pages
    are both compiled in.

**New modules.** They sit beside the gc split modules, not inside them
(AGENTS.md), and are appended at the end of the amalgamation list:

| File | Contents | Target size |
|---|---|---:|
| `src/core/gc_young.h` | private interface: page kinds, chain helpers, sweep entry points, the eligibility table | < 150 |
| `src/core/gc_young_pages.c` | refill, reserve, chains, orphans, enumeration, death hand-over, teardown walk | < 450 |
| `src/core/gc_young_sweep.c` | the young sweep: reset, visit walk, promotion, block-count adjustment | < 400 |
| `src/core/gc_young_verify.c` | heap-verify checks and the reset recheck | < 250 |

**Local edits** in the existing modules (small, so allowed in place):

- `gc_internal.h`: the page struct;
- `gc.h`: the bit;
- `gc_alloc_fast.h`: birth;
- `gc_alloc.c`: the refill branch;
- `gc_collect_scoped.c`, `gc_collect.c`, `gc_sweep_heaps.c`,
  `gc_teardown.c`: call sites;
- `array.c`: spill and non-inline birth (`bender_array_impl`,
  `bender_array_ensure`) set `visit`;
- `gc_sweep_heaps.c`: `bender_clear_all_reachable_bits`, verifier totals;
- `gc_verify.c`, the proc verifier in `gc_collect_scoped.c`: young
  enumeration;
- `gc_barrier.c`, `value.c`, `table.c`, `record.c`: typed barrier entries;
- `gc_stats.c`.

**Build lists:** Makefile (`BENDER_CORE_SOURCES`, `BENDER_LOCAL_HEADERS`),
`meson.build` (`core_src`, `core_headers`), `src/boot/boot.ben`
(amalgamation, appended last), [gc-module-map.md](gc-module-map.md) (new
rows).

**New tests.**

- `test/suite-gc-young.ben`. All-dead tree pages are reset: `gcstats
  :young-resets` > 0, and RSS stays flat over 10⁶ dropped trees. Partial
  pages promote: survivors keep identity (`=` on stored references), content
  and pointer-keyed table lookups across 50 minors. It also covers:
  - a young object reachable only through another fiber's stack, and only
    through an `ev` queue wakeup;
  - a weak table whose keys are young objects, dropped and kept, across
    fiber minors, global minors and majors;
  - an inline array that spills while young, then dies (the backing must be
    freed; ASan);
  - fiber death with live young objects (orphans), then a major, including
    a fiber below the attach threshold;
  - **promoted survivors live through the very next list sweep**, in a
    fiber minor and in a major (the regression for review finding 1);
  - the same suite with `BENDER_GC_STAMP_LOG=0` and with a forced stamp-log
    overflow (finding 5);
  - an array born above the inline maximum, then dropped (no leak under
    ASan; finding 11);
  - a forced `gc_weak_lost` (test hook): young pages are untouched until
    the major (finding 8);
  - `(gcsetinterval 1)` throughout.
- `test/c/test-gc-young-pages.c`. Header layout and capacity asserts; the
  extent and `(top - 1) & mask` identity at empty, mid and full pages for
  every class; reset and promotion bookkeeping (`block_count`, `live`,
  chains); orphan hand-over; the HEAP_VERIFY checks on a corrupted fixture.
- **Mutants** (each must make a suite or a verifier fail):
  - reset a page whose `marked` > 0;
  - skip the mark count in the stamp;
  - drop the orphan hand-over;
  - promote without listing;
  - leave `BENDER_MEM_YOUNG` set on a listed object;
  - zero survivors' stamps in the young sweep, or run it after the list
    sweep;
  - count marks outside the epoch-change test;
  - skip young chains in `bender_clear_all_reachable_bits`;
  - reset a mixed young page in a scoped sweep.
- **Schedule parity.** On the whole panel, `gcstats` collection counts are
  identical to master, and every output is byte-identical.

**Expected** [H]: H1, the Step-1 part of H2 and H3; H4 unchanged.

**Risks.**

1. **A list-walking path that misses unlisted objects** (B5b's lesson).
   Mitigation: the scope is restricted to plain fibers; every collector
   entry is audited against the B5b list (retire, teardown, census, verify,
   narrow mode, proc); HEAP_VERIFY's young checks.
2. **An undercounted mark** would reset a live object.
   Mitigation: DISABLED types excluded; the HEAP_VERIFY recheck; the mutants.
3. **Weak aliasing.** Mitigation: the existing ordering, plus no young sweep
   at all while `gc_weak_lost`.
4. **Sweep ordering.** A promoted survivor freed by the list sweep is a
   use-after-free. Mitigation: the stamp-intact rule, its dedicated test and
   its mutant.
5. **A layout shift** before `run_vm` moving whole-program time
   (gc-module-map.md, "Build lists"). Mitigation: new modules appended at
   the end; `make test-layout`.

### Step 2: one-word cursor, per-page charging, exported native header

- **Change.**
  - `young_top[9]` replaces `nursery_cur[9]` in `BenderFiber`, at the same
    size and offset. `nursery_cur_listed[9]` stays until Step 3 removes it
    (Step 1, change 4).
  - The fast path of 4.6, and per-page charging (4.7).
  - `src/include/bender-native-alloc.h` with `BENDER_NATIVE_ALLOC_ABI` and
    the `native_init` check.
  - `bender_gcalloc_inline*` become wrappers over `bender_young_alloc`.
  - The inline-array credit is removed.
  - In ASan arena builds the fast path unpoisons the slot it hands out
    (`BENDER_SLAB_UNPOISON`, compiled out otherwise), as today's bump path
    does (review finding 13).
  - The young bump no longer waits for an empty free list: holes are left
    to the listed routes (owner answer to Q6).
    *Landed ahead of Step 2 as G4 (agent-implemented), bounded by the RSS
    gate:* the young route bumps before popping a hole only while that
    claims no fresh memory (the cursor page has room, or a reset page waits
    on the reserve; `bender_young_bump_now` in gc_young.h,
    `BENDER_GC_YOUNG_BUMP_FIRST=0` restores holes first). The unbounded
    form, which never let a young birth take a hole, measured json-serde
    peak RSS +43% (85.8 to 122.5 MB); the bounded form is at parity, with
    instructions −1.2% on binarytrees and −0.9% on merkletrees. By the time
    G4 ran, the G4 premise (≈12% of binarytrees time in the slow path) no
    longer held: binarytrees 16 makes 227k slow-path calls in all, 37k of
    them hole pops.
- **Landed (agent-implemented, with deviations).** `young_top[9]` replaced
  `nursery_cur[9]` in place; every listed own-route cursor, of any fiber, is
  `nursery_cur_listed[9]`. The young fast path is the bump plus header
  stores of `bender-native-alloc.h`; generated native code calls it for
  arrays of 1..8 elements through `NfCtx.ytop` (frame ABI version 2), with no
  TLS access, and falls back to the constructor. **Accounting deviates from
  per-page charging:** charging whole slots would have dropped the
  inline-array credit (which keeps the minor count of 2- and 4-slot trees)
  and charged `bender_array_n` and records their slot rather than their
  header or size, moving minors and majors. Instead each birth records the
  difference as a per-fiber credit (`young_credit_minor/_major`), and
  `bender_young_sync` charges a fiber's cursor pages exactly (bytes, blocks,
  minus the credits) when a cursor leaves its page, at hand-over and before
  every chain walk. The schedule is Step 1's at page granularity. Register
  caching of `top` across several births (variant D of 1.4) is not done: the
  generated code reloads `ytop[cls]` at every birth, since every allocating
  op is followed by `nf_gate`, which may reset or detach the cursor. See
  gc-module-map.md, "Young pages, Step 2".
  *Measured (agent-run, 2026-12-14, base `master` `d3878098a`, both built
  with `NATIVE_EXECUTORS=1`, instructions retired, minimum of 3):* native
  binarytrees 16 15.06 G to 12.90 G (−14.3%), merkletrees 16 16.73 G to
  14.73 G (−12.0%), lru −0.8%, json-serde −0.4%, the other extended rows and
  perf.ben (native and interpreter) within ±0.1%. Peak RSS: trees +1.4% and
  +1.8%, everything else within run-to-run noise. The interpreter's
  binarytrees 16 runs the same 10 fiber minors and 3 majors as the base.
  In the native profile the out-of-line `bender_gcalloc_inline_charge`
  (about 9% self time at the base) is gone, and the remaining
  `_tlv_get_addr` samples come from the marker (Step 0).
- **Files.**
  - New: `src/core/gc_young_alloc.h` and `src/include/bender-native-alloc.h`.
  - Edited: `gc_alloc_fast.h` (shrinks), `array.c`, `bender.h` (the fiber
    field), the native init in `native_registry.c` or its successor, and the
    build lists, including install headers.
- **Tests.**
  - `test-gc-alloc-fast-parity` regenerated: the fast and slow paths must
    produce the same heap census.
  - A C test of the cursor arithmetic under register caching: a generated-C
    fixture keeps `top` in a local across 10⁶ allocations and flushes at a
    forced safepoint.
  - The native ABI mismatch test (fail closed).
  - Schedule changes are expected. The gate (owner answer to Q2) is the
    **major count**: on the panel and on the 1M spawn and wave runs it must
    not rise, and RSS and time must stay within the common gates.
- **Risks.** The fiber layout change is visible to C code that reads
  `BenderFiber` fields (public struct). Accounting drift could move majors:
  measure the major count on the 1M spawn and wave panels
  (nursery-c2-trigger-trace.md showed how sensitive they are).

### Step 3 (G2): resource-owning types and minor-time finalizers

- **Change.**
  - Admit TABLE, FUNCENV, plain ABSTRACT (and BUFFER after the DISABLED
    audit) onto young pages with `visit` set at birth.
  - Minor finalization chain (6.5); `bender_weak_doomed` includes plain
    abstracts.
  - Listed plain abstracts are also finalized at full-trace minors.
  - The remaining non-eligible types go through the shared cursor, and
    `nursery_cur_listed[9]` is deleted from `BenderFiber`.
- **Files.** `gc_young_sweep.c`; a new `gc_minor_final.c` (the chain and its
  drain, < 250 lines); local edits in `gc_sweep.c` (the abstract exception at
  :339–341) and `gc_minor_reclaim.c` (the doomed test).
- **Tests.**
  - `test/suite-gc-minor-final.ben`: a counting finalizer runs once, after
    unreachability and after its weak entries are gone.
  - A finalizer that allocates, and one that calls `gccollect` (a no-op).
  - A finalizer that raises inside its own `try` (supported) and past the
    boundary (fatal, as today).
  - Exit finalization of young abstracts; threaded abstracts untouched.
  - `test-gc-reentrant` extended to minor-time finalizers.
  - ASan on a finalizer reading its payload.
- **Risks.** Extensions whose finalizers assume major-time context.
  Mitigation: the owner decision (Q1); the per-type opt-out (an abstract
  type registered through `bender_abstract_finalize_at_major(type)`, a new
  API call, so the public `BenderAbstractType` layout does not change, keeps
  quarantine-until-major); the documented rule; the same
  `gc_active` guard.

**Order (owner answer to Q9): Step 5 runs before Step 4.** The allocation
rows need Steps 1, 2 and 5; procs follow.

### Step 4: proc and strict fibers

- **Change.** Proc fibers and strict procs get young pages:
  - `bender_sweep_proc_owned` and `bender_collect_process` walk their chains;
  - the birth-flags word carries ISOLATED;
  - the export rule is unchanged.
- **Tests.** `suite-process-heaps`, `suite-gc-strict-slot-reuse`,
  `test-gc-proc-minor-no-candidates`, the P3.3 export tests, and the
  million-process gates (spawn-exit scaling, wave 1M, density, rss-flat).
- **Risk.** Per-proc memory, when each proc holds a young page per class.
  Raise the shy threshold for proc fibers if that is what the measurement
  says.

### Step 5: generational marking and a small nursery

*Commit-sized plan (5.0–5.7), verifiers, mutants and kill criteria:
[gc-generational-step5-design.md](gc-generational-step5-design.md)
sections 6 and 8.*

- **Change.** As described in 7.2:
  - the sticky old bit, the remembered log and the always-scan lists;
  - the barrier fixes;
  - the public write barrier (Q4);
  - one aging minor (6.8);
  - a fixed nursery budget (Q5);
  - promotion pacing at fiber minors.
- **Files.** New: `gc_remember.c` (the log and always-scan lists),
  `gc_young_age.c`. Edits: `gc_barrier.c`, `vm.c` (scratch tuple, upvalue
  set), `fiber.c` (env detach), `tools/loop-executor.ben` (`mkscr`),
  `gc_mark.c` (the old-bit stop), `vm_gc_gate_impl.h` (the trigger).
- **Tests.** The minor-skip note's section 4 test plan:
  - per-store-path old-to-young cases, each failing under a
    dropped-barrier mutant;
  - the shadow remembered-set audit at zero;
  - the `gcskip-hole` repro;
  - `BENDER_GC_VERIFY` across all suites;
  - a fragmentation and RSS panel.
- **Risk.** High: an incomplete barrier is a use-after-free. This step needs
  a strong-tier design review before implementation, and the verifier must
  be green on every suite.

### Step 6: retire the `BENDER_NURSERY_PAGES` scaffold

- Remove `gc_nursery_pages.c`, `gc_nursery_unlisted.c`, the ticket and
  lifecycle headers, their hooks in `gc_alloc.c`, `gc_internal.h` and
  `gc_alloc_fast.h`, and their C tests.
- Keep the mark-completeness oracle (`gc_nursery.c`/`gc_nursery_census.c`)
  if it still serves as a verifier.
- Owner question Q7. Behavior-preserving for default builds, which never
  compile the scaffold in.

---

## 12. Cross-platform and "automatic"

- **Automatic.** Default on at each step's merge, with no user-facing flag.
  Kill switches are compile-time and for differential tests only.
- **Portability.**
  - The page arithmetic `(top - 1) & ~0xFFF` and the header layout are plain
    C99 with `_Static_assert` (already used).
  - `BENDER_FORCE_INLINE` maps to `__attribute__((always_inline))` or
    `__forceinline` (the macro set in gc_alloc_fast.h:90–96).
  - `BENDER_UNLIKELY` falls back to a no-op on MSVC.
  - No atomics, no OS calls on the fast path.
- **Windows.** Arena decommit on trim (gc_slab.c:256–261) is unaffected:
  reserve pages are never trimmed while in the reserve, and young pages are
  never on the trim list.
- **32-bit targets.** The arena is compiled out there. Pointers are 4 B, so
  the header is smaller, and the static asserts are written in terms of
  `sizeof`. If a capacity changes there, the assert names the target, and the
  class table is fixed or the young pages are disabled for that target. Young
  pages do not depend on NaN-boxing.
- **TLS model.** The native fast path avoids TLS entirely (4.5). For a
  shared `libbender.so` on Linux, building the runtime with
  `-ftls-model=initial-exec` would make the VM path's `bender_vm` access one
  GOT load. That is a separate build question, Q8.

---

## 13. Owner decisions (answered 2026-12-13, taking the reviewer's recommendations)

| Question | Answer | Where it lands |
|---|---|---|
| Q1. Plain-abstract finalizers at minors (G2) | **Yes**, after Step 1 has run green, with an opt-out property on the abstract type | Step 3; opt-out through `bender_abstract_finalize_at_major(type)`, so the struct layout does not change |
| Q2. Per-page charging | **Yes, in Step 2**, gated on major counts | Step 2 tests |
| Q3. `gcstats :blocks` | **Keep `:blocks` including young objects**; add `:listed-blocks` and `:young-*` keys | Step 1, change 9 |
| Q4. Public write barrier | **Yes**: a public `bender_gc_write_barrier`, plus an in-tree audit of raw stores before Step 5 | Step 5 prerequisite |
| Q5. Nursery size in Step 5 | **Fixed 2–4 MiB** | Step 5 |
| Q6. Old-page hole reuse | **Through the listed free-list pop in Steps 1–4**; hole allocation in the sticky-mark-bits style is not planned | Step 1 (holes first), Step 2 (holes left to the listed routes) |
| Q7. Retire the `BENDER_NURSERY_PAGES` scaffold | **Yes**, once Step 1 has been the default for a cycle | Step 6 |
| Q8. `-ftls-model=initial-exec` for `libbender.so` | **Yes, low priority** | a separate build change |
| Q9. Order of Steps 4 and 5 | **Step 5 before Step 4** | section 11 |

No owner question is open. Questions that come up during implementation go
to the coordinator.

---

## 14. Independent review: disposition

An independent review of revision `a3ccea7a8` approved Step 1 with changes.
This table records each finding and how this revision handles it.

| # | Severity | Finding | Disposition | Where |
|---|---|---|---|---|
| 1 | Critical | The list sweep would free promoted survivors (unstamped objects on a sweepable page). Majors must also sweep young chains before fibers die | **Accepted.** The young sweep runs first and pushes survivors with their stamp intact; the list sweep zeroes the stamp. Majors sweep young chains before the globals sweep | 6.4, 6.7, Step 1 change 6, test and mutant |
| 2 | Critical | Header bits 16–31 are in use (record ids; array, buffer, table and fiber flags) | **Accepted.** `BENDER_MEM_YOUNG` = 0x100, the unused `BENDER_MEM_REACHABLE`. Step 5's bits come from narrowing the epoch mask to 0x7800 and the type mask to 0x1F. Static asserts against every per-type flag | 4.2, Step 1 change 2 |
| 3 | High | Page mark counts over-count (`bender_mark_string`, re-marked deferred roots) | **Accepted.** Count only on a real epoch change inside `bender_gc_stamp`. `page->live` comes from the promotion walk's own count. The cycle id is `gc_visit_cycle`, which `bender_gc_epoch_next` bumps | 6.3, 6.4 |
| 4 | High | Global minors do not sweep fiber lists | **Accepted.** Global minors sweep orphan chains only; majors and teardown walk census chains. Section 2 corrected | 2, 6.4 table, 6.7 |
| 5 | High | `bender_clear_all_reachable_bits` misses unlisted objects (major pre-clear, log overflow, `BENDER_GC_STAMP_LOG=0`) | **Accepted.** It now walks young chains and orphans, rather than young pages being turned off without the log | 6.3, Step 1 change 5, tests |
| 6 | High | The schedule is not identical: promotion counting, hole reuse, verifier totals | **Accepted, all three.** (a) No `bender_gc_promoted` for promotion in place before Step 5. (b) Holes first in Step 1. (c) Young objects count in `block_count` and in the verifier totals | 4.7, 6.7, Step 1 change 3 |
| 7 | High | The verifiers must walk young chains and orphans | **Accepted** | 6.7, Step 1 change 8 |
| 8 | Medium | Weak-registry overflow: promotion frees dead slots, which entries could then alias | **Accepted.** Young pages are left untouched until a major | 6.6, test |
| 9 | Medium | The barrier's container is not always a GC header (ev.c:5214, 5222) | **Accepted.** The fast exit lives in typed entry points | 5.3, 7.1, Step 1 change 10 |
| 10 | Medium | A scoped sweep must never reset a mixed young page | **Accepted.** Mixed or foreign young pages are promoted | 6.4, mutant |
| 11 | Medium | Arrays born above the inline maximum own separate storage from birth | **Accepted.** `visit` is set at birth in `bender_array_impl` and `bender_array_ensure` | 4.3, test |
| 12 | Medium | The reserve cap was too large | **Accepted.** A fixed 128 pages, tuned within 64–256; the rest is poisoned and returned to the arena | 4.1 |
| 13 | Low | Arena-off fallback pages and `slab_free_pages`; the `int8` `dirty` recount; marker cost budget; ASan unpoison in Step 2; inconsistent cursor rule after a reset; hand-over before the early return in the retire path; a promoted cursor must clear `page->cursor`; page mask from `BENDER_SLAB_PAGE_SIZE` | **Accepted, all.** Fallback pages get directory entries and are freed at teardown. The flags become `uint8`, with the recount moved to a local. Marker cost stays within 2% of marking time. The fast path unpoisons. One cursor rule: a reset keeps the cursor, a promotion detaches it. The hand-over is moved. `page->cursor = 0` on promotion. The mask is derived | 4.1, 4.5, 6.3, 6.4, 6.7, Step 2 |
| — | Measured | H2 was overstated about 3×; the realistic Step 1 gain is about 5–7%, and only with 6a and 6b | **Accepted.** The summary and H1–H3 are re-derived. Step 1 removes 8–10 instructions per allocation (≈ 0.15 G). Sweep plus trim falls from 125 ms to 40–60 ms, not lower, because the list still holds roughly the live set plus objects born in holes. binarytrees: −5 to −7% in Step 1, then −2 to −4% more in Step 2 | 0, 10 |

No finding was rejected.

---

## Appendix: prototypes and reproduction

All scratch, AI-authored, outside the repository.

- **Build.** `make -C /private/tmp/bender-gcn -j8` (this worktree, `-O2 -g`).
- **Statistics run.** `/private/tmp/gcn-probe/bt-stats.ben`: binarytrees with
  `(pp (gcstats))` before exit. Run it with
  `BENDER_NO_PROFILE=1 BENDER_LANES=0 BENDER_JIT=off /usr/bin/time -l build/bender bt-stats.ben 16`.
- **Profile.** `sample <pid> 30 1` over `binarytrees.ben 18`; output
  `/private/tmp/gcn-probe/bt18.sample`. Inlined frames were resolved with
  `atos -i -o build/bender -l <load address>`.
- **P1 bump-first.** `/private/tmp/gcn-probe/p1`, a `git archive HEAD` copy
  patched in `src/core/gc_alloc_fast.h` (the free-list test applies only to
  strict fibers) and `src/core/gc_alloc.c` (no pop on the own route), built
  with `CFLAGS="-O2 -g -DGCN_BUMP_FIRST"`. Paired driver:
  `/private/tmp/gcn-probe/ab.sh A B rounds program args`.
- **P2 microbenchmark.** `/private/tmp/gcn-probe/allocbench.c`. Build with
  `clang -O2`. Run `allocbench 16 100` for timings, or `allocbench 16 100 X`
  for one variant X under `/usr/bin/time -l`, which gives instructions.
- **Host.** Apple Silicon, macOS (Darwin 25.6), Apple clang, 12 cores. Load
  average 3.8–6.4 during the binarytrees runs and the first microbenchmark
  runs, and 20–34 during the TLS loop (discarded).

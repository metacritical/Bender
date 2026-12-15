# G1 Step 5: generational marking with a sticky old bit (implementable design)

AI-authored design note (agent-written, design only; no code, builds or
benchmarks were run for it). It turns the Step 5 sketch scattered over
[gc-nursery-design.md](gc-nursery-design.md) (sections 0, 4.2 "Step 5 bits",
4.3, 4.7, 5.3, 6.8, 7.2, 11 "Step 5", 14) into a design an implementer can
follow commit by commit. It is grounded in `master` at `f4130522f`, after
Step 2 and Goose #13 landed: per-class `young_top`, page-exact accounting
through `bender_young_sync`, the inline native bump through `NfCtx.ytop`
(`src/include/bender-native-alloc.h`), and the typed barrier entries with the
young fast exit (`src/core/gc_young_pages.c`:414–467) in front of the generic
barrier (`src/core/gc_barrier.c`:86–319). File and line references are to that
commit. The module layout is in [gc-module-map.md](gc-module-map.md).

The owner's decisions recorded in gc-nursery-design.md section 13 stand:
Q4 (a public write barrier plus an in-tree audit of raw stores), Q5 (a fixed
2–4 MiB nursery), Q9 (Step 5 before Step 4). The bypass inventory of
[gc-generational-minor-skip-design.md](gc-generational-minor-skip-design.md)
section 2.4 is this design's prerequisite checklist; section 2 below closes
each item.

Tags: [C] read from the code at `f4130522f`; [D] derived; [E] estimate to be
measured; [M] measured earlier by another note (cited).

---

## 0. Summary of the decisions

1. **Bits** (section 1). `BENDER_MEM_OLD` = 0x8000 (bit 15, freed by narrowing
   the epoch mask from 0xF800 to 0x7800; no epoch value ever sets it today).
   `BENDER_MEM_REMEMBERED` = 0x80 and `BENDER_MEM_AGED` = 0x40 come from
   narrowing the type mask from 0xFF to 0x1F (19 types, largest value 18).
   Bit 0x20 stays reserved. The public `bender_abstract_is_record` changes its
   mask from 0xFF to 0x1F. That is an inline-header change, so the native ABI
   is bumped.
2. **The generation is per object, not per page.** An object is *old* iff
   `BENDER_MEM_OLD` is set. Page `age`/`dirty` (Phase 2b-iii, inert today) is
   no longer the generation. Old objects leave their owner's heap lists for
   two per-VM **old lists** that only majors and teardown walk.
3. **Invariant G** (the one rule everything else serves): *every old object
   that holds a reference to a non-old heap object has `REMEMBERED` set and is
   in the remembered log.* Barriers, promotion, the end-of-minor filter and
   the major rebuild maintain it. Sections 3–4 give the soundness argument.
4. **Barrier** (section 2). The test is header-only: container `OLD` and not
   `REMEMBERED`, and value non-immediate and not `OLD`. Young containers keep
   today's path and cost nothing extra. The test lives in the typed entries;
   every GC-header caller of the generic entry moves to a typed entry. The
   known bypasses (scratch tuple VM and native, `JOP_SET_UPVALUE` detached
   branch, `fiber->env->proto`, `bender_gc_touch`) are fixed. A public
   `bender_gc_write_barrier` is added.
5. **Remembered set** (section 3). It is a per-VM vector of `BenderGCObject *`,
   deduplicated by the `REMEMBERED` bit. If it overflows or a grow fails, the
   next collection, minor entry points included, runs as a major, and that
   major's rebuild sets or clears `REMEMBERED` on every old object, so it is
   authoritative. Never-old classes (fibers,
   abstracts, weak containers, on-stack environments, threaded abstracts,
   DISABLED objects, proc and strict objects in Step 5) are never tenured.
   An old holder of such an object therefore stays remembered for as long as
   it holds it.
6. **Minors** (section 4). Roots plus a trace of every remembered object's
   children. The marker returns at any `OLD` header before stamping it.
   Survivors are tenured on their **second** survival: young pages through
   one aging minor (the page stays young and is not allocated into), listed
   objects through the `AGED` bit. Newly tenured reference holders are logged.
   An end-of-minor filter drops every log entry whose children are all old.
   Minors never free old objects.
7. **Majors** trace everything (the `OLD` stop is off). They tenure every
   tenurable survivor, free dead old objects from the old lists, drop the log
   at the start and rebuild it at the end with one pass over the old lists.
8. **Trigger** (section 5). For plain fibers, the trigger term
   `8 MiB + 96 B × gc_minor_blocks` becomes `3 MiB + 96 B × gc_minor_work`,
   where `gc_minor_work` is what the fiber's last minor actually traced
   (stamps plus remembered children). Promotion pacing
   (`bender_gc_promotion_due`) is checked at fiber minors too, and tenuring
   feeds it. Target peak RSS: binarytrees from about 121 MB to 45–60 MB,
   merkletrees from about 157 MB to 60–80 MB [E].
9. **Verification** (section 6). V1 checks invariant G directly: it walks the
   old lists at every minor start under `BENDER_GC_VERIFY`. V2 is a shadow
   full trace that asserts every reachable non-old object was marked, under
   `BENDER_GC_VERIFY_OLD_HOLDERS`. Both existing verify switches are reused,
   so there are no new environment flags. There is one mutant per fixed
   store path and per maintenance rule, and a compile-time kill switch
   `BENDER_GC_GENERATIONAL=0`.
10. **Staged plan** (section 8). Seven commit-sized steps. The first three are
    behavior-preserving (inert bits, barrier fixes, the log). Only 5.4
    changes what minors do.

---

## 1. Header bit assignment

### 1.1 The 19 memory types [C]

`enum BenderMemoryType` (`src/core/gc.h`:63–88):

| Value | Type | Value | Type |
|---:|---|---:|---|
| 0 | NONE | 10 | ABSTRACT |
| 1 | STRING | 11 | FUNCENV |
| 2 | SYMBOL | 12 | FUNCDEF |
| 3 | ARRAY | 13 | THREADED_ABSTRACT |
| 4 | TUPLE | 14 | RECORD (public as `BENDER_RECORD_MEMTYPE`, bender.h:2595) |
| 5 | TABLE | 15 | TABLE_WEAKK |
| 6 | STRUCT | 16 | TABLE_WEAKV |
| 7 | FIBER | 17 | TABLE_WEAKKV |
| 8 | BUFFER | 18 | ARRAY_WEAK |
| 9 | FUNCTION | | |

The largest value is 18, so five bits (0x1F) hold every type with 13 values to
spare. `type >= BENDER_MEMORY_TABLE_WEAKK` means "weak" in several places. A
static assert already pins RECORD below TABLE_WEAKK (gc.h:92).

### 1.2 Current use of `BenderGCObject.flags` [C]

| Bits | Mask | Use today |
|---|---|---|
| 0–7 | 0xFF (`BENDER_MEM_TYPEBITS`) | memory type; only bits 0–4 ever set |
| 8 | 0x100 | `BENDER_MEM_YOUNG` (the former REACHABLE bit), gc.h:47 |
| 9 | 0x200 | `BENDER_MEM_DISABLED` (non-GC buffer views, buffer.c:58, 768; native_format_fusion.c:124) |
| 10 | 0x400 | `BENDER_MEM_ISOLATED` (strict heaps), gc.h:54 |
| 11–14 | 0x7800 | epoch stamp, values 1–15 (`bender_gc_epoch_next`, gc.c:205–206, `% 15 + 1`) |
| 15 | (inside 0xF800) | covered by `BENDER_MEM_EPOCH_MASK` but **never set**: 15 << 11 = 0x7800 |
| 16+ | per type | ARRAY `INLINE8` 0x10000 (util.h:326), `INLINE` 0x20000 (array_cells.h:28); BUFFER `NO_REALLOC` 0x10000; TABLE `STACK` 0x10000 (table.c:33); TUPLE `BRACKETCTOR` 0x10000; FUNCTION `BENDER_FUNCFLAG_TRACE` 0x10000; FIBER ev GC flags 0x1000000–0x4000000 (fiber.h:61–63); RECORD descriptor id in bits 16–31 (record.c:56, record.h:94 `>> 16`) |

Bits 16–31 are not usable: records use all of them.

### 1.3 Assignment

| Bit | Mask | Name | Meaning |
|---|---|---|---|
| 15 | 0x8000 | `BENDER_MEM_OLD` | sticky: tenured; set once, cleared only when the slot is freed (flags := NONE) or reborn (flags := type) |
| 7 | 0x80 | `BENDER_MEM_REMEMBERED` | transient: the object is in the remembered log. Implies `OLD` |
| 6 | 0x40 | `BENDER_MEM_AGED` | transient: a **listed** non-old object has survived one minor. Never set on a young-page object (those age by page) |
| 5 | 0x20 | reserved | for Step 4 (for example a per-proc log tag) or a later GC bit |

- `BENDER_MEM_EPOCH_MASK` becomes 0x7800 and `BENDER_MEM_TYPEBITS` becomes
  0x1F.
- **Why OLD is bit 15 and not in the type byte.** It is the sticky bit, so it
  is the one most likely to be seen by code that still masks with 0xFF (a
  stale extension binary, a missed site). The transient bits have the shorter
  exposure window.
- **Why the type byte must shrink at all.** A second free low bit is needed
  for dedupe, and bits 16–31 are taken by records. The alternative, deduping
  by page cards, was weighed in R1 (section 10: header bit).

### 1.4 Every place that reads or writes the type and epoch bits

**Must change in commit 5.0 (behavior-preserving, since nothing sets the new
bits yet):**

| Site | Today | Change |
|---|---|---|
| `src/core/gc.h`:41 | `BENDER_MEM_TYPEBITS 0xFF` | 0x1F |
| `src/core/gc.h`:56–57 | `bender_gc_settype` / `bender_gc_type` use a literal 0xFF | use `BENDER_MEM_TYPEBITS` |
| `src/core/gc.h`:59 | `BENDER_MEM_EPOCH_MASK 0xF800` | 0x7800. Every epoch clear (`&= ~BENDER_MEM_EPOCH_MASK`: gc_sweep_heaps.c:144, 156; gc_young_pages.c:354; gc_young_sweep.c:124; gc_collect_scoped.c:159; the stamp in gc_internal.h:520–544) then preserves OLD with no edit. **With the old mask, every one of them would clear OLD.** |
| `src/include/bender.h`:2618 | `bender_abstract_is_record`: `& 0xFF` | `& BENDER_GC_TYPE_MASK` (new public constant, 0x1F). It is inline, so extension binaries compiled against the old header misclassify a record that carries REMEMBERED or AGED. Hence the ABI bump in 1.5 |
| `src/include/bender-native-alloc.h`:43–44 | `BENDER_NA_MEM_YOUNG` and others | add `BENDER_NA_MEM_OLD 0x8000` and `BENDER_NA_MEM_REMEMBERED 0x80`, checked by static asserts in gc_young_pages.c beside the existing ones |
| `src/core/gc_young_pages.c`:54–55 | asserts YOUNG is disjoint from type and epoch | add the same for OLD, REMEMBERED and AGED against TYPEBITS, EPOCH, YOUNG, DISABLED, ISOLATED and every per-type flag in 1.2. Also assert `BENDER_MEMORY_ARRAY_WEAK <= BENDER_MEM_TYPEBITS` |

Every `flags & BENDER_MEM_TYPEBITS` site (gc_nursery_unlisted.c:38,
gc_teardown.c:200, gc_census.c:240, gc_nursery_lifecycle.h:105, 113,
gc_young_verify.c:59, 101, 103, gc_young_sweep.c:126, debug.c:77,
marsh.c:506, proc.c:612, gc_mark.c:224, gc_nursery_census.c:44, 69,
gc_minor_reclaim.c:145, 152, value.c:77, abstract.c:352, 370, gc_verify.c:112,
gc_sweep.c:75, 86, 103, 105) is correct after the macro changes. The commit
must re-run `grep -rn 'flags *& *0xFF\|0xFF *& ' src tools` and convert any
literal that reads a GC header. At `f4130522f` the only GC-header literals are
gc.h:56–57 and bender.h:2618. The parse.c hits are parser state, not GC
headers.

**Writers of the whole word** (each clears the new bits, which is what is
wanted): birth `mem->flags = type` (gc_barrier.c:357, gc_alloc_fast.h:176,
`bender_native_young_header`); release `flags = BENDER_MEMORY_NONE`
(gc_young_sweep.c:141 and the listed release); `abstract.c`:141 (threaded,
never old); non-GC headers (buffer.c:58, 768; table.c:52 `STACK`;
native_format_fusion.c:124), which are never on a list. The per-type writers
(array.c:53, 124, 222, 551, 564; record.c:56; corelib.c:678, 688) use `|=` or
`&= ~flag` and preserve the GC bits.

**New readers and writers of OLD, REMEMBERED and AGED**, all added by this
design:

- OLD written by tenure only: the young promotion walk (gc_young_sweep.c) and
  the listed tenure in `bender_sweep_list` (gc_sweep.c:284).
- OLD read by the marker entries (gc_mark.c), the typed barrier entries,
  `bender_gc_touch`, `bender_weak_doomed`, the old-list sweep, teardown, the
  census, `gcstats` and `debug/page-info` walkers, and the verifiers.
- REMEMBERED written by `bender_gc_remember` (set), the end-of-minor filter
  (clear) and the major log drop (clear). It is read by the barrier and the
  verifiers.
- AGED is written and read only by `bender_sweep_list` at minors and cleared
  at tenure.

### 1.5 ABI

- `BENDER_NATIVE_ALLOC_ABI` goes from 1 to 2 and `BENDER_NATIVE_FRAME_VERSION`
  from 2 to 3. Native code generated against the old header has no `mkscr`
  barrier (2.3), so it must be refused.
- **The version bump alone does not refuse it** (review finding 4).
  - Generated code passes the header macro (tools/native-gen.ben:107 emits
    `BENDER_NATIVE_FRAME_VERSION`), so a stale `.c` file recompiled against
    the new header simply adopts the new version.
  - The loop-executor `mkscr` path never goes through
    `bender_native_frame_enter`.
- **Fail closed in two ways:**
  1. The generator emits a literal guard into every generated file:
     `#if BENDER_NATIVE_ALLOC_ABI != 2u` / `#error "regenerate: native alloc ABI changed"` / `#endif`.
     The `2u` is a literal written by the generator, not the macro.
  2. Commit 5.2 regenerates the tracked generated C that contains the
     unbarriered `mkscr` loop:
     - `test/tools/stage0-real-fixture/generated.c`;
     - `bench/results/current-game-aot-pgo-66192cee/.../native.c`.

     The 5.2 grep for the old loop text over all tracked `.c` files must come
     back empty.
- The public header change (`BENDER_GC_TYPE_MASK`, `bender_gc_write_barrier`)
  is additive except for the inline mask. The project has no external
  extension users of records today (records are agent-implemented and new),
  so the inline change is accepted. Open question R2 asks the reviewer to
  confirm.

---

## 2. The write barrier

### 2.1 The test

```c
/* src/core/gc_gen_barrier.h (new, private, inline). c is a GC header. */
static BENDER_FORCE_INLINE void bender_gc_gen_barrier(BenderGCObject *c, Bender v) {
    int32_t cf = c->flags;
    if (BENDER_LIKELY((cf & (BENDER_MEM_OLD | BENDER_MEM_REMEMBERED)) != BENDER_MEM_OLD))
        return;                                   /* young, listed-young, or already logged */
    BenderGCObject *vh = bender_gc_value_header(v);  /* NULL for immediates */
    if (NULL != vh && !(vh->flags & BENDER_MEM_OLD))
        bender_gc_remember(c);                    /* out of line: append + set bit */
}
```

- `bender_gc_value_header` is the type switch that `bender_young_same_owner`
  (gc_young_pages.c:422–434) and the verifier (gc_verify.c:38–75) already
  contain. It moves into gc_gen_barrier.h and is shared by all three. Tuples
  and structs use their head and strings their string head. Abstracts use
  `bender_abstract_gcobject`, and records go through that path. FIBER is
  included: a fiber is a heap object and is never old.
- **Why the value is tested, not just the container.** Without the value
  test, every store of an old value (for example an LRU table updating
  entries that point at old values) would log the table. The filter would
  then rescan the whole table at the next minor and drop it again, for
  nothing. The value's header is one load, usually in cache: the value was
  just computed or allocated.
- **Order inside the typed entries.** The young same-owner exit stays first,
  since it tests `c->flags & YOUNG`, and a young container is never old. The
  generational test comes second, then the existing generic tail (strict
  export, page dirty, xfb). The generational test does not replace the xfb
  record: cross-owner bookkeeping is orthogonal to the generation (3.6).

### 2.2 Fast-path cost [D]

| Container | Extra work per store |
|---|---|
| Young (page-born, the tree rows' stores) | none: the existing YOUNG exit returns first |
| Listed, not old | one AND+compare on the `flags` word already loaded for the YOUNG test |
| Old and already remembered | the same single test |
| Old, not remembered, old value | plus one value-header load and test |
| Old, not remembered, young value | plus the out-of-line `bender_gc_remember` (once per holder per minor cycle) |

The fast path needs no TLS. The slab state is read only inside
`bender_gc_remember`. The generic tail's `bender_vm.slab_state` read is
unchanged. Budget: lru and json-serde (table-heavy) within +0.5%
instructions, tree rows within noise (kill criterion K4).

### 2.3 Every store path

**Already barriered, which inherit the test through the typed entries [C]:**

| Path | Site | Entry |
|---|---|---|
| `bender_array_push`, bulk push, fill, insert, concat | array.c:263, 336, 377, 505 | `bender_gc_barrier_array` |
| `bender_put` / `bender_putindex` (VM `JOP_PUT*`) | value.c:772–773, 825–826 | `bender_gc_barrier_array(_value)` |
| native array fast put (non-immediate) | value.c:917 (`bender_native_array_put_fast`) | `bender_gc_barrier_array_value` |
| native inline array put (immediates only) | bender-native-inline.h:185–196 | none needed: immediates are never heap references |
| `bender_table_put`, no-overwrite, merge | table.c:468–469, 485–486, 537–538 | `bender_gc_barrier_table` |
| `bender_native_table_put_fast`, `_probe` | table.c:389–390 (`native_table_put_fast_impl`) | `bender_gc_barrier_table` |
| record `:value` stores (VM and native through `bender_record_fast_store`) | record_fast.h:35 | `bender_gc_barrier_record_value`, plus `bender_record_barrier_large` for malloc records |

**Generic-entry callers with a real GC header, which move to a typed entry
(or a new `bender_gc_barrier_object(BenderGCObject *, Bender)`) in commit
5.1:**

| Site | Container |
|---|---|
| table.c:679 (`table/setproto`) | table |
| native_spec.c:113–117 (`bender_native_table_kv_set`) | table |
| vm.c:1538, 1630, 1662, 1836 (PGO profile arrays) | array |
| native_array_scan.c:96 (`bender_gc_barrier_value(a, val)`) | array |

**The generic entry keeps no generational test.** Its remaining callers,
ev.c:5214 and 5222, pass a thread-handle *payload*, not a GC header (review
finding 9 of the nursery note). That is sound because abstracts are never old
in Step 5 (3.4). If abstracts ever become tenurable (decision R4: not in Step 5),
these two sites must pass `bender_abstract_gcobject(h)`.

**Bypasses closed in commit 5.1** (minor-skip note 2.4 items 1–9):

| # | Path | Fix |
|---|---|---|
| 1 | `JOP_MAKE_SCRATCH_TUPLE` reuse (vm.c:3278–3297): `memcpy` of the argument window into a frame-slot array that can be old | after the copy: `if old and not remembered: bender_gc_remember(arr)`. That is one container-level record with no per-value test: the window is usually several values, and the filter drops the entry if all of them are old |
| 2 | native `mkscr` (tools/loop-executor.ben:711–722) | emit the same container-level test after the copy loop: `if (BENDER_NA_UNLIKELY((nxa_->gc.flags & (BENDER_NA_MEM_OLD|BENDER_NA_MEM_REMEMBERED)) == BENDER_NA_MEM_OLD)) bender_native_gc_remember(nxa_);` with a new `BENDER_API void bender_native_gc_remember(void *)`. The `test-callgraph-golden` diff this causes is intended |
| 3 | C extensions writing `BenderArray.data` | public `BENDER_API void bender_gc_write_barrier(void *gcobject, Bender value)` in bender.h: `gcobject` must start with a `BenderGCObject` (array, table, function, or a record header via `bender_abstract_gcobject`). bender.h:1255–1269 gains the rule "a raw store into `data` must be followed by `bender_gc_write_barrier`" |
| 4 | `JOP_SET_UPVALUE` (vm.c:2761–2775) | the detached branch (`env->as.values[vindex] = v`) calls `bender_gc_barrier_object((BenderGCObject *) env, v)`. The on-stack branch writes a fiber stack, and fibers are never old |
| 5 | `bender_env_detach` (fiber.c:984–1015) | **no barrier needed**: only an environment with `offset == 0` is tenured (3.4), and a detaching env has `offset > 0`, so it is never old. Under `BENDER_HEAP_VERIFY`, assert `!(env->gc.flags & OLD)` at entry |
| 6 | FFI alias rewrite | cfunction only, an immediate, so no edge (minor-skip note 2.4 item 6). Unchanged |
| 7 | fiber stacks and fiber fields | fibers are never old, so stores into them need no record (3.4). **But** `fiber->env->proto = ...` (fiber.c:1308, ev.c:4845, proc.c:3451) stores into a *table*, which can be old: add `bender_gc_barrier_table(fiber->env, bender_wrap_table(proto))` |
| 8 | abstract payloads (channels, PEG, parser, processes) | abstracts are never old, so they are traced whenever reached (3.4) |
| 9 | large objects (> 512 B, malloc) | no special list. A large object is born non-old (it may hold young values from birth, which is fine for a non-old holder). It is logged at tenure like any other holder (4.4). The header-based test applies, because it reads no page; today's barrier returns at `NULL == page` (gc_barrier.c:177) only *after* the new test |
| — | `bender_gc_touch` (gc_census.c:174, used by `bender_table_put_raw`, table.c:505, 516) | add the container-level test: if old and not remembered, remember it. It is used for marshal memo and the threaded registry. `st->seen` is stack-embedded, its flags are `BENDER_TABLE_FLAG_STACK`, it never has OLD, and the test reads only the header |
| — | C-root containers marked as roots (`top_dyns`, `profile_table`, `proc_registry`, gc_roots.c:89–108; `native_leaf_originals`, gc_collect_scoped.c:311–330) | mutated without the barrier by design, so **marked one level deep even when old**: `bender_mark_root_container(t)` traces the children of an old root container (4.1). No store fix |

**Raw-store audit (Q4, part of commit 5.1).** The rule for every store of a
`Bender` into an existing heap object outside the typed entries: it needs a
barrier unless the container is *provably non-old at the store*. That holds
when it was born in the same C activation and no call between birth and store
can reach a safepoint (`bender_call`, `bender_pcall`, `bender_continue`,
`bender_step`, any callback, `maybe_collect`, a native gate). The audit
command:

```
grep -rn -- '->data\[[^]]*\] *= \|as\.values\[[^]]*\] *= \|memcpy(\w*->data\|memmove(\w*->data\|->proto *= \|->envs\[[^]]*\] *= \|->constants\[[^]]*\] *= ' src/core/*.c tools/*.ben
```

At `f4130522f` it finds 20 files with `->data[...] =`, 12 with
`memcpy`/`memmove` into `->data`, 7 with `->proto =`, 2 with `->envs[...] =`
and 1 with `as.values[...] =` [C]. The commit records each hit in a table in
this note (appendix A) as one of: *fresh* (born in the activation, no
safepoint between), *permutation* (moves existing elements within one object,
so no new edge: `array/remove` memmove at array.c:533, `sort`), *nil or
immediate* (weak clears at gc_minor_reclaim.c:157 and gc_sweep_heaps.c:83),
*barriered* (a typed entry follows), *never-old container* (fiber stacks), or
*fixed* (with the barrier added). Hits that hold a gcrooted container across
a callback and then store into it raw are the dangerous class: the container
can be tenured by a minor inside the callback. Each must be *fixed*.
Verifier V1 (6.1) is the dynamic backstop for anything the grep misses.

### 2.4 How native code emits it

- Generated code never stores a heap reference into a heap object directly,
  except for `mkscr` (fixed above) and the young-array fill in
  tools/native-gen-alloc.ben:51. The fill is a fresh birth with no gate before
  the store, so it needs nothing. Everything else goes through the exported
  helpers (`bender_native_array_put_fast`, `bender_native_table_put_fast`,
  `bender_native_table_kv_set`, record stores), which call the typed entries.
- "No safepoint since birth" still licenses skipping, as section 5.3 of the
  nursery note says: a container born since the last safepoint cannot be old,
  because tenure happens only inside a collection.
- `setu` is not emitted natively at `f4130522f`. It appears only in op lists
  (tools/callgraph-emit-native.ben:65, tools/native-tvec-decode.ben:50). If a
  future emitter lowers it, the detached branch must call
  `bender_native_gc_remember`'s typed sibling. A static check in
  `test-native-*` greps the emitters for `as.values[` stores.

---

## 3. The remembered set

### 3.1 Data structure

These fields go in `BenderSlabState` (private, gc_internal.h), so `BenderVM`
and `BenderFiber` do not change:

```c
BenderGCObject **rem;        /* the log: old objects with REMEMBERED set */
size_t rem_count, rem_cap;
size_t rem_peak;             /* gcstats */
uint8_t rem_overflow;        /* next safepoint collection must be a major */
BenderGCObject *old_lists[2];/* 0: objects, 1: strings/symbols (kind 1) */
size_t old_blocks, old_bytes;/* accounting and gcstats */
```

`bender_gc_remember(c)` (the new module `src/core/gc_remember.c`) sets
REMEMBERED and appends. If `rem_count == rem_cap` it grows by doubling
through `bender_realloc`.

### 3.2 Sizing and overflow

- Initial capacity: 1,024 entries (8 KiB on LP64).
- Cap: `max(65,536, old_blocks)` entries since 5.4 (revised from
  `old_blocks / 4`, see C.11 remedy (a); the text below is the original rationale) [E]. The log can exceed a
  quarter of the old generation only when most old objects point at young
  ones. A major is the right response then anyway.
- **Overflow** (cap reached, or `bender_realloc` failed), revised after
  review finding 2:
  - **Clear the bit on a failed append.** `bender_gc_remember` sets
    REMEMBERED only together with a successful append. If the append fails,
    it clears the bit if it was set and sets `rem_overflow`.
  - **Stop logging.** While `rem_overflow` is set, `bender_gc_remember`
    returns at once. The log is already untrusted, and the major rebuilds it.
  - **The check sits inside the minor entry points.** `bender_collect_minor`
    and `bender_collect_fiber_minor` each test `rem_overflow` first, next to
    `bender_gc_promotion_due()`, and run `bender_collect()` instead. That
    covers every caller, including `maybe_collect`, the native gate, the
    fallback paths of gc_collect_scoped.c:239–262 and `debug/collect-fiber`.
  - **The major rebuild is authoritative** (4.6). It sets or clears
    REMEMBERED on *every* old object from `bender_gc_holder_has_young`, so
    any bit left stale by an overflow is repaired. Clearing only the logged
    entries' bits would leave a bit set on an object that is not in the
    log. The barrier's dedupe would then never log that object again, and G
    would be broken for good.
  - **Insurance against a lost detached log.** Each generational minor sets
    `rem_overflow = 1` when it detaches the log and clears it after the
    filter has installed the new log. A longjmp out of the minor (a
    finalizer raising past the boundary, for example) then forces the next
    collection to be a major instead of leaving entries that are in no log.
  - The major clears the flag after its rebuild.
- **Why that is sound.** Invariant G is needed only by generational minors.
  None can run before the next collection, and that collection is a major,
  which does not rely on G.
- An overflow while a minor is itself logging (filter keeps, tenure logs)
  sets the same flag. The current minor's marking is already complete, so the
  current minor stays sound, and the next collection is a major.

### 3.3 Clearing

- **Minors.** At minor start the log is detached: `work = rem`, with a fresh
  empty log. Each work entry's children are traced (4.2). After all tenure
  decisions (4.5) the **filter** runs over the work entries and over
  everything appended during this minor (tenured holders):
  `bender_gc_holder_has_young(h)` scans h's children's headers. If any
  non-immediate child lacks OLD, h stays: its bit stays set and it is pushed
  to the new log. Otherwise the bit is cleared. Cost: O(log entries × their
  size) per minor.
- **Majors.** At major start, empty the log (`rem_count = 0`; the bits are
  left alone). At major end, the rebuild (4.6) walks every old object and
  *assigns* REMEMBERED from `bender_gc_holder_has_young`, setting or clearing
  it on each one. That repairs stale bits (3.2) whether or not their objects
  were in the log.
- **Teardown** frees the vector.

### 3.4 Never-old classes (static in Step 5)

The tenure predicate `bender_gc_tenurable(h, owner_fiber)` is false for:

| Class | Why |
|---|---|
| FIBER | stack and field stores are unbarriered by design (minor-skip item 7) |
| ABSTRACT, THREADED_ABSTRACT | payloads are mutated without barriers (item 8); `gcmark` must run whenever the abstract is reached; threaded refcounting and finalization stay major-time (6.5 of the nursery note) |
| weak types (`>= TABLE_WEAKK`) | they stay in the weak registry. The minor weak pass needs them unpruned |
| FUNCENV with `offset != 0` | `offset > 0`: its values live on a fiber stack. `offset < 0`: an unmarshalled env (marsh.c:1001, `env->offset = -offset`), which `bender_env_valid` (fiber.c:1017–1028) can turn into an on-stack env. For any `offset != 0` the union holds `as.fiber`, not `as.values` (gc_mark.c:367–376) |
| `BENDER_MEM_DISABLED` | always kept and traversed (gc_verify.c:102–106) |
| `BENDER_MEM_ISOLATED`, or on a live proc or strict fiber's lists (`f->proc != NULL`) | Step 4 territory (section 9). A dead proc's leftovers move to the global lists and may be tenured by the next major unless ISOLATED (benign: they survived a full trace); see C.13 item 5 |

Everything else is tenurable: STRING, SYMBOL, ARRAY, TUPLE, TABLE, STRUCT,
BUFFER, FUNCTION, FUNCENV with `offset == 0`, FUNCDEF and RECORD. Large
objects are included. FUNCDEF is included because boot-image funcdefs are
the bulk of what small programs' minors re-mark today (vm_gc_gate_impl.h:10–14).
Its only post-construction store is the cfunction-only FFI alias (item 6).
The reviewer verified this (Appendix A): native_link.c:93–176 moves the
arrays into a fresh object and gives `d` an immediate cfunction, and the
bytecode_optimize.c:204, 279 compaction runs before publication.

**Every walker of an environment's children branches on `offset`, as
`bender_mark_funcenv` does** (gc_mark.c:367–376). That covers
`bender_mark_children`, `bender_gc_holder_has_young` and V1/V2:

- `offset == 0`: walk `as.values[0..length)`;
- `offset != 0`: walk nothing, because the values belong to the fiber, which
  is marked as a fiber. Reading `as.fiber` as a values array would treat a
  fiber pointer as Bender values.

The tenure predicate tests `offset == 0` exactly. A negative offset is never
tenurable.

**Consequence.** An old holder of a never-old object stays in the log for as
long as it holds it, and is traced at every minor. That is correct, and it
is the cost of not barriering those classes. The `gcstats` key `:rem-sticky`
(entries kept by the filter for a never-old child) measures it. If it is
large on a panel row, it is the signal to revisit R4.

### 3.5 Weak tables, finalizers, fibers, environments

- **Weak tables.** They are never old and stay in the registry, so the minor
  weak pass (`bender_gc_minor_sweep_begin`, gc_minor_reclaim.c:177) still
  visits them. **Required fix:** `bender_weak_doomed` (gc_minor_reclaim.c:139)
  returns 0 when the referent has OLD. An old referent is never stamped by a
  minor, its page can be age-0 and owned by the sweeping owner, and today's
  test would then clear a live entry. Weak entries to old objects are judged
  only at majors (`bender_sweep_weak_drop`), as for any object a minor cannot
  free.
- **Finalizers (G2, nursery note 6.5).** Abstracts are never old, so the
  Step 3 rule "a plain abstract found dead by a full-trace minor is finalized
  at the end of that minor" carries over: a generational minor's verdict on a
  non-old object is as complete as a full trace's (section 4.7). Old objects
  die only at majors. Their finalizers (none in Step 5, since abstracts are
  never old) would run at the major drain. Finalizers that store through the
  barriered API while draining append to the *new* log, which is already in
  place when the drain runs (after the filter).
- **Fibers and environments: stacks are roots, not barriered.** A fiber is
  never old, so `bender_mark_fiber` always traverses it when it is reached.
  It is reached from the minor roots (`bender_mark_roots`: the root fiber
  deep, ev queues, the park list, gcroots, shadow roots, compilers;
  gc_roots.c:81–143), from the collecting fiber, or through a holder. A
  holder of a fiber is either non-old (traced when reached) or old with a
  non-old child, and then logged by invariant G. On-stack environments are
  never old and are marked through their frames. A detached environment
  (`offset == 0`) is an ordinary tenurable holder, barriered by the
  `JOP_SET_UPVALUE` fix.

### 3.6 Lanes, threads and xfb

- **One log per VM**, in that VM's `BenderSlabState`, with no atomics. Each
  lane and each `ev/thread` is its own VM (nursery note section 8). Values
  cross VMs by marshal, which copies into fresh, non-old objects in the
  receiving VM, or as threaded abstracts, which are never old.
- **xfb is unchanged.** An old container recorded in an owner's xfb bucket is
  marked as a root by `bender_xfb_mark_owned` and `bender_mark_roots`. The
  marker stops at its OLD header, but its non-old children are covered by
  invariant G: it is in the log, so its children are traced. xfb therefore
  stays correct, and redundant, for old containers. The barrier keeps
  recording xfb edges as today.
- **Code-cache funcdef graphs** (`bender_proc_code_cache_mark`) are immutable
  once published, so they satisfy G trivially once tenured.

---

## 4. Collections

### 4.1 Minor roots and marking

- **Generational minors**: plain-fiber minors (`bender_collect_fiber_minor`
  with `f->proc == NULL`, FULL mode) and global minors
  (`bender_collect_minor`).
- **Not generational**: per-proc collections (`bender_collect_process`)
  keep tracing fully. The `OLD` stop is off there, and so is any log use, and
  they never tenure. Narrow mode (`BENDER_GC_SCOPED_FULLROOTS=0`) turns
  tenuring off at VM init, together with young pages (nursery note 4.4).
  The compile-active rule of the inert gate (gc_census.c:237, "traverse
  everything while a compiler is active") is **not** carried over (decision
  R6). Compile-time stores go through the barriered table API. That
  decision is gated on V2 staying green over boot and the whole of
  `make test`. If V2 finds a compile-path bypass, the bypass is fixed. The
  rule is not reinstated.
- **Roots** are unchanged (nursery note 6.3), plus:
  1. **the detached log**: for each entry, `bender_mark_children(h)`. That is
     the body of h's per-type marker without the stamp or the reachable test.
     Each marker in gc_mark.c is split into "stamp" and "children";
  2. **old root containers** (2.3, the last row), marked one level deep.
- **The OLD stop.** Every per-type marker entry, before its
  `bender_gc_reachable` test, gets
  `if (bender_vm.gc_gen_minor && (h->flags & BENDER_MEM_OLD)) return;`. The
  entries are `bender_mark_string`, `_buffer`, the record marker (its
  stamp site is gc_record.c:63, reached from the record branch of
  `bender_mark_abstract` at gc_mark.c:214, so the OLD stop goes in
  gc_record.c), `_array`, `_table`, `_struct`, `_tuple`, `_funcenv` and the
  env queue push, `_funcdef`, `bender_gc_mark_funcdef_root`, `_function`.
  `bender_mark_fiber` asserts !OLD under HEAP_VERIFY. The header is already
  loaded, so the cost is one AND and branch per visited object. Old objects
  are therefore never stamped by a generational minor. That keeps the epoch
  invariant ("nonzero stamp == marked this collection") on the old lists
  without any clear.
- `gc_gen_minor` is a VM-local switch set at minor entry, next to
  `gc_minor_phase`. A future Step 0 TLS hoist covers it with the other
  collection-wide reads.
- **`bender_gc_minor_skip`** (the inert page gate, gc_census.c:196–260) stays
  inert. Commit 5.7 deletes it together with `BENDER_GC_DIRTY_PAGE_ROOT_SCAN`
  and the barrier's `page->dirty` write, once Step 5 has been the default for
  a cycle.

### 4.2 Tracing from remembered objects

`bender_mark_children` reuses the existing bunch markers (`bender_mark_many`,
`_kvs`, `_keys`, `_values`), so depth deferral (`bender_gcroot` at depth 0,
drained by `bender_mark_drain_deferred`) works unchanged. The children of an
old table include `proto`. The proto chain is followed with the OLD stop at
each link, which is sound: an old proto with young children is itself logged.
An old FUNCENV always has `offset == 0` (3.4), but the children function
still branches on `offset` exactly as `bender_mark_funcenv` does, so that a
wrong tenure decision cannot turn into a wild read. Under HEAP_VERIFY it
asserts `offset == 0` for an old env.

### 4.3 Sweeping in a generational minor

The order is unchanged from the nursery note 6.4:

1. Minor weak pass (with the OLD fix of 3.5).
2. Young sweep: each page per the aging rule of 4.4.
3. List sweep (`bender_sweep_list`). Old objects are not on these lists. For
   each object the sweep may free (sweepable for this owner), it decides one
   of three outcomes:
   - unmarked: free it, as today;
   - marked and tenurable: AGED clear, so set AGED and keep; AGED set, so
     **tenure** it (4.5);
   - marked and never-old: keep it, as today.
   The implementation differs for marked objects on a swept list (C.14,
   item 3): the owner filter controls freeing, not aging.
4. The end-of-minor filter (3.3), then `bender_stamp_log_end`, then Step 3's
   finalizer drain when Step 3 lands.

Minors never free an old object: none is on a list they sweep.

### 4.4 The aging rule and promotion (young pages)

In the young sweep of a generational minor, for each page of the swept
owner:

| Page state | Action |
|---|---|
| `marked == 0`, not `visit` | reset, as today |
| `marked == 0`, `visit` | deinit the slots and reset, as today |
| `marked > 0`, `page->age == 0` | **age it.** The page stays YOUNG with `age = 1`. Survivors keep YOUNG and their stamps are zeroed explicitly (a walk of this page only). Dead slots are left as they are, unlisted and not freed. Their deinit, if `visit`, waits for the next minor. The page is never allocated into again (below) |
| `marked > 0`, `page->age == 1` | **promote**: the walk of gc_young_sweep.c:113–140, with `bender_gc_tenurable` applied **per survivor**. A tenurable survivor gets `OLD` (YOUNG cleared), is filed on `ss->old_lists[kind]` instead of the owner's `heap_lists`, and is logged (`bender_gc_remember`, for the filter) if it holds references. A non-tenurable survivor is listed on the owner's `heap_lists` exactly as today. Dead slots are freed as today |
| inexact (mixed, foreign), weak lost | unchanged from Step 2 (promote listed, not tenured / untouched) |

- **"Not allocated into" for a cursor page.** The cursor keeps the page as the
  chain head, so the chain stays enumerable from `young_top`: the page's
  `bump` is written back and the cursor is set to the page end
  (`top = page + BENDER_SLAB_PAGE_SIZE`, which the fast path's room test
  rejects; nursery note 4.5). The next refill links a fresh head whose
  `owner_prev` is the aging page. `bender_young_sync` must charge an aging
  page from `page->bump`, not from `top`. A new page-header byte, `aging`,
  stored in one of the six spare bytes (nursery note 4.1), tells it.
- **The tenure predicate is checked per slot, not assumed per page.** Today
  every young-eligible type is tenurable (`BENDER_YOUNG_TYPE_MASK`,
  gc_young.h:75–78). Step 3/G2 will put environments and plain abstracts
  on young pages, and those are not always tenurable. 5.5 therefore adds
  `_Static_assert((BENDER_YOUNG_TYPE_MASK & ~BENDER_GEN_TENURABLE_TYPE_MASK) == 0)`.
  Step 3 must replace that assert by the per-slot call, which 5.5 already
  makes.
- **Aging pages are opaque outside a collection.** After an aging minor, the
  live and dead slots of an aging page look the same: survivors' stamps are
  zeroed, and the dead slots were never stamped. The dead slots still hold
  pointers to objects that this same minor freed. **No walker outside a
  collection may trace slot contents on an aging page.** That rules out heap
  census children, debug walkers, verifiers between collections, and
  `bender_clear_all_reachable_bits`, which only clears headers and is
  fine. Header-only walks (type and flag counts) are allowed. A collection
  decides an aging page's slots only from its own fresh stamps. Teardown
  deinits only the slots of `visit` pages and never follows their contents.
  V2's shadow trace starts from roots, so it reaches only live slots.
- **Orphan chains and majors promote at once** (no aging). An orphan has no
  allocating cursor, and a major is evidence enough.
- **Promotion pacing.** Each tenured survivor adds its slot bytes through
  `bender_gc_promoted`, once, at the moment OLD is set. Page aging through
  `bender_gc_promoted` at global minors (gc_collect.c:275) is disabled
  while generational is on, so no byte is counted twice (nursery note 4.7).

### 4.5 Tenure (listed objects)

At the moment a list sweep keeps a marked, AGED, tenurable object:

1. Clear AGED and the stamp, and set OLD.
2. Unlink it from the owner list (the sweep already holds the previous link)
   and push it on `ss->old_lists[kind]`.
3. `bender_gc_promoted(size)`, and update `old_blocks` and `old_bytes`.
4. If it is a reference holder, log it for the filter.

`block_count` is unchanged: the object is still counted, just on another
list.

### 4.6 Majors: clearing and rebuilding

1. **Drop the log**: set `rem_count = 0`. The bits are reassigned in step 6.
2. **Mark fully**, with `gc_gen_minor = 0`: the OLD stop is off. The pre-clear
   `bender_clear_all_reachable_bits` (gc_sweep_heaps.c:131–154) also walks
   the old lists, for stamp-log overflows and `BENDER_GC_STAMP_LOG=0`.
3. **Young sweep**: every page is reset or promoted, survivors with OLD, onto
   the old lists.
4. **List sweeps**: free the dead, and tenure every marked tenurable survivor
   (AGED is ignored at majors).
5. **Old-list sweep**: `bender_sweep_list` over `ss->old_lists[0..1]` with
   `is_minor = 0`, through the existing major path: deinit, abstract
   handling, release with `flags := NONE`, which clears OLD. Survivors' stamps
   are zeroed. It runs after the young sweep and before the globals sweep (the
   ordering rule of nursery note 6.4).
6. **Rebuild** (authoritative): one pass over the old lists. For *every*
   old object, set REMEMBERED and append if
   `bender_gc_holder_has_young(h)`, and clear REMEMBERED otherwise (and for
   types that hold no references). This repairs any stale bit (3.2). If an
   append fails during the rebuild, the bit is cleared and `rem_overflow`
   stays set, so the next collection is a major again. Cost: O(old
   edges), a header load per edge [D]. On binarytrees that is about 0.4 M
   holders × 2 children per major, about 3 majors per run [M nursery note 1.2],
   a few million header tests, far below 1% of 12.9 G instructions [E].
7. `rem_overflow = 0`, unless the rebuild overflowed. Promotion pacing
   resets (`bender_gc_major_done`, gc_minor_reclaim.c:224).
   - `gc_live_bytes` already counts slab-resident old objects:
     `bender_gc_major_done` sums `p->live` over `ss->pages`, and promoted
     pages are linked into `ss->pages` (gc_young_sweep.c:142–143).
   - It must **not** add `old_bytes`, which would count them twice. It adds
     only the bytes of old *large* (malloc) objects, which no page counts
     (`ss->old_large_bytes`, kept at tenure and free).

**OLD is sticky across majors.** Only death clears it. That is the point of
option D: today's major reset (`bender_slab_major_reset`) undoes all page
tenuring. The page-level reset still runs, but nothing generational depends
on page age any more.

### 4.7 Soundness argument

- **Claim.** After a generational minor's marking, every non-old object
  reachable from the roots is stamped.
- **Proof.** Take a path from a root to a non-old Y.
  - If the path has no old object, the marker follows all of it, since it
    stops only at OLD.
  - Otherwise let O be the last old object before the first non-old object
    Y1 of the path's non-old suffix. O has a non-old child Y1, so by invariant
    G it is in the log. Its children are traced as roots, so Y1 is stamped,
    and the suffix is traced from Y1.
  - Old root containers are traced one level deep (4.1), so a raw store into
    them is covered without G.
  - Deferred values are drained before the sweep.
- **Consequence.** A minor frees only unstamped non-old objects of the swept
  owner. Each is unreachable, so it is safe to free, and safe to finalize in
  Step 3.
- **G is maintained:**
  - by stores: every store of a non-old reference into an old object goes
    through a barrier (2.3; the audit; V1);
  - by tenure: a newly old object is logged, then filtered;
  - by the filter: it keeps exactly the entries with a non-old child after
    all of the minor's tenure decisions;
  - by majors: the rebuild scans every old object;
  - by overflow: the next collection is a major.
  - Objects only ever go from non-old to old, never back, so a child that was
    old stays old, and a dropped entry stays correct until a new store, which
    the barrier sees.

---

## 5. Triggers and accounting

### 5.1 The Step 5 formula

`vm_gc_gate_impl.h`:16–20 and the identical test in `maybe_collect`
(vm_gc_gate_impl.h:93–100) change for plain fibers only:

```c
#define BENDER_GEN_NURSERY_BASE ((size_t) 3 << 20)  /* Q5: fixed 2-4 MiB, tuned by measurement */
#define BENDER_GEN_WORK_SCALE   96                  /* bytes of allocation per object the last minor traced */
#define BENDER_FIBER_MINOR_EXTRA(f) (NULL != (f)->proc \
    ? (size_t) (f)->gc_minor_blocks * BENDER_FIBER_MINOR_SCALE \
    : BENDER_GEN_NURSERY_BASE + (size_t) (f)->gc_minor_blocks * BENDER_GEN_WORK_SCALE)
```

- **For plain fibers, `gc_minor_blocks` means work, not live count.** It is
  set at the end of a generational minor (`bender_fiber_minor_reset`,
  gc_collect_scoped.c:134–138) to *objects stamped plus remembered children
  traced* (a counter kept in the marker, next to the page mark counts). The
  field and the proc term are unchanged, and the fiber does not grow.
- **Fallback minors.** The fallback paths of `bender_collect_fiber_minor`
  (gc_collect_scoped.c:239–262: xfb stuck, no candidates, narrow-mode
  fallbacks) call `bender_fiber_minor_reset`, which today sets
  `gc_minor_blocks = block_count`. That reverts the trigger to
  `3 MiB + 96 B × live`, the old live-proportional pacing. It stays
  correct, since a full-trace fallback costs O(live), and it is the
  intended behaviour: the work count is what the collection actually did.
  Generational minors pass their own work count instead (a parameter of
  `bender_fiber_minor_reset`).
- **The amortization argument of vm_gc_gate_impl.h:53–91 is kept.** The term
  is a snapshot (constant between collections), it has no ceiling, and it is
  proportional to what a minor costs. Since Step 5 a minor costs its
  survivors plus the remembered set, not the live set. When minors are cheap
  (tree rows), the trigger is the fixed 3 MiB budget, cache- and
  reserve-resident: 768 pages against the 128-page reserve. When they are
  expensive (a large sticky remembered set, fallback full traces), the
  trigger stretches with the measured cost, so collection work per allocated
  byte stays bounded.
- Proc fibers keep `BENDER_FIBER_MINOR_SCALE` × live blocks (Step 4).
- The global-minor term (`gc_young_bytes >= threshold + block_count × 256`)
  is unchanged.
- **Promotion pacing at fiber minors.** `bender_collect_fiber_minor` starts
  with the same `if (bender_gc_promotion_due() || ss->rem_overflow)
  { bender_collect(); return; }` that `bender_collect_minor` has
  (gc_collect.c:89). The limit stays `max(gc_live_bytes, gc_interval)`, so old
  garbage is capped at about the post-major live size.
- **The major trigger** (`next_collection >= gc_interval +
  gc_major_live_blocks × 1024`) is unchanged in 5.6. Young births still
  charge `next_collection` through `bender_young_sync`. Charging promoted
  bytes only is a later, separately measured change (decision R9).

- **Start values and the first A/B** (decision R11): base 3 MiB and scale
  96 B, but the first A/B of 5.6 also runs a 4 MiB base. Tuning is decided on
  major counts and promoted bytes as well as peak RSS.
- **binarytrees note.** At depth 16, the check trees built during one
  iteration total about 6.3 MB [D], more than two 3 MiB nurseries. Expect
  some of them to be caught live by two consecutive minors and tenured
  early. Their garbage is then paced by promotion majors. The A/B must
  report majors and promoted bytes so that this shows up as a cause, not a
  surprise.

### 5.2 Expected effect on peak RSS [E]

- Peak ≈ live + old garbage (≤ max(live, 4 MiB) by pacing) + nursery (3 MiB)
  + reserve (0.5 MiB) + the fragmentation of promoted pages.
- **binarytrees 16** (live about 22 MB [M nursery note 10, H4]): 45–60 MB,
  from **about 121 MB** native at `f4130522f` (the baseline to beat, as given
  for this design).
- **merkletrees 16**: 60–80 MB, from **about 157 MB** native at
  `f4130522f` [E; its live set is larger and its records and tuples are
  tenurable].
- **Other rows**: within ±5%. A row whose minors trace a large sticky
  remembered set (`:rem-sticky`) can collect more often. The work term bounds
  that, and the A/B reports it.

### 5.3 Instructions [E]

- **binarytrees:** marking at fiber minors falls from re-marking the live tree
  (H5: about 100 ms to ≤ 30 ms interpreter) to survivors. The list sweep falls
  to listed-young objects only.
- **Added costs:**
  - one extra trace of each tenured holder (the filter);
  - the aging minor's second mark of survivors;
  - the cold-miss saving of a cache-resident nursery (nursery note 1.3): an
    expected gain, not a cost.
- **Gates:** binarytrees and merkletrees improve; the numeric rows are within
  noise; lru and json-serde are within +1% (the barrier's OLD branch on
  tables).

---

## 6. Verification plan

### 6.1 Verifiers (development only, existing switches)

- **V1, invariant G** (`BENDER_GC_VERIFY=1`, new module
  `src/core/gc_gen_verify.c`, < 300 lines).
  - **When.** At every generational minor start (before the log is
    detached), and after every major's rebuild.
  - **Check.** Walk `ss->old_lists`. For each old reference holder with a
    non-old heap child, abort unless REMEMBERED is set. Also check that the
    number of REMEMBERED objects found equals `rem_count` (no lost and no
    duplicated entries), and that no log entry lacks OLD. The count check
    is what catches a stale REMEMBERED bit, set on an object that is not in
    the log (3.2). V1 is skipped while `rem_overflow` is set, because the
    log is then deliberately incomplete and the next collection is a major.
  - **Report.** Holder address, holder type, child type and child page
    kind (young, aging, listed).
  - **Scope.** It checks every old object, alive or not. That is correct:
    log entries are traced whether or not their holders are alive, so G must
    hold for dead old objects too.
  - **What it catches.** A missing barrier at the *next* minor after the bad
    store, whether or not anything is reachable through it. This is what makes
    the per-path mutants deterministic.
- **V2, completeness** (`BENDER_GC_VERIFY_OLD_HOLDERS=1`, same module).
  - **When.** After a generational minor's marking and before its sweep.
  - **Check.** A shadow full trace from the same roots, *through* old
    objects, with its own visited set (a pointer hash set, so no epoch is
    touched), asserting that every non-old object it reaches is stamped.
  - **Report.** On a miss: the last old object on the shadow path and
    whether it was REMEMBERED.
  - **Purpose.** It proves the claim of 4.7 end to end, including root
    containers and deferral. The existing minor verifier (gc_verify.c:102–219)
    treats an unmarked holder as dead. With old objects unmarked by design,
    that is wrong for them, so it is replaced by V2 in generational minors.
- **`BENDER_HEAP_VERIFY` structure checks** (in gc_gen_verify.c, called from
  `bender_heap_verify`):
  - every object on an old list has OLD and no YOUNG;
  - no fiber or global list holds an OLD object;
  - no young-page slot has OLD;
  - REMEMBERED implies OLD;
  - AGED implies listed and not OLD;
  - no never-old class (3.4) has OLD;
  - all old stamps are zero outside a collection;
  - an aging page has `age == 1`, is not a cursor with room, and every slot
    below its extent is a valid type;
  - `bender_env_detach` never sees an old env (2.3 item 5).

### 6.2 Tests

- **`test/suite-gc-gen-barrier.ben`** (new). One case per store path of 2.3,
  each run in a child process under `BENDER_GC_VERIFY=1
  BENDER_GC_VERIFY_OLD_HOLDERS=1`. Each case:
  1. builds the holder;
  2. runs `(gccollect)` to tenure it, since majors tenure everything;
  3. asserts `(get (debug/page-info holder) :old-object)` (a new key, the
     header's OLD bit);
  4. stores a young value through the path;
  5. runs `(debug/collect-fiber)` twice (an aging minor, then the promoting
     one);
  6. churns young allocation to recycle freed slots;
  7. reads the value back.

  The paths: `put` (table, array, record); push, bulk push, insert, fill,
  concat; `table/setproto`; the scratch tuple (VM and `--native`); upvalue
  `set` on a detached env; a fiber env proto (`ev/go` and fiber spawn); native
  table and array puts; `bender_table_put_raw` through marshal; a holder of a
  fiber, of an abstract (a channel) and of an on-stack env (the never-old
  rule); a large tuple of young strings held by an old array (born-holding);
  unmarshal into a fresh graph stored in an old table; a weak table entry to an
  old object surviving a minor (the 3.5 fix).
- **`test/c/test-gc-gen-public-barrier.c`** (new). A raw
  `array->data[i] = v` with `bender_gc_write_barrier` survives; without it, V1
  aborts. The second half runs as an expected-abort child.
- **Regression.** The `/tmp/gcskip-hole.ben` shape of minor-skip note 2.2,
  checked in as `test/suite-gc-gen-hole.ben`.
- **Aging.** A tree under construction at a minor is not tenured
  (`:old-object` false after one minor, true after two). A dead aging page's
  objects are freed at the second minor with no leak under ASan (the `visit`
  case).
- **Overflow.** A test build with `-DBENDER_GEN_TEST_REM_CAP=8` must turn the
  next collection into a major (`gcstats :majors` +1) and stay green under V1.

### 6.3 Mutants (compile-time `-D`, each must make a named test fail)

| Mutant | Fails |
|---|---|
| `BENDER_GEN_TEST_DROP_ARRAY_BARRIER` (typed array entry skips the OLD test) | suite-gc-gen-barrier push/put cases, V1 |
| `..._DROP_TABLE_BARRIER` | table put, setproto, native table put cases |
| `..._DROP_RECORD_BARRIER` | record put case (and `test-record-gc-mutant`) |
| `..._DROP_SCRATCH` (VM) and a generated-C mutant of `mkscr` | scratch tuple cases |
| `..._DROP_UPVALUE` | upvalue case |
| `..._DROP_ENV_PROTO` | fiber env proto case |
| `..._DROP_TOUCH` | marshal raw-put case |
| `..._NO_TENURE_LOG` (tenured holders not logged) | born-holding and aging cases, V1 |
| `..._NO_REBUILD` (major does not rebuild) | any never-old holder case after a `gccollect` |
| `..._FILTER_DROP_ALL` | never-old holder cases |
| `..._WEAK_OLD` (`bender_weak_doomed` without the OLD test) | weak case |
| `..._NO_ROOT_CONTAINER` (old root containers not traced) | a `setdyn` of a young value into an old `top_dyns` |
| `..._NO_AGING` (tenure on first survival) | correctness green; the aging test fails (`:old-object` after one minor) |
| `..._NO_OLD_STOP` (marker traverses old) | correctness green; a counter test (`gcstats :minor-marked` on a fixed tree) fails, which keeps the optimization from silently regressing |
| `..._ENV_NEG_OFFSET` (the tenure predicate uses `offset <= 0`) | an unmarshalled closure (negative-offset env) held by an old table, then a minor: HEAP_VERIFY's old-env `offset == 0` assert and ASan or V2 on the children walk |
| `..._STALE_REMEMBERED` (a failed append leaves the bit set, and the major clears only logged bits) | the overflow test under `-DBENDER_GEN_TEST_REM_CAP=8`: V1's REMEMBERED-count == `rem_count` check |
| `..._NO_OVERFLOW_MAJOR` (the minor entry points ignore `rem_overflow`) | the overflow test, through `debug/collect-fiber` directly: V1 (incomplete log) or V2 |

### 6.4 Existing suites that cover it

- `make test` (clang) with and without `BENDER_GC_VERIFY=1
  BENDER_GC_VERIFY_OLD_HOLDERS=1`.
- `suite-gc-minor`, `-stress`, `-barrier-pages`, `-owner0-barrier`,
  `-verify-large-holder`, `-deep-compile-overflow`, `-env-queue`,
  `-queued-fiber-mark`, `-shallow-mark-order`, `-scoped-stale-stamp`,
  `-strict-slot-reuse`, `-young`, `-stats`, `-arena-rss`.
- `suite-ev`, `suite-marsh`, `suite-array`, `suite-table`,
  `suite-process-heaps`.
- `test-gc-young-pages`, `test-gc-alloc-fast-parity`, `test-gc-reentrant`,
  `test-record-gc-mutant`.
- The native suites (`test-native-*`, the executors) and
  `make test-callgraph-golden`. Golden diffs are expected only in commit 5.2
  (`mkscr`) and must be explained as that.
- The million-process gates (spawn-exit scaling, wave 1M, density,
  rss-flat): no change is expected, because procs neither tenure nor trace
  generationally. Major counts must not rise.

### 6.5 A/B plan

- The brief's protocol: 11 extended programs (native AOT `--no-auto-pgo`,
  `BENDER_NO_PROFILE=1`) and 9 micro rows (perf.ben 8 plus
  matrix_statistics_loops), native and interpreter, by instructions retired,
  with peak RSS on the extended rows. Base `master` against each behavior
  commit (5.4, 5.5, 5.6).
- Also reported: `gcstats` fiber-minor count and ms, **majors**,
  **promoted bytes**, `:old-blocks`, `:rem-peak`, `:rem-sticky`,
  `:minor-marked`.
- **Per-minor fixed costs**, measured on lru and json-serde. Their minors
  become about 15–20× more frequent with a 3 MiB nursery, so the fixed part
  of each minor matters:
  - the minor weak pass, which walks every registered weak container
    (gc_minor_reclaim.c:177–186);
  - `bender_mark_roots`;
  - the trim pacing.

  If these dominate, the fix (for example skipping the weak pass when no weak
  container points at the swept owner's young objects) is its own measured
  commit. Raising the base is not the fix.
- The kill switch build `BENDER_GC_GENERATIONAL=0` must reproduce `master`'s
  `gcstats` collection counts exactly on binarytrees 16 (interpreter). That
  shows the inert commits are inert.

### 6.6 Kill criteria

| | Criterion | Action |
|---|---|---|
| K1 | V1 or V2 finds a bypass class that cannot be closed in-tree without changing a public struct contract | stop after 5.3 (the bits, barriers and log stay, all inert) and report the class |
| K2 | after 5.6, binarytrees peak RSS > 85 MB or merkletrees > 110 MB | do not enable by default. Investigate (pacing, aging, fragmentation) before going on |
| K3 | panel net instructions negative, or any row > 3% worse without a stated cause | reject the commit (merge gate) |
| K4 | lru or json-serde instructions > +1% from the barrier alone (5.2 measured inert) | rework the barrier placement before 5.4 |
| K5 | the million-process gates regress (major count, RSS, scaling) | restrict generational marking to the root fiber and `ev/go` fibers until Step 4 |

---

## 7. Cross-platform constraints

- **Plain C99.** The bits are `int32_t` masks below bit 16, with no `1 << 31`
  and no sign-bit tricks. `_Static_assert` (already used) pins disjointness.
  `BENDER_FORCE_INLINE` and `BENDER_LIKELY`/`UNLIKELY` come from the existing
  macro set, with MSVC fallbacks (gc_alloc_fast.h:90–96).
- **No atomics and no OS calls** on any new path. The log grows through
  `bender_realloc`.
- **Windows.** The barrier's OLD test reads only the header, so the
  `trimmed_units` fallback of `bender_barrier_page_for` (gc_barrier.c:73–75)
  is unaffected. Arena decommit never touches old objects' pages while they
  hold live objects (unchanged rule).
- **32-bit and arena-off builds.** Nothing depends on the arena or on
  NaN-boxing. Old lists are plain header lists, and fallback pages keep their
  directory entries (nursery note 6.7).
- **The native header** keeps its GCC/clang and MSVC inline spellings
  (bender-native-alloc.h:63–66). The emitted `mkscr` test uses
  `BENDER_NA_UNLIKELY`, which is a no-op on MSVC.
- **GCC and MSVC builds** are not run per change (brief rules), but 5.0 and
  5.2 touch public headers, so the reviewer runs one GCC build of each.

---

## 8. Staged implementation plan (commit-sized)

Every step: clang `make test < /dev/null`, the targeted suites, and
`make test-callgraph-golden`. Behavior commits also get the A/B of 6.5.
`BENDER_GC_GENERATIONAL` (compile-time, default 1 from 5.4; forced to 0
when `BENDER_NURSERY_PAGES=1`, because `BENDER_GC_YOUNG` is then 0,
gc_internal.h:498) is the only kill
switch.

| Step | Commit | Behavior | Files |
|---|---|---|---|
| 5.0 | Bits: narrow the masks, define OLD, REMEMBERED and AGED, the public `BENDER_GC_TYPE_MASK` and its use in `bender_abstract_is_record`, static asserts | none (nothing sets the bits); golden identical | gc.h, bender.h, bender-native-alloc.h, gc_young_pages.c |
| 5.1 | Barrier fixes and audit: generic to typed migration, `bender_gc_barrier_object`, the scratch tuple, `SET_UPVALUE`, env proto, `bender_gc_touch`, public `bender_gc_write_barrier`; appendix A filled in | none (no object is old, so every new test is false) | gc_gen_barrier.h (new), gc_young_pages.c, vm.c, fiber.c, ev.c, proc.c, table.c, native_spec.c, native_array_scan.c, gc_census.c, bender.h |
| 5.2 | Log module `gc_remember.c` (vector, grow, overflow flag, drop, filter, `bender_gc_holder_has_young`), the OLD test in the typed entries, native `mkscr` emission, `bender_native_gc_remember`, ABI bump, the generator's literal `#if BENDER_NATIVE_ALLOC_ABI != 2u` / `#error` guard in every generated file, regenerated tracked fixtures (`test/tools/stage0-real-fixture/generated.c`, `bench/results/current-game-aot-pgo-66192cee/.../native.c`) | none at runtime; golden diff (`mkscr`, guard) | gc_remember.c (new, < 300 lines), gc_internal.h, tools/loop-executor.ben, tools/native-gen.ben, bender-native-alloc.h, the fixtures, build lists (Makefile, meson.build, amalgamation) |
| 5.3 | Verifiers V1, V2 and the heap checks; the `debug/page-info :old-object` key; the new suites, with tenure-dependent cases skipped until 5.4 | none | gc_gen_verify.c (new), debug.c, test/ |
| 5.4 | **Old lists, tenure at majors, generational minors**: the OLD stop, log tracing, root containers, the weak fix, old-list walkers (major sweep, pre-clear, teardown, census, gcstats, heap verify), major drop and rebuild, overflow to major | **yes**: minors stop at old objects; majors tenure | gc_mark.c (split into stamp and children), gc_roots.c, gc_collect.c, gc_collect_scoped.c, gc_sweep.c, gc_sweep_heaps.c, gc_minor_reclaim.c, gc_teardown.c, gc_stats.c, gc_gen_old.c (new: old lists, tenure helper, rebuild) |
| 5.5 | **Minor tenuring**: the aging page rule (`aging` byte, cursor-to-end, sync), listed AGED, tenure logging, the end-of-minor filter, promotion pacing at fiber minors, disabling page-age pacing | yes | gc_young_age.c (new), gc_young_sweep.c, gc_young_pages.c, gc_sweep.c, gc_collect_scoped.c |
| 5.6 | **Trigger**: the Step 5 formula, the `gc_minor_blocks` work count for plain fibers; tune the base within 2–4 MiB and the scale within 64–128 by the A/B | yes (schedule only) | vm_gc_gate_impl.h, gc_collect_scoped.c |
| 5.7 | Cleanup, once 5.6 has been default for a cycle: delete the inert page gate (`bender_gc_minor_skip`, `BENDER_GC_DIRTY_PAGE_ROOT_SCAN`), the barrier's `page->dirty` write and `bender_gc_touch`'s dirty mark | none | gc_census.c, gc_barrier.c |

- **Module sizes.** The new modules stay under 500 lines. gc_mark.c (704
  lines) grows only by the split of each marker into stamp and children,
  about 40 lines. If it would pass 800, the children bodies move to a new
  `gc_mark_children.c` instead. gc_collect_scoped.c (717) gets only call
  sites. The new logic goes in gc_gen_old.c and gc_young_age.c.
- **Model tier (AGENTS.md).** 5.0–5.3 are mid tier with review. 5.4 and 5.5
  are GC-runtime semantics, so they get the strong tier and an independent
  strong-tier review before merge (nursery note Step 5 "Risk").

---

## 9. What Step 4 (proc and strict fibers) needs from Step 5

1. **Per-owner old storage.** Step 5 files every tenured object on the
   per-VM old lists. That would be wrong for proc objects: a dead proc's old
   objects could then be reclaimed only by a major, which breaks the
   million-process exit-reclaim behavior. Step 4 needs per-proc old lists
   (or old-object owner tags) so that proc death and `bender_collect_process`
   can free a proc's old generation. The hook point is `bender_gc_tenurable`
   plus the old-list head chosen in the tenure helper (gc_gen_old.c).
2. **A per-owner remembered set for narrow marking.** Strict per-proc
   collections mark narrowly. A generational per-proc collection would need
   the log entries relevant to that proc only. The reserved bit 0x20 and the
   owner field of the holder's page are the candidates: either per-owner log
   buckets in the style of the xfb buckets, or a filter by owner while tracing
   the shared log.
3. **ISOLATED and OLD together.** The export rule (gc_barrier.c:105–170) runs
   before the generational tail and is unchanged. Step 4 must keep the rule
   that a strict proc's old object never sits on a shared list.
4. **Birth flags.** Step 4's per-fiber birth-flags word (`memtype | YOUNG |
   ISOLATED`) must never include OLD or AGED. A static assert in Step 4.
5. **Triggers.** Proc fibers keep the live-count term in Step 5. Step 4
   decides whether they move to the work term, based on the million-process
   gates.
6. **Verifiers.** V1 and V2 must learn per-proc old lists. The 5.3 code
   walks only `ss->old_lists`, through one iterator
   (`bender_gen_old_foreach`) that Step 4 extends.

---

## 10. Review decisions (settled 2026-12-14)

An independent strong-tier review returned "approve with required changes".
The required changes are folded into this revision (changelog in Appendix B).
The open questions were settled as follows:

| # | Question | Decision |
|---|---|---|
| R1 | Dedupe by a header REMEMBERED bit, or by page cards | **Header bit** |
| R2 | The inline `bender_abstract_is_record` mask change with an ABI bump | **Yes**, plus regenerated tracked fixtures and the generator's literal ABI guard (1.5) |
| R3 | FUNCDEF tenurable in 5.4 | **Yes**, tenured only with V1 green on all suites. The reviewer verified that post-birth stores are only the FFI alias and the pre-publication compaction (3.4) |
| R4 | Tenurable abstracts | **Not in Step 5.** Gate on `:rem-sticky`. Later candidates: abstracts with no `gcmark`, no finalizer, not threaded (the ev.c generic barrier sites must then pass the GC header) |
| R5 | Log cap `max(64 Ki, old_blocks / 4)`, overflow to major | **Accepted**, then revised in 5.4 to `max(64 Ki, old_blocks)` (C.11), with the overflow rules of 3.2 (bit cleared on a failed append, no logging while overflowed, the check inside the minor entry points, an authoritative rebuild) |
| R6 | The compile-active full trace for minors | **Dropped** (4.1). Gated on V2 green over boot and `make test` |
| R7 | Listed tenure on the second survival | **Second survival** (AGED bit) |
| R8 | Aging applies to every page with live > 0 | **Every live page** |
| R9 | Young births still charge the major trigger | **Keep**; measured separately |
| R10 | Global minors generational and tenuring | **Yes**; orphans promote at once |
| R11 | Nursery base and work scale | **Start at 3 MiB / 96 B**, include 4 MiB in the first A/B, tune on majors and promoted bytes, not only RSS |

---

## Appendix A. Raw-store audit table

Filled in by commit 5.1: one row per hit, classified as fresh, permutation,
nil or immediate, barriered, never-old container, or fixed, with file and
line.

**Scope** (widened after review finding 6). The 2.3 grep, plus:

- raw-pointer writes: `tup[i] =` inside a `bender_tuple_begin`/`_end`
  window, `bender_struct_put` on a begun struct, and stores through a
  `Bender *v = a->data` style alias;
- `->items[...] =`;
- `bucket->value =` (and `->key =`);
- `def->constants`, `->name`, `->source` and other FUNCDEF fields;
- **tracked generated C**: linalg_native_gen.c's 1,528 `f->data[...]` hits
  are fiber-stack stores (never-old container) but are listed as one row;
  the native fixtures are regenerated in 5.2 (1.5).

**Rows known at `f4130522f`** [C; the reviewer verified the rows marked (R)]:

| Site | Class |
|---|---|
| vm.c:3288 (scratch tuple `memcpy`) | fixed (2.3 item 1) |
| tools/loop-executor.ben:719 (`mkscr`) | fixed (item 2) |
| vm.c:2772 (`SET_UPVALUE` detached) | fixed (item 4) |
| fiber.c:1308, ev.c:4845, proc.c:3451 (`fiber->env->proto`) | fixed (item 7) |
| table.c:505, 516 (`bender_table_put_raw` via `bender_gc_touch`) | fixed (the touch fix) |
| vm.c:1214, 1250–1255 (raw profile puts: functions into long-lived profile tables through `bender_gc_touch`) | fixed (covered by the touch fix) (R) |
| table.c:675 (`table/setproto`, barriered at :679) | barriered (migrated to typed) |
| native_spec.c:113–117 (`bender_native_table_kv_set`, generic barrier) | barriered (migrated to typed) |
| table.c:389–390, 468–469, 485–486, 537–538 (`bucket->value =`) | barriered |
| array.c:378 (bulk push memcpy, barriered at :377) | barriered |
| array.c:533 (`array/remove` memmove) | permutation |
| gc_minor_reclaim.c:157, gc_sweep_heaps.c:83 | nil |
| tools/native-gen-alloc.ben:51 (young array fill) | fresh |
| `tuple_begin`/`_end` and `struct_begin` windows (all) | fresh: no window contains `bender_call`, `bender_pcall` or `bender_continue` (R) |
| native_link.c:93–176 (FFI alias: arrays moved into a fresh object; `d` gets an immediate cfunction) | fresh or immediate (R) |
| bytecode_optimize.c:204, 279 (funcdef compaction before publication) | fresh (R) |
| array.c:409 (`array/slice`) | fresh (R) |
| debug.c:347 | fresh, then a barriered `table_put` (R) |
| debug.c:459 | fresh (R) |
| marsh.c:1782 (nil into a fresh unmarshalled function; the def store at :1807 is fresh too) | fresh (R) |
| table.c:561 (`table/clone`; proto at :556) | fresh (R) |
| parse.c:516, asm.c:1005–1081, corelib.c:427, 496 | fresh (the implementer confirms that no safepoint lies between birth and store) |
| fiber.c:805–1115 (`fiber->data[...]`) | never-old container |
| linalg_native_gen.c (1,528 `f->data[...]`) | never-old container (fiber stacks) |

**Full audit at `47bc1c9cf` (commit 5.1, agent-implemented).** Every hit of
the 2.3 grep and of the widened scope that the table above does not already
classify. Line numbers are at `47bc1c9cf`, before the 5.1 edits.

| Site | Class |
|---|---|
| fiber.c:1308, ev.c:4845, proc.c:3451 (`fiber->env->proto`) | **fresh in fact**: `fiber->env` is a `bender_table(0)` born a few lines above, with no safepoint between (proc.c only calls `bender_table_get`). Barriered anyway, as item 7 asks (defence in depth); the `DROP_ENV_PROTO` mutant therefore has no failing test (see the 5.3 note below) |
| proc.c:3453 (`proto = NULL`) | nil |
| array.c:57, 181, 192 (constructors), corelib.c:427 (`array`) | fresh |
| array.c:247, value.c:765, 818 (nil fill on growth) | nil |
| array.c:260 (push, barriered at :263), 317, 332 (fill and push, :336), 496, 500 (insert, :505) | barriered |
| corelib.c:496 (`range`), tools/callgraph-tier-a-flow.ben:306 | immediate (numbers) |
| value.c:769, 822, 913 (`bender_put`, `bender_putindex`, native array put fast) | barriered |
| native_array_scan.c:95 | barriered (:96, migrated to the typed entry); the value is a number |
| buffer.c, inttypes.c:285, 288, native_fill_primitive.c:71, pp.c:57, 531, 536, ev.c:7086, 7208, 7228, marsh.c:1756, buffer.c:575, 676, 678 | not a reference (bytes into a buffer) |
| peg.c:525 (`sub_captures`) | fresh |
| peg.c:839–840 (tag compaction) | permutation (one object's elements move down) |
| peg.c:1539, 1557 (`new_grammar->proto`) | fresh (a clone born above; only `bender_table_put` between) |
| struct.c:42, 278 (`struct/to-table` chain) | fresh |
| table.c:72 (birth), 558, 563 (`table/clone`) | fresh |
| marsh.c:1908 (unmarshalled table proto) | fresh (unmarshal does not reach a safepoint; abstract `unmarshal` callbacks are C) |
| asm.c:639, capi.c:532, fn_multi.c:170–172, lazyseq_pull.c:88 (`def->constants`) | fresh (funcdefs built before publication) |
| ffi.c:871 (`d->constants[0] = wrapper`) | immediate (a cfunction) |
| vm.c:2803, 2805 (`fn->envs[i]`, `JOP_CLOSURE`) | fresh |
| parse.c:1221 (parser state array) | fresh |
| debug.c:347 | fresh (already listed) |
| gc_collect_scoped.c:96 (`node->data`) | not a heap object (malloc'd xfb bucket vector) |
| gc_minor_reclaim.c:172–173, gc_sweep_heaps.c:100–101, table.c:45–46, 451–452, wrap.c:173–174 | nil or immediate (tombstones and clears) |
| table.c:387 (native put fast), 468, 483–484, 535–536 | barriered |
| table.c:506, 515–516 (`bender_table_put_raw`) | fixed (the touch fix) |
| native_spec.c:114 | barriered (migrated to the typed entry) |
| struct.c:90–91, 119–120, 129 (`bender_struct_put` on a begun struct) | fresh |
| lazyseq.c:83 (`ls->items`), proc.c:2841 (mailbox items), proc.c:3731 | abstract payload (never old, 3.4) |
| vm.c:1458, 1497, 1500–1501, 1509, 1546, 1599, 1620, 1645, 1688, 1736, 1765, 1809, 1817, 1821, 1824 (PGO profile arrays) | immediate |
| vm.c:1537, 1629, 1661, 1835 | barriered (:1538, 1630, 1662, 1836, migrated to the typed entry) |
| vm.c:1677 | permutation |
| tools/mkimage.ben:1092 (`chunk_env->proto`) | fresh |
| tools/mkimage.ben:1140, 1145 | nil |
| tools/native-gen-alloc.ben:25 (young array `memcpy`) | fresh |

**5.3 note.** Nothing is old before 5.4, so the 5.3 test
(`test/c/test-gc-gen-barrier.c`, `make test-gc-gen-barrier`) forges OLD on a
listed container, stores through each path, and checks the log and V1
directly. Its mutants are `DROP_ARRAY_BARRIER`, `DROP_TABLE_BARRIER`,
`DROP_RECORD_BARRIER`, `DROP_SCRATCH`, `DROP_UPVALUE`, `DROP_TOUCH`,
`FILTER_DROP_ALL` and `STALE_REMEMBERED` (with `BENDER_GEN_TEST_REM_CAP=8`).
`DROP_ENV_PROTO` compiles but no test can catch it, because the three
containers are always fresh (above). The native `mkscr` emission is covered
by the generated-text check of the same target, not by a run.

## Appendix C. Implementation notes for 5.0–5.3 (agent-implemented)

Recorded by the implementing agent for the reviewer of 5.4+. Each item is a
place where the code differs from, or refines, the text above.

1. **ABI bump in 5.0.** `BENDER_NATIVE_ALLOC_ABI` 2 and
   `BENDER_NATIVE_FRAME_VERSION` 3 land with the header bits (5.0), not with
   the log (5.2); the literal generator guard lands in 5.2 as planned.
2. **Longjmp insurance flag.** Sections 3.2 and 4.4 conflict: the minor sets
   `rem_overflow` at detach, but while it is set `bender_gc_remember` returns
   at once, so tenure logging between detach and filter would be lost. The
   code uses a separate `rem_detached` flag, set by `bender_gc_rem_detach`
   and cleared by `bender_gc_rem_filter`. 5.4's minor entry points must test
   `rem_overflow || rem_detached` (and V1 skips while either is set).
3. **V2 form.** V2 (`bender_gen_verify_complete`) checks that the stamped set
   plus the old set is closed under marking edges: every non-old child of
   every old object (live or dead), and of every stamped non-old holder, is
   stamped. With the roots marked, that implies the claim of 4.7 without a
   second root enumeration (each minor kind has its own roots). It is not
   wired to a collection yet, because no generational minor exists before
   5.4; the C test exercises it directly.
4. **V1 wiring.** V1 runs at the start of `bender_collect_minor` and
   `bender_collect_fiber_minor` under `BENDER_GC_VERIFY` (cheap while the old
   lists are empty). The after-rebuild call comes with the rebuild in 5.4.
5. **Env proto stores are fresh** (appendix A): the `DROP_ENV_PROTO` mutant
   has no failing test.
6. **Tracked generated C.** `src/core/linalg_native_gen.c` is regenerated
   (guard lines only; `test-linalg-native-fresh` requires it). The stage0
   fixture was already stale at the base (poll-cache and inline-put lines);
   it is regenerated and its hash updated. The two archived
   `bench/results/current-game-aot-pgo-66192cee/*/native.c` files are
   patched textually with exactly the generator's new lines, since that
   build cannot be reproduced.
7. **Old-list accounting** (`old_blocks`, `old_bytes`, `old_large_bytes`)
   and `rem_peak` exist but nothing reports them to `gcstats` yet.

### C.8 Required items for 5.4 from the post-merge review of 5.0–5.3

The review was independent and done by Opus (an AI reviewer) on master
51b986ae8. The coordinator asked for these items to be folded into the 5.4
work and recorded here; the 5.4+ implementation notes follow in C.9.

#### Must fix before or with 5.4

1. Longjmp and major insurance (gc_remember.c:121-166):
   - Keep the detached work list in `ss` (`rem_work`, `rem_work_count`). A major frees it and clears `rem_detached`.
   - `bender_gc_rem_drop` sets `rem_overflow = 1`. The authoritative rebuild clears it, unless the rebuild itself overflowed.
   - Both `bender_collect_minor` and `bender_collect_fiber_minor` run `bender_collect()` when `rem_overflow || rem_detached`, next to `promotion_due`.
   - Add a `NO_DETACHED_MAJOR` mutant and a test that longjmps out of a minor.
2. native_link.c:153-160: on the FFI alias undo path, call `bender_gc_gen_barrier_container(&d->gc)` after `*d = saved`.
3. vm.c:2771-2780: move `vm_commit()` inside the non-immediate branch of SET_UPVALUE. This is optional and costs little.
4. Generic `bender_gc_barrier` has no OLD test. Add an assert or comment that callers pass only abstract payloads.
5. `bender_table_init_raw`: zero `gc.flags` explicitly, because `bender_gc_touch` reads it.
6. Add the captured-state leaf (`tools/native-captured-state-leaf.ben:155`, `v[4] = s[2]`) to the planned `as.values[` emitter check.
7. DROP_ENV_PROTO: keep the barriers and drop the mutant. Optionally add a HEAP_VERIFY assert `!(fiber->env->gc.flags & OLD)` at the three sites.
8. Release note or module-load ABI check: `bender_abstract_is_record` and `bender_abstract_gcobject` are inline in bender.h:2621. Prebuilt modules compiled against ABI-1 headers would misclassify records once REMEMBERED or AGED is set.

#### V2 before 5.4 (closure check plus V1 is sufficient, with these changes)

- Wire V2 in after marking and the deferred and env-queue drains, before the weak pass and the sweep (`BENDER_GC_VERIFY_OLD_HOLDERS`).
- The list walk must cover every list a minor sweeps: orphan and retired chains, parked lists, and proc fiber lists.
- Confirm that a FULL-mode fiber minor stamps other owners' objects. Otherwise restrict the non-old pass to the swept owner, so it gives no false positives.
- Derive the marker's children from the walker (`bender_gen_each_child`), or add a parity test. Add an edge-drop mutant (proto or funcdef defs) and a `NO_LOG_TRACE` mutant.
- In generational minors, replace `gc_verify.c`'s minor verifier, which treats unmarked holders as dead.
- Run `bender_gen_verify_complete_count` over the real lists.

#### 5.4 must include

- Mutants: NO_TENURE_LOG, NO_REBUILD, WEAK_OLD, NO_ROOT_CONTAINER, NO_AGING, NO_OLD_STOP, ENV_NEG_OFFSET, NO_OVERFLOW_MAJOR, NO_DETACHED_MAJOR, edge-drop, NO_LOG_TRACE.
- A run-time native `mkscr` test: a `--native` run with an old scratch array under V1.
- gcstats keys: :rem-peak, :rem-sticky, :old-blocks, :old-bytes, :old-large-bytes, :minor-marked, and promoted bytes.
- Old lists:
  - teardown frees them;
  - census and heap verify walk them;
  - the major sweep includes them;
  - the pre-clear and the stamp log cover them;
  - any collection that traces through old objects (majors, per-proc) leaves their stamps zeroed;
  - V1 runs after the rebuild.
- The `bender_weak_doomed` OLD fix, with the OLD test placed before the reachable test.
- Root containers: audit gc_roots.c and gc_collect_scoped.c for every C-root container (top_dyns, profile_table, proc_registry, native_leaf_originals, and any others found) and trace each one level deep.

#### Extra gates for 5.4 and 5.5

- `make test` (boot included) under `BENDER_GC_VERIFY=1 BENDER_GC_VERIFY_OLD_HOLDERS=1 BENDER_HEAP_VERIFY=1`.
- An ASan run of the gc suites.
- With `BENDER_GC_GENERATIONAL=0`, gcstats collection counts on binarytrees 16 must equal master's exactly.
- The million-process gates (K5).
- The K4 barrier cost on lru and json-serde.
- One GCC build. The coordinator ran a gcc-16 `-fsyntax-only` check of the 5.0–5.3 amalgamation and headers, and it was clean.

#### Follow-up outside 5.4

The generic barrier's container switch has no FUNCENV case (gc_barrier.c:190), so a detached environment gets no xfb record. This is pre-existing, the same hazard as gmp-scheduler §16.2.

### C.9 Implementation notes for 5.4 (agent-implemented)

Recorded by the implementing agent. Each item is a place where the code
differs from, or refines, the text above, or answers an item of C.8.

1. **Module.** `src/core/gc_gen_old.c` holds the tenure predicate, tenure,
   the major's old-list sweep and rebuild, the minor's log handling (begin,
   mark, verify, end), the teardown splice and the exit-time stamp check.
   `gc_gen_minor` lives in `BenderVM` (state.h); `bender_gen_minor_begin`
   sets it, the minor's end and every major's entry clear it.
2. **Major tenure.** `bender_sweep` sets `bender_gen_sweep_tenure`;
   `bender_sweep_kind` narrows it per list (globals and plain fibers yes, proc
   and strict fibers no) and `bender_sweep_list` tenures each marked
   tenurable survivor with its stamp intact. The young sweep tenures exact
   survivors the same way. The old-list sweep runs inside
   `bender_sweep_heaps(1)` after the pending drain and before the heap
   verifier, so it sees every tenure decision; it is fused with the rebuild
   (each survivor's REMEMBERED is assigned by `bender_gc_rem_assign`).
   `old_blocks` is recounted there; `old_bytes` and `old_large_bytes` move
   with tenure and death, so a surviving old object costs no page lookup (the
   e1 page-cache test pins the drain's cache ratio, and a page lookup per
   survivor broke it).
3. **Log tracing from the walker** (C.8 V2 item 4). A remembered object's
   children are found by `bender_gen_each_child` and marked through
   `bender_mark` (depth budget, deferral and the OLD stop apply). The C test
   adds a parity check: for an array, a tuple, a table and a struct with
   prototypes, a closure (function, environment, funcdef) and a record, the
   set the real marker stamps equals the walker's transitive closure. The
   edge-drop mutant `EDGE_DROP` (the walker skips a table's prototype) is
   caught by it and by the generational-minor case.
4. **Non-generational partial collections trace the log.** Per-proc
   collections and proc-fiber minors still trace fully, through old objects,
   and they also trace the children of every log entry (and of a work list
   a longjmp left detached). A log entry can be a dead old object whose
   non-old children only the log keeps alive; a trace from the roots never
   reaches them, and freeing them would leave dangling children that the
   next generational minor (which traces the entry) and V1 would read. This
   extends 4.1. `bender_collect_process` also runs a major when the log is
   incomplete.
5. **Longjmp insurance** (C.8 item 1). The detached work list is
   `ss->rem_work` / `rem_work_count`; `bender_gc_rem_drop` (major entry)
   frees it and clears `rem_detached`. The global minor, the fiber minor and
   `bender_collect_process` run `bender_collect()` when `rem_overflow ||
   rem_detached`. The C test longjmps out of a generational minor from an
   abstract's `gcmark` hook; `NO_DETACHED_MAJOR` is caught.
6. **Root containers** (C.8, 5.4 must include). Audit of `gc_roots.c` and
   `gc_collect_scoped.c`: the only GC containers marked as C roots and
   mutated by C code are `top_dyns`, `profile_table`, `proc_registry` and
   `native_leaf_originals`; each is traced one level deep at every
   generational minor. The other roots are C arrays of values (the root
   array, shadow roots, compiler state, ev queues, the park list, xfb
   entries) whose values are marked directly, the immutable code cache, and
   gcrooted tables mutated through `bender_table_put` (`abstract_registry`,
   `record_types`). V1 exempts the four containers, since a raw store into
   them is legal by design and invariant G does not cover them.
7. **V2 wiring** (C.8 V2). `bender_gen_minor_verify` runs after marking and
   the drains, before the weak pass and the sweep, and replaces
   `gc_verify.c`'s minor verifier in generational minors under
   `BENDER_GC_VERIFY` or `BENDER_GC_VERIFY_OLD_HOLDERS`. Its walk covers the
   globals, every census fiber's three lists (proc fibers and dead but
   unswept fibers, whose retired chains stay on them), the old lists and
   every young chain including the orphans; `sweep_pending` is empty outside
   a sweep and the quarantine holds only dead objects. A FULL-mode fiber
   minor calls `bender_mark_roots`, so it stamps other owners' reachable
   objects too and the non-old pass needs no owner restriction.
8. **Stamp check at exits.** A non-generational partial collection stamps
   old objects until its stamp-log end, so the heap verifier's "no stamp on
   an old object" check runs at every collection's exit
   (`bender_gen_verify_unstamped`); inside a generational minor any old stamp
   is still rejected.
9. **Equivalent mutants.** `ENV_NEG_OFFSET` cannot be caught: every marked
   environment goes through `bender_env_maybe_detach` right after its stamp,
   which turns a negative offset into a positive one or into an empty
   detached environment, so no environment with a negative offset is marked
   at a sweep and the two predicates decide alike. The predicate stays
   `offset == 0`. `DROP_ENV_PROTO` is removed and its barriers kept (C.8
   item 7). `NO_TENURE_LOG` and `NO_AGING` belong to 5.5: majors rebuild the
   log, and minors tenure only from 5.5.
10. **Review items 2-8.** The FFI alias undo logs an old funcdef
    (native_link.c); `JOP_SET_UPVALUE` commits only for a non-immediate
    value; the generic barrier documents that it takes abstract payloads
    only; `bender_table_init_raw` zeroes the header; the Makefile's
    `test-gc-gen-barrier` rejects emitted `as.values[...] =` stores and pins
    the captured-state leaf's one environment store (`v[4] = s[2]`, a
    number); the ABI consequence of the inline record test is a CHANGELOG
    note.
11. `promoted-bytes` counts tenure at majors too; `bender_debug_find` scans
    the old object list for funcdefs.
12. **A cheaper rebuild** (after the first A/B). Reassigning REMEMBERED on
    every old object at every major (4.6 step 6) walked every child of the
    whole old generation at each major: about 3 M instructions per major for
    the boot image's 12 K old objects, +17 M instructions (+5% to +19%) on
    the short micro rows, whose timing loop runs a major per iteration. The
    rebuild now walks every old object only when invariant G may be broken
    at the major's entry (the log overflowed, or a minor holding it never
    finished). Otherwise an old object without REMEMBERED has only old
    children, and no object turns non-old during a major, so only the
    objects this major tenured (they precede the entry heads of the old
    lists, since tenure prepends) and the remembered ones are walked. The
    `NO_REBUILD` mutant is still caught; the overflow tests exercise the
    full walk.
13. **The OLD stop after the marked test.** Each marker tests OLD after its
    already-marked test (the string and buffer markers gained that test), so
    the stop runs once per object rather than once per edge; an old object
    is never stamped in a generational minor, so the order changes nothing
    there. Its switch shares a thread-local block with the epoch
    (`bender_gc_mark_state`). With both changes a major on the boot heap
    costs about 4.3 M instructions against 3.8 M at the base (was 4.7 M);
    the rest is the old-list sweep and clear passes.

### C.11 Measurements of 5.4, and kill criterion K5 (agent-measured)

Measured by the implementing agent on 2026-12-14, base `73be1264e` against
the 5.4 commit, on a shared 16 GB machine with load 10-30 (instructions
retired are the gate; wall time and the lane rows' RSS are noisy). Native
rows are `--native --no-auto-pgo` AOT images run with `BENDER_NO_PROFILE=1`;
gcstats come from the same runs. The trigger is unchanged in 5.4 (that is
5.6), so peak RSS is not expected to fall yet.

| row | mode | base insns | 5.4 insns | ratio | base RSS MB | 5.4 RSS MB | majors | minors | fiber minors | tenured |
|---|---|---:|---:|---:|---:|---:|---|---|---|---:|
| binarytrees 16 | native | 13.07 G | 12.21 G | 0.934 | 118.5 | 115.5 | 3/3 | 2/2 | 10/10 | 414105 |
| binarytrees 16 | interp | 23.59 G | 22.98 G | 0.974 | 119.0 | 112.2 | 3/3 | 2/2 | 10/10 | 415837 |
| binarytrees-records 16 | native | 12.00 G | 11.11 G | 0.926 | 79.8 | 79.1 | 2/2 | 2/2 | 10/10 | 405220 |
| binarytrees-records 16 | interp | 23.62 G | 22.52 G | 0.953 | 77.4 | 77.3 | 2/2 | 2/2 | 10/10 | 405310 |
| merkletrees 16 | native | 16.44 G | 14.84 G | 0.903 | 150.4 | 145.1 | 2/2 | 2/2 | 10/10 | 405175 |
| merkletrees 16 | interp | 28.20 G | 26.43 G | 0.937 | 152.4 | 145.6 | 2/2 | 2/2 | 10/10 | 405199 |
| merkletrees-records 16 | native | 17.99 G | 15.63 G | 0.869 | 95.7 | 94.5 | 3/3 | 3/3 | 15/15 | 415936 |
| merkletrees-records 16 | interp | 36.85 G | 34.19 G | 0.928 | 92.5 | 94.5 | 3/3 | 3/3 | 15/15 | 413852 |
| lru 1000 1e7 | native | 91.34 G | 91.48 G | 1.002 | 30.3 | 29.9 | 49/49 | 10/9 | 29/29 | 60792 |
| lru-records | native | 77.45 G | 77.17 G | 0.996 | 29.4 | 28.6 | 58/58 | 23/22 | 43/43 | 69804 |
| json-serde | native | 12.19 G | 12.15 G | 0.997 | 74.3 | 76.5 | 2/2 | 0/0 | 3/3 | 287316 |
| nbody 8e6 | native | 27.38 G | 27.38 G | 1.000 | 11.6 | 11.3 | 0/0 | 0/0 | 0/0 | 0 |
| nbody-records | native | 171.43 G | 171.52 G | 1.001 | 11.6 | 11.5 | 0/0 | 0/0 | 0/0 | 0 |

K4 (barrier cost): lru +0.16%, lru-records -0.36%, json-serde -0.34%, all
within the +1% budget. `BENDER_GC_GENERATIONAL=0` (an amalgamation build
with the switch) reproduces the base's gcstats exactly on binarytrees 16
(interpreter): 3 majors, 2 minors, 10 fiber minors, 15 pauses, 2108988
blocks, 417264 live blocks, 7247 heap pages.

**After the major-cost fixes and the merge of master** (C.9 items 12-13,
tip `663a128a1` against the same base): total instructions over the 11
extended programs, the four record variants and the 9 micro rows (native
and interpreter) 0.9854 of the base. Tree rows 0.870-0.967; lru, json-serde,
nbody, sha256 and the numeric rows within +-0.6%. The short micro rows stay
+1% to +8% (fibonacci, parse_integers, mandelbrot, quicksort, pi_sum
native): each runs about 100 M instructions with five majors, and the first
major's tenure and log rebuild over the boot heap (about 3 M instructions,
once) plus the old-list sweep and clear (about 0.5 M per major) are a fixed
cost there. A major on the boot heap costs 4.3 M instructions against 3.8 M
at the base. Peak RSS is unchanged within noise, as expected before 5.6.

**The million-process gates (K5).**

| gate | base majors | 5.4 majors | base peak RSS | 5.4 peak RSS | note |
|---|---:|---:|---:|---:|---|
| rss-flat 100K / 200K / 400K | 48 / 92 / 181 | 48 / 92 / 181 | 31.4 / 31.6 / 31.3 MB | 31.2 / 31.2 / 31.1 MB | flat, instructions within 2% |
| spawn-exit 200K | 3 | 3 | 378 MB | 376 MB | |
| density 1M (lanes-1m-regression) | 31 | 31 | 1836 MB | 1831 MB | |
| wave 1M, BENDER_LANES=11 | 29 | 29 | 1.04-1.46 GB | 1.37-1.72 GB | RSS varies run to run (3 runs each) |
| wave 1M, BENDER_LANES=0 | **4** | **7** | 1.04-1.54 GB | 0.88-1.84 GB | majors stable over 3 runs each; RSS and instructions vary with load |

**K5 fires on the wave's major count.** The cause is measured: at the end
of the 5.4 run, gcstats report 1.60 M old objects and a remembered log of
400454 entries, exactly the cap `max(64 Ki, old_blocks / 4)` of R5. Each
waiting proc's closure environment holds its successor's proc handle, an
abstract, which is never old (R4), so every tenured environment is a
sticky log entry. The log reaches the cap, the rebuild overflows, and
every following partial collection runs as a major (design 3.2). With
the cap lifted (an amalgamation build with `-DBENDER_GEN_TEST_REM_CAP=4000000`)
the same run makes 4 majors, as the base does, with a log of 574256
entries, all sticky. So the extra majors come from decisions R4 and R5
together, not from a defect of the 5.4 code: an overflow of the log by
never-old children is not repaired by a major, whose rebuild overflows
again.

**Gates run on 5.4** (all green unless noted): clang `make -k test`
(exit 0, the new mutants and checks of `test-gc-gen-barrier` included);
`make test-callgraph-golden` (542 cases byte-identical); every
`test/suite-gc-*.ben` under `BENDER_GC_VERIFY=1 BENDER_GC_VERIFY_OLD_HOLDERS=1
BENDER_HEAP_VERIFY=1`; the same 22 suites with an ASan build (amalgamation,
`-fsanitize=address -mllvm -asan-stack=0`), arena off and on;
`test-gc-gen-barrier` and its cap-8 build under ASan, arena off and on
(`test-gc-young-pages` cannot run under ASan at any commit: its native
cursor case needs the inline young birth, which `BENDER_ARENA_ASAN` builds
switch off in `bender_young_native_cursor`); heap-verify runs (with V1 and
V2) of binarytrees, merkletrees and lru, array and record variants, VM and
native, arena off and on; `test-gc-gen-native-mkscr` (native scratch tuple
into an old array under the verifiers, generated-C mutant caught); a gcc-16
`-fsyntax-only` compile of `build/c/bender.c` (no errors, no warning in the
GC modules).

Following the coordinator's rule (a fired kill criterion stops the work),
5.5-5.7 are not implemented. Candidate remedies for the strong-tier review:
(a) revise R5 so that the cap is at least the old generation
(`max(64 Ki, old_blocks)`, 8 bytes per old object at most), since an
overflow caused by sticky entries cannot be repaired by a major; (b) revise
R4 and make proc handles (or abstracts without a `gcmark`) tenurable;
(c) the design's K5 action, restricting generational marking to the root
fiber and `ev/go` fibers until Step 4, which does not help this row, whose
closures are allocated by the root fiber.

### C.12 K5 resolved by remedy (a); follow-ups (agent-measured)

**Decision (coordinator, 2026-12-15).** Remedy (a) of C.11: the remembered
log's cap is `max(64 Ki, old_blocks)` by default (gc_remember.c). The log
dedupes by the REMEMBERED bit, so it never holds more than the old
generation; overflow now happens only when a grow fails.

**K5 rerun** (tip `a00fb5228`, base `73be1264e`, both measured in the same
session at load about 6-10; instructions for the lane rows depend on
scheduling):

| gate | base majors | tip majors | base peak RSS | tip peak RSS | base insns | tip insns |
|---|---:|---:|---:|---:|---:|---:|
| rss-flat 100K | 48 | 48 | 31.1 MB | 31.0 MB | 4.42 G | 4.36 G |
| rss-flat 200K | 92 | 92 | 31.2 MB | 31.2 MB | 8.64 G | 8.61 G |
| rss-flat 400K | 181 | 181 | 31.3 MB | 31.0 MB | 17.37 G | 17.52 G |
| spawn-exit 200K | 3 | 3 | 377 MB | 374 MB | 3.89 G | 3.88 G |
| wave 1M, LANES=0 (2 runs each) | 4, 4 | 4, 4 | 1.89, 1.86 GB | 1.81, 1.87 GB | 22.0, 22.5 G | 22.9, 22.3 G |
| wave 1M, LANES=11 (2 runs each) | 29, 29 | 29, 29 | 2.10, 2.16 GB | 2.02, 2.09 GB | 42.9, 41.9 G | 44.6, 42.5 G |
| density 1M | 31 | 31 | 1.84 GB | 1.89 GB | 49.4 G | 47.0 G |

The wave is back to the base's 4 majors. Its log holds 574256 entries, all
sticky (old closures holding proc handles); the vector grows by doubling
to 1048576 entries, so the bigger log costs **8 MiB** at 1M procs, and up
to 16 MiB for the duration of a minor, while the detached log and the new
one coexist. Peak RSS of the wave and density rows is within their
run-to-run spread (C.11's lower base wave numbers were taken at load
20-30).

**Follow-up (b), recorded, not done:** make proc handles, or abstracts with
no `gcmark`, no finalizer and not threaded, tenurable (decision R4). That
would shrink the sticky set the wave keeps in the log and the work each
minor spends tracing it. The ev.c generic-barrier sites must then pass the
abstract's GC header (2.3).

**Micro-row fixed cost, examined and left as is.** On the boot heap a major
costs about 4.3 M instructions against 3.8 M at the base (21 majors in a
row, slope). The candidates were weighed: skipping the old-list stamp
clear in the major's pre-clear saves about 50 K instructions per major (a
four-instruction loop over 12 K old objects), a tenth of the excess, at
the price of a dirty flag fed from three stamp-log paths; pre-tenuring the
boot heap at image load would move the first major's tenure and log walk
to every process start, including the programs that never collect. The
startup itself varies by about 4 M instructions from run to run in these
measurements (57-66 M with no collection, in both builds and in a
`BENDER_GC_GENERATIONAL=0` build of the tip), which is the same size as
the short rows' remaining +2% to +8%. The cause stays as C.11 states it:
the old-list sweep and clear (about 0.5 M per major) on rows of about
100 M instructions with five majors each.

**Final A/B** (tip `843fb2ec4`, code identical to `a00fb5228`, against
`73be1264e`; 11 extended programs, 4 record variants and 9 micro rows,
native and interpreter): total instructions 0.9875 (707.0 G against
716.0 G). binarytrees 0.938-0.956, merkletrees 0.880-0.953 (array and
record variants, native and interpreter); lru +0.8 to +0.9%, coro-prime-sieve
+1.5% (no collection runs in it; within its run-to-run spread),
everything else within +-0.4% except the short micro rows: fibonacci
1.046 / 1.023, parse_integers 1.054 / 1.078, mandelbrot 1.066 / 1.045,
quicksort 1.026 / 1.022, pi_sum 1.021 / 1.001 (native / interpreter), with
the cause above. Peak RSS unchanged within noise (5.6 has not landed).

**Gates on the final tip.** The full `make -k test < /dev/null` under `BENDER_GC_VERIFY=1 BENDER_GC_VERIFY_OLD_HOLDERS=1 BENDER_HEAP_VERIFY=1`, with `src/boot/boot.ben` touched so the boot image was regenerated under the verifiers: exit 0, all 290 suites, the C tests and all 16 mutants of `test-gc-gen-barrier` caught. Also green on this tip: every
`test/suite-gc-*.ben` under the three verifier switches, the heap-verify
runs (24 of 24), `test-gc-gen-native-mkscr` (mutant caught) and
`make test-callgraph-golden` (542 cases byte-identical).

### C.13 Fixes from the independent review of 5.4 (agent-implemented)

The review of tip `73594786e` (independent, Opus) approved 5.4 with these
required changes; each is its own commit.

1. **A longjmp out of a major** (should-fix). `bender_gc_rem_drop` empties
   the log at the major's entry without setting `rem_overflow`, unlike the
   C.8 item 1 text; C.9 item 5 did not record that. A raw longjmp before the
   old-list sweep then left an empty log with stale bits and no insurance
   flag, and the next collection could be a generational minor. Fixed in
   `bender_gen_major_begin`: after computing `full`, it sets `rem_detached`
   (not `rem_overflow`, which would stop `bender_gc_remember`, so a barrier
   during the major would no longer set REMEMBERED and the targeted rebuild
   would miss that holder); the old-list sweep clears it. Every partial
   collection then runs as a major, whose rebuild is full. Test:
   `test_major_longjmp` in `test-gc-gen-barrier`.
2. **The log walked while it grows** (should-fix). The non-generational
   partial collections traced `ss->rem` through a pointer and count taken
   once, while abstract `gcmark` hooks may append to and reallocate it. The
   walk re-reads both on every step.
3. **Entries appended between detach and filter** (doc). The filter keeps
   them although that minor did not trace their children. Recorded in
   `bender_gc_rem_filter`: only a barrier run by a `gcmark` hook or a
   finalizer during the collection appends there; in 5.4 minors tenure
   nothing.
4. **`BENDER_GC_STAMP_LOG=0` with `BENDER_HEAP_VERIFY=1`** (nit) aborted:
   with the log off, a partial collection that traced through old objects
   left their stamps. `bender_stamp_log_end` now zeroes the old lists'
   stamps in that diagnostic mode (O(old) per partial collection).
5. **"Never tenured" wording** (doc). Proc and strict fibers' own lists are
   never tenured, but a dead proc's leftovers move to the global lists and
   the next major may tenure them unless ISOLATED. That is benign (they
   survived a full trace, and only majors free old objects, as before for
   leftovers on old-age pages); 3.4 and `bender_sweep_kind` now say so.

### Step 5.5 preflight (agent-audited)

- A sealed cursor still resolves to its original page via
  `bender_young_top_page(top)`, even at page end. Sync, the read-only young
  walk, and cursor validation all currently derive extent directly from
  `young_top`. Change them together: the sealed cursor's true extent is
  `bump`. Otherwise slack at the page end looks like births or slots.
  After a refill the older aging page remains on `owner_prev`.
- `bender_young_chain` currently retains only a reset cursor and detaches
  every other cursor. Add an aging outcome distinct from reset and
  promotion. Handle an aged head or interior page surviving a later
  collection without dropping any retained links. Reset and reserve reuse
  must clear the aging byte.
- Only inspect children of freshly stamped holders on aging pages. The
  current generational verifier does this for ordinary young slots;
  `bender_gc_verify_young_holder` also has a legacy page-age fallback.
  Keep `aging` separate from the slab's `age` and audit that callback for
  non-generational partial collections. Header-only walks may still count
  the full extent, which includes slots whose cleanup is deferred.
- Minor tenure cannot use the major's stamp cleanup: the new old object
  needs a zero stamp even with stamp logging disabled. Register reference
  holders in the attached log before `bender_gen_minor_end`, which already
  filters attached entries and detached work after both sweeps. Preserve
  overflow escalation and the 5.4 major path.
- Keep the owner and reclaim checks ahead of listed aging. A mark from a
  different owner's scan is insufficient to move an object to the
  shared old lists. Add exact first- and second-minor assertions, a newly
  old holder with a younger child, and weak-overflow coverage before
  qualifying runtime changes. Reuse the existing page fixture for
  closed-cursor refill and stable pointer identity.

The AI-authored Step 5.4 control capture used `7fdc7aa3c` (runtime
`b030c67fd`), with profiling disabled. These are single-run whole-process
diagnostics; they are not a candidate A/B or a cross-runtime comparison.

| K5 workload | Retired instructions | Peak RSS | Majors (counter run) |
|---|---:|---:|---:|
| RSS-flat, 100K / 200K / 400K | 4.355 / 8.618 / 17.036 G | 29.53 / 29.53 / 29.73 MiB | 48 / 92 / 181 |
| Spawn/exit, 200K in buckets of 5K | 3.836 G | 357.72 MiB | 3 |
| Wave, 1M, lanes 0 / 11 | 22.037 / 42.863 G | 1,771.69 / 2,010.30 MiB | 4 / 29 |
| Parked density, 1M (`bench/results/g1a-arena/density.ben`) | 18.102 G | 1,634.92 MiB | 5 |

Both waves had the exact expected result. Each RSS-flat run ended with
one registered PID. Major counts sum the root VM and worker lanes in
separate instrumented runs; those copies and logs are in `counters/`.
Commands and raw receipts are in
`/private/tmp/bender-pgo-admission/build/g155-k5-baseline/`;
`results.json` SHA-256:
`1e6d634d97bc04d8a70ee6215bead54c6ff0e45b22159779f81fb25bf88c7460`.

### C.14 Implementation notes for 5.5 (agent-implemented)

1. **The aging byte.** `BenderSlabPage.aging` takes one of the spare header
   bytes. An aging page stays young; `bender_young_sync` skips it (its bump
   is already charged) and the enumeration takes its extent from `bump`.
2. **The aging cursor.** When the cursor page ages, it stays the chain head
   and the cursor, with `young_top` at the end of its last whole slot (not
   the page end: 4032 bytes are not a multiple of every class, and the young
   verifier requires a slot boundary). The room test then sends the next
   birth to a fresh page, linked above the aging one. Aging pages stay on the
   chain, relinked in order; when the cursor page itself was promoted, the
   first aging page becomes the head and the cursor, so the chain stays
   enumerable from `young_top`.
3. **Listed objects on any page.** The list sweep of a generational minor
   ages (AGED) and then tenures every marked tenurable survivor on the lists
   it sweeps, whatever its page (the design restricted this to objects the
   sweep could free). Tenure only moves an object to the old list, so this is
   sound, and it saves a page lookup per survivor. Malloc-large objects,
   which minors never free, are tenured the same way.
4. **No page aging.** Under generational collection a global minor no longer
   ages listed pages or charges their promotion: the generation is the OLD
   bit and tenure feeds promotion pacing. Page ages stay 0 after a major, so
   minors may free any unmarked listed object (their marking is complete).
5. **Tenure at minors** zeroes the stamp at once (a minor's sweep decisions
   do not read it again) and logs a reference holder; the end-of-minor
   filter drops it when every child is old. Orphan chains promote at once
   with tenure at global minors.
6. **Promotion pacing at fiber minors** runs only when generational
   collection is on, so the `BENDER_GC_GENERATIONAL=0` build keeps the
   collection counts of the base.
7. **Mutants** `NO_AGING` and `NO_TENURE_LOG` are caught by the C test's
   minor-tenure case (an aged holder after one minor; a holder tenured with
   a young child must be logged, or V1 aborts at the next minor).
8. **Tests that assumed page-age generations.** `suite-gc-barrier-pages`
   (case 4) gets its old container from a major, since minors no longer age
   pages and a global minor does not sweep a live fiber's young pages; "old"
   there is the page age or the OLD bit. `test-gc-alloc-fast-parity` asserts
   the aged strict cursor page only without generational collection.
   `test-record-gc` makes its record old with a major and checks the
   remembered log instead of the page dirty bit (its no-barrier mutant is
   still caught). The young-pages mutant `PROMOTE_UNLISTED` now also skips
   filing tenured survivors, which is where a promoting exact page sends
   every young type since 5.5.
9. **A/B of 5.5 alone** (against `b030c67fd`, native and interpreter):
   instructions 0.986-1.000 on the tree, lru, nbody and json-serde rows
   (total 0.9978); promoted bytes halve (the page-age count is off); peak
   RSS flat except json-serde, 81 to 93 MB: an aging page keeps its dead
   slots one more minor, which with the 8 MiB plain-fiber nursery of the
   base trigger doubles the nursery's residency. 5.6's smaller nursery is
   the intended fix.

#### Independent fixture on the integrated candidate

The AI-authored fixture at `68be52fa1` exercises the page path in
addition to the listed-object test. A live array shares a page with a
dead sibling that owns spilled storage. After a minor, syncing the sealed
cursor leaves the extent and block count unchanged. The next native bump
must decline. A child then born into the next generation of allocations
has only the parent as a root. The second minor tenures and remembers the
parent, the third tenures the child and removes the parent from the log,
and a major preserves both identities and values. All eight combinations
of arena, stamp logging, and generational collection passed; the disabled
build checks reachability without imposing the new aging policy.

The active `bender_sweep_fiber_owned` path delegates to
`bender_sweep_proc_owned` for the collecting fiber only. The old census
loop in that function is disabled. `bender_gen_minor_begin` is passed
false for proc and strict fibers; a global minor walks only global lists.
The broader rule in item 3 therefore does not age a live proc's lists
when another fiber collects.

#### Step 5.5 standalone measurements (agent-generated)

At runtime `71b6d8815` versus `7fdc7aa3c`, the same generated image
and native sources were linked against the respective static archives,
with JIT and automatic PGO off. All 66 runs (three alternating pairs per
extended workload) matched both the expected output and each other within
each workload. The sum of the eleven median instruction counts was
212.902 G → 212.572 G (−0.16%). Binarytrees and merkletrees were −1.07%
and −1.31%; LRU and JSON were −0.03% and +0.14%. JSON peaked at
61.67 → 81.66 MiB resident and 71.98 → 82.69 MiB footprint. RSS varied
under load; the footprint increase also appears in the earlier control
above. The generated C and executables were cleared.

The first process-scale comparison ran under mismatched memory pressure.
The 1M wave at `BENDER_LANES=0` returned 1M and recorded four majors
in both builds, but instructions rose 22.037 → 57.515 G while page
reclaims rose 149,457 → 2,480,053 and involuntary context switches
2,678 → 572,294. RSS dropped 1,772 → 827 MiB while peak footprint
remained 1,792 → 1,765 MiB. Do not treat this RSS drop as a saving
or use the unmatched runs to pass K5. Receipts under
`/private/tmp/bender-pgo-admission/build/`: `g155-native-merit/`,
`g155-k5-baseline/` and `g155-k5-candidate/`.

The GCC 16 amalgamation syntax check, 542 byte-identical goldens and
VM inline gate passed. With `BENDER_GC_GENERATIONAL=0`, interpreter
binarytrees 16 matched expected stdout and both builds reported 3 majors,
2 global minors, 10 fiber minors and 0 proc collections.

#### Step 5.5 matched recheck (agent-generated)

The same two checkouts (`7fdc7aa3c` and `2d1dc306b`) ran alternating
whole-process pairs. Ratios are candidate/base medians; wall times are
unqualified. The last two cases have both the initial three pairs and a
five-pair recheck starting in reverse order. A server restart interrupted
the recheck after two density pairs; the remaining three used the same
verified binary hashes. All wave results and parked counts were 1M.

| Case | Pairs | Instructions | Peak RSS | Peak footprint |
|---|---:|---:|---:|---:|
| RSS-flat 100K | 3 | 0.9956 | 0.9968 | 0.9959 |
| RSS-flat 200K | 3 | 1.0055 | 0.9974 | 0.9967 |
| RSS-flat 400K | 3 | 1.0036 | 0.9995 | 1.0033 |
| Spawn-exit 200K | 3 | 1.0099 | 0.9983 | 0.9983 |
| Wave 1M, lanes 0 | 3 | 0.9978 | 0.9797 | 1.0014 |
| Wave 1M, lanes 11 | 3 | 1.0013 | 1.1760 | 0.9995 |
| Wave 1M, lanes 11 | 5 | 0.9969 | 1.0004 | 1.0001 |
| Parked 1M | 3 | 1.0394 | 1.0363 | 0.9983 |
| Parked 1M | 5 | 0.9936 | 1.0121 | 1.0014 |

The 2.61× single-lane instruction spike did not reproduce. Separate wave
counter runs reported 4 majors at lanes 0 and 29 across lanes at lanes 11
in both builds. Density RSS still merits tracking (+1.21% on recheck).
Receipts: `build/g155-k5-paired/` and `build/g155-k5-recheck/` in the
task worktree. These are GC controls, not comparisons against Go or Erlang.

All 29 additional paired output checks passed (`build/g155-rows/`).
Summed instructions changed by −0.07% native and −0.30% interpreted on
the eight isolated micro rows plus the extra matrix loop, and −0.02%
interpreted on the eleven extended rows. The largest instruction increase
was 1.67% (native Fibonacci). JSON RSS was also up 14.22% interpreted;
track this in 5.6. All 44 ASan GC suite runs passed (arena off/on,
stack instrumentation disabled). Generated benchmark C and binaries
were removed; the sanitizer compiler build and logs were retained.

## Appendix B. Changelog

- **Revision 2** (after the independent review "approve with required
  changes"), AI-authored:
  1. The FUNCENV tenure predicate is `offset == 0`. Env child walkers branch
     on `offset`. New mutant `ENV_NEG_OFFSET`.
  2. Overflow: the bit is cleared on a failed append; there is no logging
     while overflowed; the `rem_overflow` check sits inside both minor entry
     points; the flag is set at minor start and cleared at minor end; the
     major rebuild assigns REMEMBERED on every old object. New mutants
     `STALE_REMEMBERED` and `NO_OVERFLOW_MAJOR`.
  3. `gc_live_bytes` adds only old large bytes (no double count).
  4. The ABI fail-closed check is a literal generator guard plus
     regenerated tracked fixtures.
  5. Per-survivor tenure predicate in page promotion, with a static assert;
     aging pages are opaque outside a collection.
  6. Appendix A widened and the open hits classified.
  - Folded suggestions: the record stamp site (gc_record.c:63); the
    `bender_native_table_kv_set` attribution; the kill switch forced to 0
    under `BENDER_NURSERY_PAGES=1`; the fallback work count; per-minor fixed
    costs and majors and promoted bytes in the A/B; the binarytrees
    check-tree note.
  - Decisions R1–R11 are recorded in section 10.

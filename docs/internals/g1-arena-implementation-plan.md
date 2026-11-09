# G1 per-lane GC arena: implementation plan (G1a, G1b, G1c)

Status: G1a and G1b are implemented. The arena is **on by default on
macOS** and off by default on Linux, Windows, other platforms and
AddressSanitizer builds, until their trim paths are tested.
`BENDER_GC_ARENA=0|1` overrides the default everywhere. Results:
[g1a-arena](../../bench/results/g1a-arena/README.md),
[g1b-trim](../../bench/results/g1b-trim/README.md). G1c is still a plan.
The text below is the original plan: every `file:line` is at
**`4936721d`** unless marked otherwise. Parent design: [goose-derived-design.md](goose-derived-design.md)
§1.1 and §2. Its resolved decisions (`f2471c93`) fix:

- 64 GiB per lane, halving on refusal down to 64 MiB, then malloc pages;
- 32-bit and iOS builds run without the arena;
- automatic trim at majors with a hot reserve;
- the macOS trim method is chosen by benchmark;
- one implementing agent at a time.

Ranking input: the
[allocation census](../../bench/results/alloc-census-fb62f304/README.md).

The machine the gates run on is an Apple M2 Pro. **macOS arm64 has 16 KiB
OS pages** while `BENDER_SLAB_PAGE_SIZE` is 4 KiB (gc.c:1339). Every
commit and trim decision below is made in OS pages ("units": 4 slab pages
on that machine, 1 on x86-64 Linux).

---

## 0. What exists today (the code G1 replaces)

| piece | site | behavior |
|---|---|---|
| page size, mask, magic | gc.c:1339-1342 | 4 KiB pages; `ptr & ~0xFFF` finds the header |
| size classes | gc.c:1347 | 32 to 512 B; larger objects take the malloc path in `bender_gcalloc` (gc.c:2850) |
| page header | `BenderSlabPage`, gc.c:1369-1393 | `next, magic, class_index, age, dirty, bump, owner, mixed, isolated` (40 B) |
| slab state | `BenderSlabState`, gc.c:~1398-1472; created lazily by `bender_slab_state` (gc.c:1497) | per VM through `bender_vm.slab_state` (state.h:348): class page lists `pages[]`, cursors `cur[]`/`shy_cur[]`, freelists `young_free`/`old_free`/`strict_free`, hash directory `dir`, xfb, census |
| page source | `bender_slab_page_alloc`/`free`, gc.c:1518-1536 | `posix_memalign(4096, 4096)` / `_aligned_malloc` |
| directory | gc.c:1559-1631 (`dir_hash`, `dir_lookup`, `dir_grow`, `dir_insert`) | open-addressed hash; grow-only, no deletion |
| lookup | `bender_slab_page_for`, gc.c:1633-1647 | hash probe, then magic/class/bump/bounds checks |
| lookup callers on hot paths | `bender_gc_barrier` gc.c:2620 (container at :2705, value at :2766); `bender_gc_minor_skip` gc.c:2578 (every array marked in a minor); `bender_slab_obj_old`/`obj_owner` gc.c:1651/1691 (every unmarked block in a minor or scoped sweep, `bender_sweep_list` gc.c:1107); `bender_gc_release` gc.c:1982; `bender_gc_scoped_immune` gc.c:2554; `bender_gc_touch` gc.c:2563; pinning gc.c:1716 | |
| page claim | `bender_slab_alloc` gc.c:1801; bump path gc.c:1913-1952 (`page_alloc` :1916, header init, `dir_insert` :1944, list link :1948, `*curp = page` :1949, `bump +=` :1952); freelist pop gc.c:1825 | |
| page release | only `bender_slab_free_pages` (gc.c:2009, from `bender_clear_memory` gc.c:4192) and the insert-failure path :1944 | **pages are never returned while the VM lives** |
| major end | `bender_sweep` (gc.c:1232): quarantine drain, then `bender_slab_major_reset` (gc.c:1301 → :2068, which calls `merge_free` :2050) | |
| verifier | `bender_slab_dir_verify` gc.c:2244 (under `BENDER_HEAP_VERIFY`) | |
| VM teardown | `bender_deinit` vm.c:4274 → `bender_clear_memory` (vm.c:4344) → free `slab_state` (vm.c:4355) | |
| lanes | lane thread body proc.c:906 sets `bender_vm.lane_id` (proc.c:909) **before** `bender_go_thread_subr` → `bender_init` (ev.c:4963) | lane ids 1..64, plus main = 0 (proc.c:86) |

---

## 1. Design summary

```
BenderLaneArena (one per VM that allocates; hung off BenderSlabState)
 base                                           base+hw          base+reserve
  |<-- committed, RW (grows in 1 MiB chunks) -->|<-- PROT_NONE / MEM_RESERVE ->|
  | slab pages (4 KiB, header in page) ...      |                              |
 side tables (raw malloc, grown with hw):
   free_bits[]   1 bit per 4 KiB page: page is empty and off every class list
   trim_bits[]   1 bit per unit: unit is trimmed (OS pages given back)
   unit_live[]   1 byte per unit: count of non-empty slab pages in the unit
```

- **Membership is address arithmetic.** A pointer is in this VM's arena iff
  `(uintptr_t)(p - base) < hw`. Its page is `p & ~0xFFF` and its unit is
  `(p - base) >> unit_shift`. The header stays in the page, so every reader
  of `owner`/`mixed`/`age`/`dirty`/`isolated` is unchanged.
- **Fallback pages** (arena refused, exhausted, or `BENDER_GC_ARENA=0`) go
  through today's `posix_memalign` and hash directory, unchanged.
  `page_for` tries the arena range first, then the directory only if
  `dir_count > 0`.
- **New header fields** (repacked; the header stays ≤ 48 B):
  - `uint16_t live`: occupied slots;
  - `uint8_t in_arena`;
  - `uint8_t cursor`: the page is some cursor's current bump page.

  No class loses a slot at 48 B:

  | class (B) | slots/page at 40 B | at 48 B |
  |---|---:|---:|
  | 32 | 126 | 126 |
  | 64 | 63 | 63 |
  | 96 | 42 | 42 |
  | 128 | 31 | 31 |
  | 192 | 21 | 21 |
  | 256 | 15 | 15 |
  | 384 | 10 | 10 |
  | 512 | 7 | 7 |

  A `_Static_assert` pins these counts.
- **Code location:** new `src/core/arena.c` + `src/core/arena.h`. The seam:
  the lane page provider (OS reservation, commit, trim, budget), used by the
  slab now and by P3 pools later (G1c). It is added to:
  - `BENDER_CORE_SOURCES` (Makefile:174);
  - `BENDER_LOCAL_HEADERS` (Makefile:163);
  - the amalgamation lists in boot.ben, `local-headers` (~7378-7388, after
    `"src/core/gc.h"` at 7381) and `core-sources` (~7391-7432, after
    `"src/core/abstract.c"` at 7392).

  The slab logic stays in gc.c.

---

## 2. G1a: reservation and lookup

### 2.1 Steps

**A1. `arena.h` / `arena.c`: reserve, commit, budget.**

```c
typedef struct BenderLaneArena {
    char    *base;          /* page-aligned reservation start */
    size_t   reserve;       /* bytes reserved (after halving) */
    size_t   hw;            /* bytes handed out as pages so far (high water) */
    size_t   committed;     /* bytes committed (chunk-rounded, >= hw) */
    unsigned unit_shift;    /* log2(max(OS page, 4096)) */
    uint64_t *free_bits, *trim_bits; uint8_t *unit_live;  /* G1b; raw malloc */
    size_t   free_hint;     /* lowest possibly-free page index (G1b) */
    size_t   n_free, n_trimmed_units;                       /* stats */
} BenderLaneArena;

int   bender_arena_init(BenderLaneArena *a, size_t want);   /* 0 = refused, use fallback */
void *bender_arena_page(BenderLaneArena *a);                /* one 4 KiB page or NULL */
void  bender_arena_destroy(BenderLaneArena *a);             /* one munmap / VirtualFree */
```

- **Reserve on POSIX:**
  `mmap(NULL, want, PROT_NONE, MAP_PRIVATE|MAP_ANON|MAP_NORESERVE, -1, 0)`.
  On `MAP_FAILED`, halve `want` (rounded down to 1 MiB) and retry, down to
  64 MiB; below that, return 0. `MAP_NORESERVE` keeps Linux heuristic
  overcommit from charging the later `mprotect`. macOS ignores it.
- **Reserve on Windows:** `VirtualAlloc(NULL, want, MEM_RESERVE, PAGE_NOACCESS)`,
  with the same halving.
- **Commit granularity: 1 MiB chunks** (256 slab pages; 64 OS pages on
  arm64). When `hw + 4096 > committed`:
  - POSIX: `mprotect(base+committed, 1 MiB, PROT_READ|PROT_WRITE)`;
  - Windows: `VirtualAlloc(base+committed, 1 MiB, MEM_COMMIT, PAGE_READWRITE)`.

  There is one syscall per 256 pages. The RW prefix is a single growing
  region, so VMAs stay at two: Linux merges adjacent RW ranges. A failed
  commit (strict overcommit, `ENOMEM`) returns NULL, and the caller falls
  back to `posix_memalign` for that page.
- **Process budget:** a static `_Atomic size_t bender_arena_reserved`.
  - Default cap: 8 TiB, overridable by `BENDER_GC_ARENA_BUDGET`.
  - Linux additionally caps it at VA/16, where the VA width is estimated
    once from the highest `[stack]` address in `/proc/self/maps`. A 39-bit
    arm64 kernel has 512 GiB of user VA, which gives a 32 GiB budget.
  - `RLIMIT_AS` (when set) caps it at a quarter of the limit.
  - A reservation that would exceed the cap is shrunk to fit, or refused.
- **Per-VM size:** `lane_id > 0` (already set before `bender_init`,
  proc.c:909) or the first VM in the process gets 64 GiB
  (`BENDER_GC_ARENA_RESERVE`). Every other VM (`thread/new`, ev worker
  threads, all `lane_id == 0` after the first) gets 1 GiB
  (`BENDER_GC_ARENA_THREAD_RESERVE`). Otherwise 1,000 `thread/new` VMs
  would ask for 64 TiB.
- **Compile-time off:** `BENDER_NO_GC_ARENA` on 32-bit
  (`UINTPTR_MAX <= 0xFFFFFFFF`) and iOS (`TARGET_OS_IPHONE`).

**A2. Hang the arena off the slab state.**

- Add `BenderLaneArena arena; int arena_on;` to `BenderSlabState`, as the
  **first** fields, so `page_for` loads `ss->arena.base`/`hw` from the same
  cache line as today's `dir_count`.
- Initialize lazily in `bender_slab_state` (gc.c:1497):
  - `arena_on = !BENDER_NO_GC_ARENA && env BENDER_GC_ARENA != "0"`, read once
    per VM with `bender_env_flag_once`;
  - then `bender_arena_init`.

  Reservation therefore happens at a VM's first page claim, inside
  `bender_init`. A VM that never allocates reserves nothing.
- No `state.h` change.

**A3. Carve pages.** Split `bender_slab_page_alloc` (gc.c:1518) into
`bender_slab_page_alloc(int *in_arena)`:

1. If `arena_on`, take `bender_arena_page(&ss->arena)`. G1a takes only the
   bump, `hw += 4096`; G1b inserts the reuse of free and trimmed pages here.
   Set `*in_arena = 1`.
2. Otherwise, or when that returns NULL, use today's `posix_memalign` and set
   `*in_arena = 0`.

In `bender_slab_alloc`'s bump path (gc.c:1916-1947):

- set `page->in_arena`, `page->live = 0`, `page->cursor = 0` next to the
  existing header init (:1921-1942);
- call `bender_slab_dir_insert` (:1944) **only when `!in_arena`**.

`bender_slab_page_free` (gc.c:1530) becomes a no-op for arena pages. Only
fallback pages are freed individually.

**A4. Lookup.** `bender_slab_page_for` (gc.c:1633) becomes:

```c
static BenderSlabPage *bender_slab_page_for(void *ptr) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return NULL;
    uintptr_t off = (uintptr_t) ptr - (uintptr_t) ss->arena.base;
    BenderSlabPage *page;
    if (off < ss->arena.hw) {                    /* one sub + one cmp */
        page = (BenderSlabPage *) ((uintptr_t) ptr & BENDER_SLAB_PAGE_MASK);
        if (page->magic != BENDER_SLAB_MAGIC) return NULL;  /* free/trimmed page */
    } else {
        if (0 == ss->dir_count) return NULL;     /* no fallback pages: done */
        uintptr_t base = (uintptr_t) ptr & BENDER_SLAB_PAGE_MASK;
        page = bender_slab_dir_lookup(ss, base);
        if (NULL == page || page->magic != BENDER_SLAB_MAGIC) return NULL;
    }
    /* existing class/bump/slot-bounds checks, unchanged (gc.c:1642-1646) */
    ...
}
```

- With the arena off, `base == NULL` and `hw == 0`, so `off < 0` never holds
  and behavior is exactly today's.
- Pages handed out but free (G1b) carry `magic = 0`, written before they
  leave their class list, so they never read as slab pages.
- A pointer from another lane's arena is out of range, then absent from this
  VM's directory, so `page_for` returns NULL. That is today's behavior for
  foreign pages (lane isolation, gmp §13.1).

**A5. Barrier.** `bender_gc_barrier` (gc.c:2620):

- **Required:** none. Its two lookups (:2705 container, :2766 value) take the
  new path automatically.
- **Optional, a separate commit only if the microbenchmark shows a gain:**
  hoist `ss` into one local shared by both lookups (one TLS load instead of
  two) via an inline `bender_slab_page_for_ss(ss, p)`.
- The strict-export block before :2705 reads header bits only and is
  unchanged.

**A6. Teardown.** In `bender_slab_free_pages` (gc.c:2009):

- walk the class lists as today, but free only fallback pages
  (`!page->in_arena`);
- then `bender_arena_destroy(&ss->arena)`: one `munmap(base, reserve)` or
  `VirtualFree(base, 0, MEM_RELEASE)`, free the side tables, and subtract
  from the budget.

This runs inside `bender_clear_memory` (gc.c:4192) after every block's
deinit/release (gc.c:4174-4190), before `slab_state` is freed (vm.c:4355).
Debug mode `BENDER_GC_ARENA_TEARDOWN=protect` instead uses `mprotect` to
`PROT_NONE` and keeps the VA, so any access after teardown faults
deterministically. The fiber grow-on-fault handler, `bender_growstack_segv`
in fiber.c (~140), chains unknown faults to the old action, i.e. a crash.
Add one recognizable message there for faults inside a destroyed or
uncommitted arena range: `bender: access to released GC arena`.

**A7. Verifier and introspection.**

- `bender_slab_dir_verify` (gc.c:2244): count listed arena pages separately.
  The check becomes `listed == dir_count + arena_listed`. Each arena page
  must be in range, below `hw`, carry magic, and not be set in `free_bits`
  (G1b).
- New `debug/arena-stats`, registered beside `debug/page-info`
  (debug.c:673). It returns `@{:on :reserve :hw :committed :listed-pages
  :free-pages :trimmed-units :fallback-pages :unit-bytes}` plus
  `:os-resident`:
  - macOS: `proc_pid_rusage(RUSAGE_INFO_V2).ri_phys_footprint` and
    `ri_resident_size`;
  - Linux: `/proc/self/statm`;
  - Windows: `GetProcessMemoryInfo`.

  Tests and benches read RSS through this instead of `ps`, which the
  sandbox blocks (cross-runtime-wave-dd1d66e8 README).

### 2.2 Interactions

- **Shy cursor (`35befbb2`, gc.c:1899-1912), construction `cur[]`, private
  `nursery_cur[]`:** unchanged. G1 changes only where a fresh page comes
  from. Hybrid pages are still stamped owner 0 / mixed (:1940-1941). §14's
  "never a private page per small proc" holds by construction.
- **Mixed/owner/isolated pages:** header fields, unchanged. The owner-0
  barrier rule (`0f9e4264`, the shared-container branch after :2766) and the
  strict export rule (before :2705) keep reading the same bits.
- **Code-cache pinned pages** (`bender_gc_pin_obj_shared`, gc.c:1716; flips
  `mixed`): unchanged. In G1b a pinned object is live, so its page has
  `live > 0` and is never freed.
- **Large objects:** still `bender_malloc` (gc.c:2850). They are out of range
  and absent from the directory, so they read "old / owner 0" exactly as
  today.
- **Fork:** the child inherits the mapping. Nothing to do. The growstack
  `atfork` handler (fiber.c:120) is unrelated.
- **ASan:** default `BENDER_GC_ARENA=0` when `BENDER_ASAN` is defined
  (fiber.c:44-50 pattern), so ASan's allocator still sees every page.
  `make asan-arena` (a new target) forces the arena on, and poisons free
  slots and free pages with `ASAN_POISON_MEMORY_REGION` in the
  release/purge paths. Slot-level coverage is then *better* than today's
  `posix_memalign` pages, whose free slots ASan cannot see.

### 2.3 Address-space budget (64 lanes + main)

| VMs | reservation each | total | share of 128 TiB user VA (macOS arm64/x86-64, Linux x86-64 47-bit) |
|---|---:|---:|---:|
| main + 64 lanes | 64 GiB | **4.06 TiB** | 3.2% |
| + 100 `thread/new` VMs | 1 GiB | +0.1 TiB | |
| 39-bit arm64 Linux (512 GiB VA) | budget 32 GiB: halving gives the first lane VMs ≤ 32 GiB, later ones 64 MiB, then fallback | ≤ 32 GiB | 6% |

**Committed memory is only what is touched**, in 1 MiB chunks, so idle
lanes cost at most one chunk.

### 2.4 Tests (failing first), switches, coverage

1. `test/suite-gc-arena.ben`:
   - `(debug/arena-stats)` reports `:on true`, `:hw > 0` and
     `:fallback-pages 0` after boot. Fails before: the cfun does not exist.
   - `(debug/page-info x)` agrees for arena and fallback objects.
   - With `BENDER_GC_ARENA=0` in a child, `:on false` and the whole suite
     passes.
2. **Lookup equivalence** (`BENDER_HEAP_VERIFY=1`): in debug builds,
   `page_for` also probes the directory for arena pointers and asserts both
   agree (NULL from the directory, a non-NULL page from the arena).
   suite-gc-stress, suite-gc-minor, suite-gc-slab-pages, suite-process-heaps
   and suite-gc-owner0-barrier pass under `BENDER_GC_VERIFY=1` +
   `BENDER_HEAP_VERIFY=1`.
3. **Refusal and fallback:**
   - `BENDER_GC_ARENA_RESERVE=4096` (one page) fills the arena immediately;
     every later page is a fallback page, and suites pass with both kinds of
     page live at once. This is the mixed-lookup path.
   - `ulimit -v 2097152` (2 GiB) forces halving; the VM starts and the suite
     passes.
4. **64 lanes:** `BENDER_LANES=64` wave 100K is correct.
   `:reserve × lanes ≤ budget`.
5. **Teardown:** `BENDER_GC_ARENA_TEARDOWN=protect` over lane start/stop
   cycles (suite-lanes, suite-lane-stop-wake, the 4936721d teardown test
   `612fc290`). No fault.
6. **ASan matrix:** `make asan` (arena off) and `make asan-arena` (arena on,
   poisoned) over the GC and lane suites.

**Kill switch:** `BENDER_GC_ARENA=0`, read once per VM; compile-time
`BENDER_NO_GC_ARENA`.

### 2.5 The go/no-go microbenchmark (G1a gate)

`test/c/bench-gc-page-for.c` is built like `test/suite-gc-scoped-stale-stamp.sh`
(`cc -O2 -Isrc/include -Isrc/conf -Isrc/core … build/libbender.a`). It is a
bench, not in `make test`. Each case runs **in the same binary** with
`BENDER_GC_ARENA=0` and `=1` (child processes), interleaved, 9 pairs.
Report medians and the min–max range.

| case | what | why |
|---|---|---|
| L (lookup) | `bender_gc_scoped_immune(p)` over a shuffled array of object pointers; heaps of 1K, 16K, 256K and 1M pages (4 MiB to 4 GiB) | pure `page_for` + header read. The directory's cache misses grow with page count |
| B (barrier) | `bender_gc_barrier(old_array_i, young_table_j)` for random pairs. Containers are aged old with 2 × `bender_collect_minor()`, values freshly allocated | two lookups per store, the ttfx profile's 8% |
| M (minor) | wall time of `bender_collect_minor()` over 1M rooted old arrays | `bender_gc_minor_skip` → `page_for` per array, plus sweep `obj_old` per unmarked block |
| S (Bender level) | `bench/gc-barrier.ben`: 10M `(put old-arr i (table))` in a loop | end-to-end sanity |

**Gate (all must hold):**
- **L:** ≥ 25% lower ns/op at ≥ 16K pages.
- **B:** ≥ 10% lower.
- **M:** ≥ 10% lower at 1M arrays.
- **S:** not slower.
- **The 1M single-VM wave** (tag `erlang-parity-single-vm`: 1,687 ms,
  harness `bench/results/cross-runtime-wave-dd1d66e8/run.py`, `BENDER_LANES=0`;
  re-baseline on post-fix master, see §5): within +2% of arena-off, 7 paired
  reps, median.
- ttfx decrypt fps and density within noise.

**If L/B/M miss the gate:** stop at G1a, keep the code under
`BENDER_GC_ARENA=0` default, and ask the user whether G1b's RSS return
alone justifies continuing.

---

## 3. G1b: returning memory

### 3.1 Live counts

| event | site | action |
|---|---|---|
| bump handout | gc.c:1952 (`page->bump += slot`) | `page->live++` |
| freelist pop | gc.c:1825 branch (slot used) | `page->live++` (page already looked up at :1824) |
| re-file of an aged slot to `old_free` | gc.c:1843 | none (free slot moves between lists) |
| release | `bender_gc_release` gc.c:1982, after `page_for` | `page->live--` |
| string-heap immediate free in sweep | `bender_sweep_list` → release | covered by release |
| quarantine drain | `bender_quarantine_drain` gc.c:1198 → release | covered |
| fallback pages | same counters | harmless; never freed (only arena pages are recycled) |

The census measured `stale=0` across 146 processes: every whole-object free
goes through `bender_gc_release`, as gc.h:111-115 requires. Debug check
(`BENDER_HEAP_VERIFY`): recount `live` per page by walking every heap list
(globals, census fibers' `heap_lists`, `sweep_pending`, quarantine) and
assert equality at each major.

### 3.2 Cursor flag (a page that is a bump cursor is never freed)

- **Set** `page->cursor = 1` at `*curp = page` (gc.c:1949).
- **Clear** it on the page being replaced: the old `*curp`, before the new
  page is installed at :1948-1949.
- **Clear** a dying fiber's cursors in the `BENDER_MEMORY_FIBER` deinit case
  (gc.c:928; next to `bender_census_remove` at :964), through a helper
  `bender_fiber_drop_cursors(f)` that walks `nursery_cur[8]`. On
  `wip/p3b-side-struct` the cursors live in `f->gcx->nursery_cur` and are
  freed with `gcx`. The helper must be called there too, at the gcx free in
  the P3b deinit path. Whichever lands second adds the call (§5).
- `ss->cur[]`/`shy_cur[]` are cleared only by replacement and at clear.

### 3.3 The trim pass (automatic, at majors)

Hook: `bender_slab_major_reset` (gc.c:2068), which `bender_sweep` reaches
(gc.c:1301) **after** the quarantine drain. At that point every dead
block of the major has been released and `live` counts are exact.
`merge_free` (gc.c:2050) has already emptied `old_free` into `young_free`.
Minors never trim: they deliberately leave old garbage.

1. **Find empty pages:** fuse with the existing O(pages) age-reset walk over
   `ss->pages[cls]`. A page qualifies when `in_arena && live == 0 &&
   !cursor`. Unlink it from its class list (keep a `prev` pointer in the
   walk) and mark it `magic = 0, trim_pending = 1`.
2. **Purge the freelists:** walk `young_free[cls]` and `strict_free[cls]`
   once each, O(free slots), and drop every slot whose page has
   `magic == 0`. Read the header at `slot & ~0xFFF` (in range, committed, so
   safe). This is the only way to remove slots threaded through a page; it
   must finish before step 4.
3. **Mark free:** set the page's bit in `free_bits`, decrement
   `unit_live[unit]`, and lower `free_hint`.
4. **Hot reserve:** keep `max(64, listed_pages / 8)` free pages committed
   ("hot"). Choose the remaining free pages **by whole unit**: a unit
   qualifies when `unit_live == 0` and all its pages are free. Go from the
   highest address downward, and give the unit back to the OS:

   | OS | call | notes |
   |---|---|---|
   | Linux | `madvise(MADV_DONTNEED)` | immediate RSS drop, zero-fill on next touch (Goose's choice, runtime_impl.h:714-717) |
   | macOS | candidate (a) `madvise(MADV_FREE_REUSABLE)`, plus `MADV_FREE_REUSE` before reuse | |
   | | candidate (b) Goose's `MAP_FIXED` replace: `mmap(start, len, RW, MAP_PRIVATE\|MAP_ANON\|MAP_FIXED)` (runtime_impl.h:685-721, esp. :675-677 "On macOS MADV_DONTNEED reclaims nothing reliably … MAP_FIXED replaces it atomically") | |
   | Windows | `VirtualFree(MEM_DECOMMIT)`; re-commit on reuse | Goose :704-709 |

   Set `trim_bits[unit]`.
5. **Debug:** under `BENDER_HEAP_VERIFY`, verify that no freelist slot, no
   cursor and no listed page lies on a free page.

Cost per major: O(pages) (already paid by the age reset) + O(free slots) +
O(trimmed units) syscalls. Trim happens only at majors, which are
O(heap) anyway.

### 3.4 Reuse order (in `bender_arena_page`, A3)

1. The lowest-address **hot** free page (`free_bits` scan from `free_hint`,
   64 pages per word with `ctz`).
2. A page in a trimmed unit: clear its `trim_bits` bit on first use. macOS
   (a) calls `MADV_FREE_REUSE` on the unit; Windows re-commits.
3. Bump `hw` (commit a chunk if needed).

Lowest-address-first keeps the live heap compact, so high units empty out
and trim whole. A reused page's contents are undefined (zero after
DONTNEED/MAP_FIXED, possibly stale after FREE_REUSABLE). The bump path
initializes the whole header, and gcalloc never assumed zeroed slots
(gc.c fiber_alloc comment "gcalloc does not zero").

### 3.5 macOS method comparison (decision by benchmark)

`test/c/bench-gc-arena-trim.c` populates 1 GiB of arena pages, frees them,
and trims with (a) and with (b). It measures:

1. the syscall time of the trim;
2. `ri_phys_footprint` and `ri_resident_size` immediately after, and after
   5 s idle (the kernel's lazy reclaim with (a));
3. the time to re-touch all pages on reuse (fault cost);
4. the vm_map entry count after 100 trim/reuse cycles (`vmmap -summary`;
   (b) creates entries).

Pick (b) if its footprint drop is immediate and its 100-cycle entry count
stays bounded; otherwise (a). Record both in the results README, and make
the chosen method switchable with `BENDER_GC_ARENA_TRIM_METHOD=reusable|fixed`.

### 3.6 Tests, switches, benches

1. **"RSS falls after peak"** (`test/suite-gc-arena-rss.ben`, fails before):
   - allocate about 256 MiB of small tables (2M) held in one array; record
     `:os-resident`;
   - drop the array, run 2 `(gccollect)`;
   - assert `:trimmed-units × unit-bytes ≥ 60%` of the peak committed bytes
     **and** `:os-resident` at most 60% of peak (on macOS (a), allow the lazy
     reclaim: poll up to 2 s);
   - then allocate 256 MiB again and assert `:hw` did not grow by more than
     10% (reuse works).
2. **Purge correctness:** under `BENDER_GC_ARENA_TRIM=always` (trim every
   free page, no hot reserve, at every major) plus `BENDER_GC_VERIFY=1` +
   `BENDER_HEAP_VERIFY=1`, run suite-gc-stress, suite-gc-minor,
   suite-gc-slab-pages, suite-process-heaps, suite-gc-owner0-barrier,
   suite-gc-queued-fiber-mark (after the fix lands), suite-lazy, suite-proc
   and suite-lanes. Under `make asan-arena`, trimmed pages and free slots are
   poisoned.
3. **Cursor safety:** a test whose fiber allocates exactly one object on a
   fresh private page, which then dies, followed by a major. The page is
   **not** freed while the fiber lives (cursor). It is freed after the
   fiber's death and the next major.
4. **Pinned pages:** with the lane code cache warm (suite-lane-code-cache)
   and `TRIM=always`, a cached def stays intact across 3 majors.
5. **rss-flat** (bench/results/pid-review-gates/rss-flat.ben +
   run-rss-flat.sh): RSS after churn falls back to within 10% of the
   post-boot baseline. Today it only stays flat.

**Kill switch:** `BENDER_GC_ARENA_TRIM=0` (never free pages; counts still
maintained), `=always` (testing), default `major`.
`BENDER_GC_ARENA_HOT=pages` overrides the hot reserve.

---

## 4. G1c: `bender_lane_page_get()` for pool refills

```c
/* arena.h — the lane page provider. Owning VM thread only (lane isolation). */
#define BENDER_LPG_ZERO 1                    /* caller wants zeroed bytes */
void  *bender_lane_page_get(size_t npages, int flags);   /* contiguous 4 KiB pages, or NULL */
void   bender_lane_page_put(void *p, size_t npages);     /* back to the free set */
size_t bender_lane_page_stats(BenderLanePageStats *out);
```

- **Implementation:** the same free/trim/bump machinery as §3.4, with
  contiguous runs for `npages > 1` (first-fit in `free_bits`, else bump).
  With the arena off it returns `posix_memalign(4096, npages*4096)` and
  `put` frees it, so pool code is written once.
- **Non-slab pages are invisible to GC lookup.** Pages handed out through
  `get` carry **no** `BENDER_SLAB_MAGIC`; the pool writes
  `BENDER_POOL_MAGIC`. `page_for` therefore returns NULL ("not a GC
  object"), which is correct: pool records are C structs, not GC objects.
  They are never on a class list or freelist, so the G1b trim (§3.3 step 1)
  never sees them.
- **Accounting:** pool pages count toward `hw`/`committed` in
  `debug/arena-stats` under `:pool-pages`.

**How P3 refills from it later.**

1. **`BenderFiberGC` (P3b, `wip/p3b-side-struct`).**
   - Today P3b allocates it with `bender_malloc(sizeof(BenderFiberGC))` in
     `bender_fiber_gc_attach` and frees it with `bender_free(f->gcx)` in the
     fiber deinit path (its diff, gc.c `bender_fiber_gc_attach` /
     deinit-block hunk).
   - The pool replaces exactly those two calls with
     `bender_fiber_gc_pool_get/put`, which carve 4 KiB pages from
     `bender_lane_page_get(1, 0)` into ~120 B records (32 per page) on a
     per-VM freelist.
   - The `BenderFiberGC` layout, the attach trigger and global filing stay
     untouched, so P3b stays compatible.
   - Batch refill: one page per refill.
   - Trim at majors returns pages whose 32 records are all free (per-page
     free count in the pool page header).
2. **G structs (P3 §4.3):**
   - `g_free` batch refill takes `bender_lane_page_get(npages)` sized for 32
     fibers.
   - The fiber stays a GC object (`BENDER_MEMORY_FIBER` on the global list),
     so the G pool is a pool of **slab slots in a dedicated class page run**,
     not raw pages. It lives in gc.c's slab layer. G1c's role there is only
     providing the run.
3. **Value stacks (G2 small tier):** zone-K-style 256 B to 2 KiB classes
   carved from `bender_lane_page_get`.
   - G2's 1 MiB windows for stacks above 2 KiB (decision 7) need a separate
     reservation zone. They are **not** in G1c's page set, because a window
     must not fragment the slab region.
   - Add `bender_lane_window_get/put` in G2, reserved as a second
     `BenderLaneArena` instance.

G1c lands as the interface plus one in-tree user (the slab bump path calling
`bender_lane_page_get(1, 0)` internally) and a C test
(`test/c/test-lane-page-get.c`) covering:

- get/put/reuse;
- contiguous runs;
- arena-off behavior;
- trim of fully-put pages at a major;
- `page_for == NULL` on pool pages.

---

## 5. The GC fix in flight (`fix/gc-queued-fiber-mark`) and P3b

**What the fix branch touches** (`git diff 4936721d...fix/gc-queued-fiber-mark`):

| file | hunks |
|---|---|
| gc.c | around 3311-3760 only: new `bender_gc_scoped_mode`, `bender_fiber_gc_retire_lists`, full-root marking in `bender_collect_fiber_minor` and `bender_collect_process` |
| gc.h | +14: `BENDER_GC_SCOPED_*`, two prototypes |
| ev.c | 894 (`bender_ev_mark_shallow` comment) and 2882 (the completion path: retire lists instead of the completion minor) |
| tests | new suite-gc-queued-fiber-mark, edits to three suites |

**No textual overlap with G1.** G1 edits these areas (in the same files):
gc.c 1339-1536, 1559-1647, 1801-2090, 2244-2290, 4174-4192; gc.c:928-995
(fiber deinit, G1b); vm.c none; debug.c:673; Makefile; boot.ben lists.

**Semantic interactions:**

1. **Scoped minors mark the full root set** (`bender_mark_roots` per scoped
   minor) and completion minors are skipped (dead fibers' lists are retired
   into the globals).
   - Each scoped minor now runs `bender_gc_minor_skip` → `page_for` on every
     marked array and `obj_old`/`obj_owner` on unmarked blocks: **more
     `page_for` calls per collection**. That raises G1a's leverage.
   - The baseline moves, so the G1a gate is measured against **post-fix
     master** (the fix's own 7-pair note reports the 1M single-VM wave at
     2,294 ms vs master 2,317 ms in its harness).
   - The tag `erlang-parity-single-vm` (1,687 ms) remains the reference
     *harness*. Re-baseline with `run.py` on post-fix master before G1a, and
     gate G1a against that.
2. **`bender_fiber_gc_retire_lists`** splices lists and moves
   `gc_nursery_bytes` into global young. It frees nothing and touches no
   page, so live counts (G1b) are unaffected.
3. **`955fa70a` "a small dead fiber keeps its lists"**: blocks of small dead
   fibers stay listed on the dead fiber until it is swept or a major runs.
   - Their pages therefore stay `live > 0` until the next major. G1b trims
     only at majors, which reclaim them first, so there is no conflict.
   - The `HEAP_VERIFY` live recount must include dead-but-unswept fibers'
     lists. They are still in the census until `bender_census_remove`
     (gc.c:964).
4. **What G1 needs from the fix:** nothing functional. G1 should land on
   top of it, so that its GC_VERIFY runs include
   `suite-gc-queued-fiber-mark`, and so the full-root scoped minors are part
   of the benchmark baseline.
5. **P3b (`wip/p3b-side-struct`, parked):**
   - It moves `nursery_cur` into `gcx` and edits `bender_slab_alloc`'s cursor
     selection (`curp = &reqgc->nursery_cur[...]`), a few lines above G1a's
     page-claim edits (gc.c:1913-1949). Expect a trivial textual conflict.
   - The semantic contract between the two is `bender_fiber_drop_cursors`
     (§3.2). Whichever lands second calls it from P3b's gcx free.
   - G1c's interface is the intended replacement for P3b's
     `bender_malloc(sizeof(BenderFiberGC))`.

---

## 6. Step list, gates and commits (one concern per commit)

| # | commit | depends on | gate to proceed |
|---|---|---|---|
| G1a-1 | `test(gc): arena stats and lookup-equivalence suite` (failing: no `debug/arena-stats`) | fix landed | test fails for the right reason |
| G1a-2 | `feat(gc): per-lane arena reservation, commit and budget` (arena.c/h, build lists; arena created, pages still from malloc) | 1 | suites green under both switches |
| G1a-3 | `feat(gc): slab pages from the lane arena with range-check lookup` (A3-A4, A6-A7) | 2 | suite-gc-arena green; GC_VERIFY+HEAP_VERIFY matrix; ASan matrix; refusal, 64-lane and teardown tests |
| G1a-4 | `bench(gc): page_for and barrier microbench` (results in `bench/results/g1a-<hash>/`) | 3 | **GO/NO-GO** (§2.5) |
| G1a-5 | optional `perf(gc): one slab-state load per barrier` | 4 | B improves, else drop |
| G1b-1 | `test(gc): RSS falls after peak` (failing) | 4 GO | fails before |
| G1b-2 | `feat(gc): per-page live counts and cursor flags` (counts only, verified) | b-1 | HEAP_VERIFY recount green |
| G1b-3 | `feat(gc): trim empty arena pages at majors with a hot reserve` | b-2 | RSS-after-peak passes; `TRIM=always` matrix; rss-flat |
| G1b-4 | `bench(gc): macOS trim method comparison` + switch default | b-3 | decision recorded |
| G1c-1 | `feat(gc): lane page provider for pools` + C test | b-3 | `test-lane-page-get` green; slab uses it internally |

**Every step runs this benchmark set** (paired against the same binary
with `BENDER_GC_ARENA=0`, or against the previous commit):

- the barrier microbench;
- the 1M single-VM wave via `run.py` (`BENDER_LANES=0`), protecting the
  `erlang-parity-single-vm` result: ≤ +2% vs the post-fix master
  re-baseline;
- wave 100K/1M at lanes 11;
- density: `bench/proc-footprint.ben parked` at 100K/300K, marginal B/proc
  ≤ before. Arena commit adds at most 1 MiB per VM;
- rss-flat;
- ttfx decrypt (22×78, seed 42, `--bench`, fps within noise);
- RSS-after-peak.

---

## 7. Risks

| risk | where | mitigation |
|---|---|---|
| Freelist slot left on a freed page → slot handed out on a recycled/trimmed page → heap corruption | §3.3 step 2 | the purge precedes any reuse; `HEAP_VERIFY` asserts; `TRIM=always` matrix; ASan-arena poisoning |
| Cursor still pointing at a freed page → double handout | §3.2 | cursor flag; clear in fiber deinit; P3b contract; assert `!cursor` at free |
| `live` drift (a free path bypassing `bender_gc_release`) → a page freed while holding live objects | §3.1 | census showed none; `HEAP_VERIFY` recount at every major; `live` is `uint16_t`, so an underflow assert catches double release |
| Post-teardown access faults (previously a latent read of freed malloc) | A6 | `TEARDOWN=protect` runs over the lane suites before enabling munmap; the 4936721d teardown fixes show this area is sensitive |
| Strict overcommit / `RLIMIT_AS` / 39-bit VA starve malloc and thread stacks | A1 | process budget (VA/16, RLIMIT_AS/4), halving, per-page fallback on `mprotect` failure |
| `thread/new` storms reserving 64 GiB each | A1 | the 1 GiB default for non-lane VMs |
| macOS lazy reclaim makes RSS tests flaky | §3.5/§3.6 | measure `phys_footprint` as well as resident size; bounded polling; method switch |
| 16 KiB OS pages: freed 4 KiB pages inside a live unit never trim | §3.3 step 4 | lowest-address reuse compacts; accept the residue (reported as `:free-pages` minus trimmed) |
| ASan loses allocator visibility | 2.2 | arena off under ASan by default; a separate poisoned `asan-arena` target |
| Lookup gain too small to matter (the gate fails) | 2.5 | stop at G1a; the user decides on an RSS-only justification for G1b |
| Textual conflict with P3b's `bender_slab_alloc` edits | §5 | small; the cursor helper is the only semantic contract |

**Rollback:** each commit reverts on its own. `BENDER_GC_ARENA=0` restores
today's allocation and lookup paths in every build (the directory code is
kept, not deleted), and `BENDER_GC_ARENA_TRIM=0` disables G1b alone.

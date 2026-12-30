/*
* Copyright (c) 2026 Calvin Rose
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to
* deal in the Software without restriction, including without limitation the
* rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
* sell copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
* IN THE SOFTWARE.
*/
/* AI-authored module split: private interface between the modules split
 * from src/core/gc.c (behavior-preserving refactor); see
 * docs/internals/gc-module-map.md.
 *
 * This follows src/core/compile_internal.h. Every function declared here was
 * static before the split. In the amalgamation, which is one translation unit
 * and builds the shipped runtime, BENDERGC_PRIVATE keeps it static, so the
 * generated code and its layout are unchanged. Separately compiled objects
 * (the bootstrap compiler, meson, BENDER_NO_AMALG) need external linkage
 * across the split modules, so the macro expands to nothing there.
 *
 * Shared file-scope variables use BENDERGC_EXTERN instead: the owning module
 * keeps the one definition (spelled BENDERGC_PRIVATE) and this header declares
 * it. Under the amalgamation that declaration is the single static definition
 * the whole unit shares, exactly as before the split; when the modules are
 * compiled separately it is an extern declaration and the definition lives in
 * its module. */

#ifndef BENDER_GC_INTERNAL_H
#define BENDER_GC_INTERNAL_H

/* AI-authored: keep gc_slab.c source line numbers stable in flag-off code. */
#if BENDER_NURSERY_PAGES
#define BENDER_NP_INIT_SWITCH(ss) do { \
    const char *np = getenv("BENDER_NURSERY"); \
    (ss)->nursery_pages_on = np && !strcmp(np, "pages"); const char *nu = getenv("BENDER_NURSERY_UNLISTED"); (ss)->nursery_unlisted_on = (ss)->nursery_pages_on && nu && !strcmp(nu, "1"); \
} while (0)
#else
#define BENDER_NP_INIT_SWITCH(ss) ((void) 0)
#endif

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "proc.h"
#include "util.h"
#include "fiber.h"
#include "arena.h"
#include "compile.h"
#endif

/* Expand at the trace site so the intrinsic sees that function's caller.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
#if defined(BENDER_MSVC)
#include <intrin.h>
#define BENDER_GC_CALLER_ADDRESS() _ReturnAddress()
#elif defined(__GNUC__) || defined(__clang__)
#define BENDER_GC_CALLER_ADDRESS() __builtin_return_address(0)
#else
#define BENDER_GC_CALLER_ADDRESS() ((void *) 0)
#endif

#if defined(BENDER_ASAN_UAF_TRACE) || BENDER_GC_PRESSURE_ORACLE || BENDER_NURSERY_COUNT
#ifdef BENDER_WINDOWS
#include <io.h>
#else
#include <unistd.h>
#endif

/* Send a diagnostic without Bender allocation or stdio buffering. Callers
 * pass a fixed-buffer length or a nonnegative vsnprintf result, so the
 * count fits both write APIs. Only a positive result matters to callers.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
static inline int bender_gc_diag_write(int fd, const char *line, unsigned int length) {
#ifdef BENDER_WINDOWS
    return _write(fd, line, length) > 0;
#else
    return write(fd, line, length) > 0;
#endif
}
#endif

#ifdef BENDER_ASAN_UAF_TRACE
extern int __asan_address_is_poisoned(void const volatile *addr);
extern void __sanitizer_print_stack_trace(void);
#ifndef BENDER_WINDOWS
extern int backtrace(void **, int);
extern void backtrace_symbols_fd(void *const *, int, int);
#endif
#endif

#ifdef BENDER_AMALG
#define BENDERGC_PRIVATE static
#define BENDERGC_EXTERN static
#else
#define BENDERGC_PRIVATE
#define BENDERGC_EXTERN extern
#endif

/* AI-authored: thread-local GC state shared by the gc_*.c modules. In the
 * amalgamation the header's declaration is the (static) definition: C23,
 * GCC's default dialect since GCC 15, makes a thread-local declaration
 * without `extern` a definition rather than a tentative one, so declaring
 * here and defining again in the .c file is a redefinition there. The
 * modules' BENDERGC_TLS_DEF is then empty. Split builds keep extern + one
 * definition. */
#ifdef BENDER_AMALG
#define BENDERGC_TLS_DECL(T, name, init) static BENDER_THREAD_LOCAL T name = init
#define BENDERGC_TLS_DEF(T, name, init) typedef int bendergc_tls_def_##name##_
#else
#define BENDERGC_TLS_DECL(T, name, init) extern BENDER_THREAD_LOCAL T name
#define BENDERGC_TLS_DEF(T, name, init) BENDER_THREAD_LOCAL T name = init
#endif

/* ------------------------------------------------------------------------
 * Slab storage model, moved verbatim from src/core/gc.c.
 *
 * Phase 2b-iii slab allocator, generational (slab storage model). Same lists,
 * same deinit -- only the backing store changes from one-malloc-per-object to
 * carved pages with free lists. Objects larger than the biggest class still
 * use one allocation (large path, always treated as old). Freelist links
 * overlay BenderGCObject.data.next: free slots are not live objects. A
 * live-page directory plus a magic and bounds check keeps the pointer-to-page
 * mapping exact. All growth uses raw allocation so slab paths never trigger
 * the collections they serve. Per-VM state (see BenderVM.slab_state).
 *
 * Generations are page-granular: a page's age counts survived minors (0-1
 * young, 2+ old). This is sound with pointer-identity reasoning -- objects
 * never move, and young allocations only ever land on young pages, so a
 * young page's occupants are all young. The reverse is not true (old pages
 * freely hold young garbage until swept), which is why sweep distinguishes
 * per object, not per page.
 * ---------------------------------------------------------------------- */
/* Page size is a power of two so bender_slab_page_for can mask a pointer down
 * to its page base.
 *
 * 4 KB (one OS page): a fresh process costs ~4 KB of slab instead of ~16 KB,
 * which is what makes the per-process memory target (~10 KB) reachable.
 *
 * This is safe again because the page table is now a hash set rather than a
 * sorted array. Shrinking the page multiplies the number of pages for the
 * same live bytes; against a sorted array that deepened every lookup and
 * every claim, and a real game degraded to 24 FPS with 134 stalled frames.
 * With O(1) lookup the page size is purely a memory trade, so the small page
 * is the right default. Do not reintroduce an ordered structure here without
 * re-measuring that game. */
#define BENDER_SLAB_PAGE_SIZE 4096
#define BENDER_SLAB_PAGE_MASK (~(uintptr_t)(BENDER_SLAB_PAGE_SIZE - 1))
#define BENDER_SLAB_MAGIC 0x4A534C41u
#define BENDER_SLAB_OLD_AGE 2

/* Bytes of young allocation between minor collections. */
#define BENDER_MINOR_THRESHOLD (256 * 1024)

/* Erlang-parity messaging fix: one per-owner bucket in the xfb
 * owner-bucketing side-structure (see BenderSlabState.xfb_buckets).
 * Chained on hash collision (owner % BENDER_XFB_NBUCKETS); a
 * fixed-size table is adequate here (lookup is O(chain length), and
 * with BENDER_XFB_NBUCKETS this large, chains stay short even at
 * hundreds of thousands of live owners). */
#define BENDER_XFB_NBUCKETS 4096
struct BenderXfbBucketNode {
    uint32_t owner;
    Bender *data;
    size_t count;
    size_t cap;
    struct BenderXfbBucketNode *next;
};
/* Step 1.2 cap: past this many cross-fiber edges, recording stops
 * (stuck) instead of growing without bound. Pruning lands in 1.3. */
#define BENDER_XFB_MAX (1024 * 1024)


typedef struct BenderSlabPage {
    struct BenderSlabPage *next;
    uint32_t magic;
    int32_t class_index;
    int32_t age;
    int32_t bump;
    /* Step 1 (process heaps): owner id of the claiming fiber (first-
     * claimer wins; recycled slots keep it). 0 means shared/host
     * (allocated with no running fiber). Numeric (never a pointer), so
     * fiber death can never dangle it. Approximate once bump pages are
     * shared — per-fiber cur pages (slice 1.2) make young pages
     * pure-owned. Read-only until then. */
    uint32_t owner;
    /* G1b: occupied slots (bump handouts + freelist pops - releases). A
     * page with live == 0 holds only free slots; with the arena on, a major
     * hands it back (bender_slab_trim_pages). Exact because every
     * whole-object free goes through bender_gc_release (gc.h). Recounted
     * against the heap lists under BENDER_HEAP_VERIFY. */
    int32_t live;
    /* Step 1.2: set when a recycled slot is reused across owners. Mixed
     * pages read as shared (owner 0) everywhere: accounting lumps them
     * with shared, the barrier records their edges. Hot loops reusing
     * their own slots keep pages pure. */
    uint8_t mixed;
    /* P3.3: set when the claiming fiber is strict (spawn-isolated).
     * Recycled slots inherit it with the page (keeps header bits and
     * page owners in agreement — sweep filters by owner, the barrier
     * by header bit). */
    uint8_t isolated;
    /* G1b: 1 while a bump cursor (ss->cur, ss->shy_cur, a fiber's
     * nursery_cur_listed, or the page of its young_top) points here. A
     * cursor page is never freed: the next bump would hand out a slot on a
     * recycled or trimmed page. */
    uint8_t cursor;
    /* Barrier / census: set when an old page was stored into. */
    uint8_t dirty;
    /* AI-authored (G1/G2 nursery Step 1a): the header is 64 bytes. The four
     * flag fields above are bytes; the fields below are reserved for young
     * pages (docs/internals/gc-nursery-design.md section 4.1) and inert until
     * then. kind and visit: page kind and resource-owner flag. owner_prev:
     * previous young page of the same owner and class. marked/mark_cycle:
     * marks this collection, valid when mark_cycle equals
     * bender_vm.gc_visit_cycle. recount: BENDER_HEAP_VERIFY scratch (a byte
     * is too tight for any later reuse of `dirty`). */
    uint8_t kind;
    uint8_t visit;
    /* AI-authored (G1 Step 5.5): 1 while a young page waits for its second
     * generational minor (gc_young_sweep.c): it is never allocated into, its
     * survivors keep YOUNG, and its dead slots wait, unfreed and opaque. */
    uint8_t aging;
    uint8_t spare0[1];
    struct BenderSlabPage *owner_prev;
    uint32_t marked;
    uint32_t mark_cycle;
    uint32_t recount;
    uint32_t spare1;
} BenderSlabPage;

/* The header is 64 bytes and every class keeps the slot capacity it had with
 * the 48-byte header (126 84 63 42 31 21 15 10 7). Sizes are asserted on
 * 64-bit targets; smaller-pointer targets keep the same slot offset. */
#define BENDER_SLAB_HEADER_BYTES 64
#if UINTPTR_MAX > 0xFFFFFFFFu
_Static_assert(sizeof(BenderSlabPage) == BENDER_SLAB_HEADER_BYTES,
    "BenderSlabPage must be 64 bytes");
#endif
_Static_assert(sizeof(BenderSlabPage) <= BENDER_SLAB_HEADER_BYTES,
    "BenderSlabPage exceeds the reserved header");

#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
/* The experiment is limited to actual 64-bit ABIs whose value alignment fits
 * every slab base/header/32-byte class stride. No allocator layout change. */
typedef struct { char pad; Bender value; } BenderSlabInline8Alignment;
typedef char BenderInline8SlabPointer64[sizeof(void *) == 8 ? 1 : -1];
typedef char BenderInline8SlabValueAlignment[
    offsetof(BenderSlabInline8Alignment, value) <= 8 ? 1 : -1];
typedef char BenderInline8SlabHeaderAligned[
    sizeof(BenderSlabPage) % offsetof(BenderSlabInline8Alignment, value) == 0 ? 1 : -1];
typedef char BenderInline8SlabPageAligned[
    BENDER_SLAB_PAGE_SIZE % offsetof(BenderSlabInline8Alignment, value) == 0 ? 1 : -1];
typedef char BenderInline8SlabStrideAligned[
    32 % offsetof(BenderSlabInline8Alignment, value) == 0 ? 1 : -1];
#endif

#define BENDER_SLAB_USABLE (BENDER_SLAB_PAGE_SIZE - BENDER_SLAB_HEADER_BYTES)
#define BENDER_SLAB_SLOTS(p) ((void *)((char *)(p) + BENDER_SLAB_HEADER_BYTES))

/* Allocate some memory that is tracked for garbage collection */
static const size_t bender_slab_classes[BENDER_SLAB_NCLASSES] =
    {32, 48, 64, 96, 128, 192, 256, 384, 512};

/* AI-authored (Step 1a): the slots-per-page table is pinned. */
_Static_assert(BENDER_SLAB_USABLE / 32 == 126 && BENDER_SLAB_USABLE / 48 == 84 &&
               BENDER_SLAB_USABLE / 64 == 63 && BENDER_SLAB_USABLE / 96 == 42 &&
               BENDER_SLAB_USABLE / 128 == 31 && BENDER_SLAB_USABLE / 192 == 21 &&
               BENDER_SLAB_USABLE / 256 == 15 && BENDER_SLAB_USABLE / 384 == 10 &&
               BENDER_SLAB_USABLE / 512 == 7,
    "slab class capacities changed");

/* Fiber nursery cursors pair with the class table above. */
_Static_assert(BENDER_SLAB_NCLASSES == 9,
    "young_top / nursery_cur_listed literals in BenderFiber must match class count");

#define BENDER_STACK_POOL_CLASSES 4
#define BENDER_STACK_POOL_PAGES 4
#define BENDER_STACK_POOL_OFFSET 256
/* No linked slot freelists: every free slot is solely a bit in this header.
 * Last-slot free unlinks both page lists BEFORE returning any raw pages. */
typedef struct BenderStackPoolPage {
    uint32_t magic;
    int cls, count, slots;
    uint64_t used, seen;
    void *owner;
    struct BenderStackPoolPage *next, *prev;
    struct BenderStackPoolPage *avail_next, *avail_prev;
} BenderStackPoolPage;

typedef struct BenderLaneRun {
    struct BenderLaneRun *next, *prev, *hash_next;
    void *base;
    size_t pages;
} BenderLaneRun;

#ifndef BENDER_AMALG
#include "gc_nursery_pages.h"
#include "gc_stack_window.h"
#endif
typedef struct {
#if BENDER_NURSERY_PAGES
    BenderNurseryPages nursery_pages;
    int nursery_pages_on, nursery_unlisted_on; /* Process-start settings, sampled during VM init. */
#endif
    /* G1a per-VM reserved arena (arena.h). Kept first so
     * bender_slab_page_for reads base/hw from the same cache line as the
     * directory count. arena_on is decided once, at slab-state creation. */
    BenderLaneArena arena;
    int arena_on;
    int lane_pages_on;
    BenderLanePageStats pool_stats;
    BenderLaneRun *pool_runs;
    BenderLaneRun *pool_hash[1024];
    BenderStackPoolPage *stack_pages;
    BenderStackPoolPage *stack_avail[BENDER_STACK_POOL_CLASSES];
    size_t stack_slots;
    /* AI-authored parked-stack shrink counters (gc_stack_shrink.c). */
    size_t stack_shrinks, stack_shrink_bytes;
    /* AI-authored large tier: 1 MiB value-stack windows (gc_stack_window.h). */
    BenderStackWindows stack_windows;
    BenderSlabPage *pages[BENDER_SLAB_NCLASSES];
    BenderSlabPage *cur[BENDER_SLAB_NCLASSES];
    /* Shared bump pages for the HYBRID route (a fiber that has not yet
     * allocated a page's worth; see page_shy in bender_slab_alloc). Kept
     * separate from cur[] on purpose: a hybrid page is stamped owner 0 so the
     * write barrier stays silent for a fiber whose objects straddle a shared
     * page and its own, while cur[] keeps the spawn-construction ownership
     * semantics that test/c/test-gc-proc-minor-no-candidates.c (A3) pins.
     * One cursor cannot carry both stampings, so the pools are split. */
    BenderSlabPage *shy_cur[BENDER_SLAB_NCLASSES];
    BenderGCObject *young_free[BENDER_SLAB_NCLASSES];
    BenderGCObject *old_free[BENDER_SLAB_NCLASSES];
    BenderGCObject *strict_free[BENDER_SLAB_NCLASSES];
    /* P3.3b segregated freelists: young slots on pure-strict pages
     * file here (never in young_free), so strict fibers reuse strict
     * slots (precise bits/owners) and legacy fibers never inherit
     * strictness through recycling. Non-strict fibers never pop this
     * list; strict fibers never pop young_free (they bump fresh pure
     * pages instead). Survives majors (merge only touches old_free);
     * dies at clear with the rest. */
    /* Sorted directory of live page bases for exact membership: the
     * mask+magic probe below must never read unmapped memory, and not
     * every candidate pointer lives on a slab page (malloc large path,
     * foreign memory). Pages are added rarely (one per 16 KiB of same
     * class) and freed en-masse, so a sorted array with binary search
     * is cheap and exact. Raw allocation (never triggers collections). */
    BenderSlabPage **dir;
    size_t dir_count;
    size_t dir_cap;
    /* Step 1.2 cross-fiber remembered set: containers whose stores
     * crossed owner ids (see bender_gc_barrier). Plain Bender values
     * (rooted via mark_roots); duplicates tolerated, pruned in 1.3.
     * Capped: past the cap recording stops (stuck=1) rather than
     * growing without bound — missing edges only matter once
     * per-fiber minors consume the set (1.3), so failing open here is
     * today's behavior exactly. */
    Bender *xfb;
    size_t xfb_count;
    size_t xfb_cap;
    int xfb_stuck;
    /* Erlang-parity messaging fix, final form (docs/internals/
     * proc-lanes.md): true owner-bucketing at INSERT time, replacing
     * an earlier sorted-index attempt that only amortized correctly
     * when scans were rare between rebuilds -- our workload scans
     * (one fiber minor) on almost every insert, so that approach's
     * unsorted-tail scan cost stayed quadratic in practice. This is
     * a PARALLEL, additive side-structure: the main xfb array above,
     * its insertion order, and bender_slab_owner_stats' rollback
     * truncation are completely untouched. Every bucket append
     * happens at the SAME single insert site as the main array (the
     * owner, own_o, is already computed there -- free to reuse, no
     * extra lookup). Confirmed safe to key by owner at insert time:
     * bender_slab_obj_owner only ever transitions owner=K -> mixed/0,
     * and a mixed-page object is already immune to any single-
     * owner's scoped sweep regardless of marking (traced
     * bender_sweep_list's own filter), so a stale bucket entry after
     * that transition is harmless -- same as any other "floats until
     * major" over-conservative case already standard in this file.
     * No rollback is implemented for buckets (bender_slab_owner_stats'
     * self-edges may leave a few harmless stray entries pointing at
     * real, live objects -- over-marking, never a premature free);
     * buckets ARE cleared at major-reset and VM clear, same as xfb
     * itself, for long-run hygiene. */
    struct BenderXfbBucketNode **xfb_buckets;
    /* Step 1.3 live-fiber census (all fibers with live memory,
     * reachable or not): per-fiber minors mark every census fiber so
     * no unreaped referrer can dangle (an unreached foreign-old fiber
     * holding target-young would otherwise). Appended at birth
     * (alloc + unmarshal), swap-removed at free, reset at clear.
     * Over-marking (dead fibers) only floats garbage until major. */
    BenderFiber **fibers;
    size_t fibers_count;
    size_t fibers_cap;
    /* AI-authored (G1/G2 nursery Step 1, gc_young.h): young-page state. The
     * reserve is a stack of reset pages linked through `next`; orphans are the
     * chain heads handed over by dead fibers, also linked through `next`.
     * Counters feed gcstats. */
    int young_on;
    /* Step 2: the inline-array layout of bender-native-alloc.h matches this
     * build, so generated code may bump young arrays (bender_young_init). */
    int young_native_ok;
    BenderSlabPage *young_reserve;
    size_t young_reserve_n;
    BenderSlabPage *young_orphans;
    size_t young_pages, young_resets, young_promoted, young_orphan_pages;
    size_t young_fallback_pages; /* young and reserve pages (not yet listed) with a directory entry */
    size_t young_fallback_returned; /* fallback pages freed past the reserve cap */
    /* AI-authored (G1 Step 5, gc-generational-step5-design.md section 3.1):
     * the remembered log (gc_remember.c) and the old lists. Nothing files
     * an object on the old lists or in the log before Step 5.4. */
    BenderGCObject **rem;        /* the log: old objects with REMEMBERED set */
    size_t rem_count, rem_cap;
    size_t rem_peak;             /* gcstats */
    uint8_t rem_overflow;        /* the log is incomplete: next collection must be a major */
    uint8_t rem_detached;        /* a minor holds the detached log (longjmp insurance) */
    BenderGCObject *old_lists[2];/* 0: objects, 1: strings and symbols */
    size_t old_blocks, old_bytes, old_large_bytes;
    /* AI-authored (G1 Step 5.4): generational collection is on for this VM
     * (compiled in, young pages on, full-root scoped marking). The work list
     * a generational minor detached from the log lives here, not on the C
     * stack, so a major can free it after a longjmp out of the minor (review
     * item 1). Counters for gcstats. */
    uint8_t gen_on;
    BenderGCObject **rem_work;
    size_t rem_work_count;
    size_t rem_sticky;           /* entries the last filter kept for a never-old child */
    size_t minor_marked;         /* objects stamped by generational minors, cumulative */
    size_t minor_work_last;      /* stamps + log entries traced by the last generational minor */
    size_t gen_tenured;          /* objects tenured, cumulative */
} BenderSlabState;

/* G1a: is `p` inside this VM's handed-out arena pages? One subtraction and
 * one compare; false for every pointer when the arena is off (base NULL,
 * hw 0). */
#define BENDER_SLAB_IN_ARENA(ss, p) \
    ((uintptr_t) (p) - (uintptr_t) (ss)->arena.base < (uintptr_t) (ss)->arena.hw)

/* asan-arena: arena pages are invisible to ASan's allocator, so the slab
 * poisons them itself: a fresh page's slot area, every free slot's body (the
 * GC header stays readable: freelists link through data.next). Fallback
 * pages are malloc memory that ASan already tracks; they are left alone. */
#ifdef BENDER_ARENA_ASAN
#include <sanitizer/asan_interface.h>
#define BENDER_SLAB_POISON(p, n) ASAN_POISON_MEMORY_REGION((p), (n))
#define BENDER_SLAB_UNPOISON(p, n) ASAN_UNPOISON_MEMORY_REGION((p), (n))
#else
#define BENDER_SLAB_POISON(p, n) ((void) 0)
#define BENDER_SLAB_UNPOISON(p, n) ((void) 0)
#endif


/* BENDER_NATIVE_TELEMETRY: the work counters are one macro over the VM's
 * fields, read by the allocator, the barrier and the collectors (all separate
 * modules), so the definition belongs here with the other shared machinery. */
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if defined(BENDER_NATIVE_EXECUTORS) && BENDER_NATIVE_TELEMETRY
/* AI-authored (P3h): counted only once requested (bender_native_work_counters,
 * native_registry.c), so a runtime that nobody reads the counters of pays one
 * predictable branch instead of the read-modify-writes. */
extern int bender_native_work_counting;
#define BENDER_WORK_COUNTING() (bender_native_work_counting)
#define BENDER_GC_WORK_TICK(field) ((void)(bender_native_work_counting && ++bender_vm.field))
#else
#define BENDER_WORK_COUNTING() 0
#define BENDER_GC_WORK_TICK(field) ((void)0)
#endif
/* The allocation work counters: always under BENDER_ALLOC_COUNT (a
 * measurement build), otherwise like the ticks above. */
#if defined(BENDER_NATIVE_EXECUTORS) && BENDER_NATIVE_TELEMETRY
void bender_work_site_alloc(int kind, size_t bytes);
#define BENDER_WORK_BIRTH(kind, size) do { if (bender_vm.work_sites) \
    bender_work_site_alloc((kind), (size)); } while (0)
#else
#define BENDER_WORK_BIRTH(kind, size) ((void)0)
#endif
#ifdef BENDER_ALLOC_COUNT
#define BENDER_WORK_ALLOC(kind, size) do { \
    bender_vm.work_allocations++; bender_vm.work_alloc_bytes += (size); \
    BENDER_WORK_BIRTH(kind, size); } while (0)
#else
#define BENDER_WORK_ALLOC(kind, size) do { if (BENDER_WORK_COUNTING()) { \
    bender_vm.work_allocations++; bender_vm.work_alloc_bytes += (size); \
    BENDER_WORK_BIRTH(kind, size); } } while (0)
#endif
/* The inline allocation fast path (gc_alloc_fast.h) counts only under
 * BENDER_ALLOC_COUNT; otherwise counted allocations take the slow path
 * (bender_gcalloc_inline), which keeps the fast path as without executors. */
#if !defined(BENDER_ALLOC_COUNT) && defined(BENDER_NATIVE_EXECUTORS) && BENDER_NATIVE_TELEMETRY
#define BENDER_WORK_COUNTING_FAST() (bender_native_work_counting)
#else
#define BENDER_WORK_COUNTING_FAST() 0
#endif

/* ------------------------------------------------------------------------
 * Debug switches and collection-wide epoch state.
 *
 * Each switch is a process-wide env flag read once (bender_env_flag_once),
 * so its slot is shared; the collectors and verifiers in the other modules
 * read them through these macros.
 * ---------------------------------------------------------------------- */
BENDERGC_EXTERN volatile int bender_root_trace_slot;
BENDERGC_EXTERN volatile int bender_proc_verify_slot;
BENDERGC_EXTERN volatile int bender_gc_verify_slot;
BENDERGC_EXTERN volatile int bender_gc_verify_old_slot;
#define BENDER_ROOT_TRACE_ON() bender_env_flag_once(&bender_root_trace_slot, "BENDER_ROOT_TRACE")
#define BENDER_PROC_VERIFY_ON() bender_env_flag_once(&bender_proc_verify_slot, "BENDER_PROC_VERIFY")
#define BENDER_GC_VERIFY_ON() bender_env_flag_once(&bender_gc_verify_slot, "BENDER_GC_VERIFY")
#define BENDER_GC_VERIFY_OLD_HOLDERS_ON() bender_env_flag_once(&bender_gc_verify_old_slot, "BENDER_GC_VERIFY_OLD_HOLDERS")

/* Containers the minor gate pruned (reached, left unmarked) during the current
 * global minor's mark; written by the marker, read by the minor verifier. */
BENDERGC_TLS_DECL(size_t, bender_gc_minor_pruned, 0);

/* The mark recursion budget (gc_mark.c) is reset by every collection body, so
 * it is shared between the marker and the collectors. */
BENDERGC_TLS_DECL(uint32_t, depth, BENDER_RECURSION_GUARD);
#ifdef BENDER_GC_COUNT
BENDERGC_EXTERN long g_n_minor, g_n_major, g_n_owned, g_n_proc;
#endif

/* Phase 1.1 epoch mark: a collection-wide 4-bit epoch kept in flags 11-14.
 * Stale bits self-invalidate provided no listed block carries a stamp out of
 * a sweep (see the comment on the definition in gc.c). Both the stamp helper
 * below and the sweep's pre-clear step read it. */
/* AI-authored (G1 Step 5.4): the epoch shares one thread-local block with
 * the OLD stop's switch, so a marker that tests both computes one
 * thread-local address (a separate switch cost a lookup per old object at
 * every major). `bender_gc_epoch` names the field. */
typedef struct {
    int32_t epoch;
    int32_t gen_stop; /* a generational minor is marking (mirrors gc_gen_minor) */
} BenderGCMarkState;
#define BENDER_GC_MARK_STATE_INIT {0, 0}
BENDERGC_TLS_DECL(BenderGCMarkState, bender_gc_mark_state, BENDER_GC_MARK_STATE_INIT);
#define bender_gc_epoch (bender_gc_mark_state.epoch)

/* Stamp log depth: nonzero while a partial-sweep collection is logging, which
 * is when bender_gc_stamp records the headers it stamps. */
BENDERGC_TLS_DECL(int, bender_stamp_log_depth, 0);

/* Iterative closure-environment marking work list (see the comment on its
 * definition in gc.c): pushed by the environment marker, drained by
 * bender_drain_env_queue. Thread-local and saved/restored around each drain. */
BENDERGC_TLS_DECL(BenderFuncEnv **, env_queue, NULL);
BENDERGC_TLS_DECL(size_t, env_queue_count, 0);
BENDERGC_TLS_DECL(size_t, env_queue_capacity, 0);
BENDERGC_TLS_DECL(int, env_queue_draining, 0);

/* ------------------------------------------------------------------------
 * Stamp and reachability, shared by every module that marks or sweeps.
 *
 * gc.h declares the plain-flag macros; a collection stamps an epoch instead
 * so stale bits self-invalidate. The stamp helper is header-local (static
 * inline), the same treatment the bytecode split gave its bitset helpers.
 * ---------------------------------------------------------------------- */
#if BENDER_GC_PRESSURE_ORACLE || BENDER_NURSERY_COUNT
void bender_gc_diag_printf(const char *format, ...);
#endif
BENDERGC_PRIVATE void bender_stamp_log_push(BenderGCObject *h);

/* AI-authored (G1/G2 nursery Step 1): young pages. BENDER_GC_YOUNG=0 is the
 * compile-time kill switch for differential testing only; it defaults off when
 * the BENDER_NURSERY_PAGES experiment is compiled in (the two mechanisms are
 * mutually exclusive). */
#ifndef BENDER_GC_YOUNG
#define BENDER_GC_YOUNG (!BENDER_NURSERY_PAGES)
#endif
#if BENDER_GC_YOUNG && BENDER_NURSERY_PAGES
#error "young pages (BENDER_GC_YOUNG) and BENDER_NURSERY_PAGES are mutually exclusive"
#endif

/* AI-authored (G1 Step 5.4, docs/internals/gc-generational-step5-design.md):
 * the compile-time kill switch of generational collection. Default on; it
 * needs young pages, so it is forced off without them (BENDER_NURSERY_PAGES=1
 * or BENDER_GC_YOUNG=0). With 0 nothing is ever tenured: every OLD test is
 * false and the collector behaves as before Step 5.4. */
#ifndef BENDER_GC_GENERATIONAL
#define BENDER_GC_GENERATIONAL 1
#endif
#if !BENDER_GC_YOUNG
#undef BENDER_GC_GENERATIONAL
#define BENDER_GC_GENERATIONAL 0
#endif

/* The OLD stop of the markers (design 4.1): a generational minor never stamps
 * or traverses an old object; its non-old children are reached through the
 * remembered log. One AND and a rarely taken branch on the header word the
 * reachable test loads anyway. */
#if BENDER_GC_GENERATIONAL && !defined(BENDER_GEN_TEST_NO_OLD_STOP)
#define BENDER_GEN_OLD_STOP(h) do { \
        if ((((const BenderGCObject *) (h))->flags & BENDER_MEM_OLD) && bender_gc_mark_state.gen_stop) return; \
    } while (0)
#else
#define BENDER_GEN_OLD_STOP(h) ((void) 0)
#endif

/* gc_gen_old.c: old lists, tenure, the major rebuild and the generational
 * minor's log handling (design 4). The list sweep reads the tenure switch
 * once per list. */
BENDERGC_TLS_DECL(int, bender_gen_sweep_tenure, 0);
BENDERGC_PRIVATE int bender_gc_tenurable(const BenderGCObject *h);
BENDERGC_PRIVATE void bender_gen_tenure(BenderGCObject *h, void *page);
BENDERGC_PRIVATE void bender_gen_old_clear_stamps(void);
BENDERGC_PRIVATE void bender_gen_major_begin(void);
BENDERGC_PRIVATE void bender_gen_major_sweep(void);
BENDERGC_PRIVATE int bender_gen_minor_due(void);
BENDERGC_PRIVATE int bender_gen_minor_begin(int generational);
BENDERGC_PRIVATE void bender_gen_minor_mark(void);
BENDERGC_PRIVATE int bender_gen_minor_verify(void);
BENDERGC_PRIVATE void bender_gen_minor_end(int generational, size_t stamp_seg);
BENDERGC_PRIVATE void bender_gen_splice_for_teardown(void);
BENDERGC_PRIVATE void bender_gen_verify_unstamped(const char *where);
BENDERGC_PRIVATE size_t bender_stamp_log_count(void);

/* The page mark count (design section 6.3), taken only on a real epoch
 * change inside the stamp: several markers stamp without an already-marked
 * test and deferred roots are re-marked, so a count in the callers would
 * over-count. mark_cycle reuses gc_visit_cycle, which bender_gc_epoch_next
 * bumps once per collection. */
static inline void bender_young_note_mark(BenderGCObject *h) {
    BenderSlabPage *pg = (BenderSlabPage *) ((uintptr_t) h & BENDER_SLAB_PAGE_MASK);
    if (pg->mark_cycle != bender_vm.gc_visit_cycle) {
        pg->mark_cycle = bender_vm.gc_visit_cycle;
        pg->marked = 0;
    }
    pg->marked++;
}

static inline void bender_gc_stamp(BenderGCObject *h, int32_t epoch) {
#if BENDER_NURSERY_COUNT
    if (((h->flags & BENDER_MEM_EPOCH_MASK) >> BENDER_MEM_EPOCH_SHIFT) != epoch)
        BN_STAMP(h);
#endif
#if BENDER_GC_YOUNG
    int32_t was = h->flags;
    int32_t now = (was & ~BENDER_MEM_EPOCH_MASK) | (epoch << BENDER_MEM_EPOCH_SHIFT);
    h->flags = now;
#if defined(BENDER_YOUNG_TEST_COUNT_ALWAYS)
    /* Mutant: count outside the epoch-change test. */
    if (was & BENDER_MEM_YOUNG) bender_young_note_mark(h);
#elif !defined(BENDER_YOUNG_TEST_SKIP_MARK_COUNT)
    if ((was & BENDER_MEM_YOUNG) && ((was ^ now) & BENDER_MEM_EPOCH_MASK))
        bender_young_note_mark(h);
#endif
#else
    h->flags = (h->flags & ~BENDER_MEM_EPOCH_MASK) | (epoch << BENDER_MEM_EPOCH_SHIFT);
#endif
    if (bender_stamp_log_depth) bender_stamp_log_push(h);
}

#undef bender_gc_mark
#undef bender_gc_reachable
#define bender_gc_mark(m) bender_gc_stamp((BenderGCObject *) bender_gc_header(m), bender_gc_epoch)
#define bender_gc_reachable(m) \
    (((bender_gc_header(m)->flags & BENDER_MEM_EPOCH_MASK) >> BENDER_MEM_EPOCH_SHIFT) \
     == bender_gc_epoch)

/* ------------------------------------------------------------------------
 * Functions shared across the split modules. Each was static before the
 * split and stays static in the module that defines it under amalgamation.
 * ---------------------------------------------------------------------- */

/* gc.c: environment work list and the collection-wide switches. */
BENDERGC_PRIVATE void bender_env_queue_push(BenderFuncEnv *env);
BENDERGC_PRIVATE void bender_drain_env_queue(void);
BENDERGC_PRIVATE int bender_threaded_visited(Bender marker);
BENDERGC_PRIVATE size_t bender_stamp_log_begin(void);
BENDERGC_PRIVATE void bender_stamp_log_end(size_t start);
BENDERGC_PRIVATE void bender_gc_epoch_next(void);
BENDERGC_PRIVATE void bender_clear_all_reachable_bits(void);

/* gc_mark.c: the marking family. gc_mark.c itself keeps the definitions in
 * source order; the declarations live here with the other shared ones. */
BENDERGC_PRIVATE void bender_mark_funcenv(BenderFuncEnv *env);
BENDERGC_PRIVATE void bender_mark_funcdef(BenderFuncDef *def);
BENDERGC_PRIVATE void bender_mark_function(BenderFunction *func);
BENDERGC_PRIVATE void bender_mark_array(BenderArray *array);
BENDERGC_PRIVATE void bender_mark_table(BenderTable *table);
BENDERGC_PRIVATE void bender_mark_struct(const BenderKV *st);
BENDERGC_PRIVATE void bender_mark_tuple(const Bender *tuple);
BENDERGC_PRIVATE void bender_mark_buffer(BenderBuffer *buffer);
BENDERGC_PRIVATE void bender_mark_string(const uint8_t *str);
BENDERGC_PRIVATE void bender_mark_fiber(BenderFiber *fiber);
BENDERGC_PRIVATE void bender_mark_abstract(void *adata);
BENDERGC_PRIVATE void bender_mark_compiler(BenderCompiler *c);
BENDERGC_PRIVATE void bender_mark_many(const Bender *values, int32_t n);
BENDERGC_PRIVATE void bender_mark_keys(const BenderKV *kvs, int32_t n);
BENDERGC_PRIVATE void bender_mark_values(const BenderKV *kvs, int32_t n);
BENDERGC_PRIVATE void bender_mark_kvs(const BenderKV *kvs, int32_t n);

/* gc_sweep.c */
BENDERGC_PRIVATE void bender_deinit_abstract(BenderAbstractHead *head);
BENDERGC_PRIVATE void bender_deinit_block(BenderGCObject *mem);
BENDERGC_PRIVATE int bender_check_liveref(Bender x);
BENDERGC_PRIVATE void bender_sweep_list(BenderGCObject **head, int heap_kind, int is_minor, uint32_t only_owner);
BENDERGC_PRIVATE void bender_quarantine_drain(void);
BENDERGC_PRIVATE void bender_sweep_weak_drop_list(BenderGCObject *current);

/* gc_slab.c */
BENDERGC_PRIVATE BenderSlabState *bender_slab_state(void);
BENDERGC_PRIVATE BenderSlabPage *bender_slab_page_for(void *ptr);

/* AI-authored (e1, docs/internals/gc-sweep-drain-design.md): the sweep
 * filter, the string heap's immediate free and the quarantine drain reuse
 * the previous object's page instead of looking it up again. The cache holds
 * the last non-NULL bender_slab_page_for answer and its base; a NULL answer
 * (a large object) is never cached. Exact: within one list walk or one
 * drain nothing frees a slab page or clears its magic (only trim does, after
 * the drain), `bump` only grows, and an object sharing the cached base is a
 * slot of that same page, still counted in its `live`. Only the pointer is
 * reused; callers read age, mixed and owner from the header, live.
 * BENDER_GC_SWEEP_PAGE_CACHE=0 looks up every time (the parity gate);
 * BENDER_GC_SWEEP_PAGE_COUNT counts queries and real lookups per thread. */
#ifndef BENDER_GC_SWEEP_PAGE_CACHE
#define BENDER_GC_SWEEP_PAGE_CACHE 1
#endif
#ifdef BENDER_GC_SWEEP_PAGE_COUNT
BENDERGC_TLS_DECL(uint64_t, bender_gc_sweep_page_queries, 0);
BENDERGC_TLS_DECL(uint64_t, bender_gc_sweep_page_lookups, 0);
#define BENDER_GC_SWEEP_PAGE_TICK(counter) (++(counter))
BENDERGC_PRIVATE void bender_gc_sweep_page_report(void);
#else
#define BENDER_GC_SWEEP_PAGE_TICK(counter) ((void) 0)
#endif
typedef struct {
    uintptr_t base; /* 0: empty (no object lives in the first page) */
    BenderSlabPage *page;
} BenderSweepPageCache;
static inline BenderSlabPage *bender_sweep_page_for(BenderSweepPageCache *c, void *ptr) {
    BENDER_GC_SWEEP_PAGE_TICK(bender_gc_sweep_page_queries);
#if BENDER_GC_SWEEP_PAGE_CACHE
    uintptr_t base = (uintptr_t) ptr & BENDER_SLAB_PAGE_MASK;
    if (base == c->base) return c->page;
#else
    (void) c;
#endif
    BENDER_GC_SWEEP_PAGE_TICK(bender_gc_sweep_page_lookups);
    BenderSlabPage *page = bender_slab_page_for(ptr);
#if BENDER_GC_SWEEP_PAGE_CACHE
    if (NULL != page) {
        c->base = base;
        c->page = page;
    }
#endif
    return page;
}
BENDERGC_PRIVATE int bender_slab_class_for(size_t size);
BENDERGC_PRIVATE void *bender_slab_page_alloc(BenderSlabState *ss);
BENDERGC_PRIVATE void bender_slab_page_free(BenderSlabState *ss, void *page);
BENDERGC_PRIVATE BenderSlabPage *bender_slab_dir_lookup(BenderSlabState *ss, uintptr_t base);
BENDERGC_PRIVATE int bender_slab_dir_insert(BenderSlabPage *page);
BENDERGC_PRIVATE int bender_slab_dir_remove(BenderSlabPage *page);
/* gc_trim.c: BENDER_GC_ARENA_TRIM (0 off: no arena page is ever freed). */
BENDERGC_PRIVATE int bender_gc_arena_trim_mode(void);
BENDERGC_PRIVATE void bender_xfb_buckets_free(BenderSlabState *ss);

/* gc_stack.c */
BENDERGC_PRIVATE void bender_stack_pool_verify(BenderSlabState *ss, const char *where);
/* gc_stack_shrink.c: copy parked fibers' oversized value stacks down. */
BENDERGC_PRIVATE void bender_stack_shrink_parked(void);

/* gc_owner.c */
BENDERGC_PRIVATE int bender_slab_obj_old(void *ptr);
BENDERGC_PRIVATE uint32_t bender_slab_obj_owner(void *ptr);
BENDERGC_PRIVATE int bender_slab_page_sweepable(BenderSlabPage *page, int is_minor, uint32_t only_owner);
BENDERGC_PRIVATE void bender_gc_pin_obj_shared(void *obj);
BENDERGC_TLS_DECL(size_t, bender_gc_pin_flipped_pages, 0);

/* gc_alloc.c */
BENDERGC_PRIVATE void *bender_slab_alloc(int class_index, BenderSlabPage **page_out);
#if !BENDER_NURSERY_PAGES
/* AI-authored (nursery Step 1): the birth type selects a young page. */
BENDERGC_PRIVATE void *bender_slab_alloc_typed(int class_index, BenderSlabPage **page_out, int type);
#endif
BENDERGC_PRIVATE void bender_fiber_drop_cursors(BenderFiber *f);
BENDERGC_PRIVATE void bender_slab_free_pages(void);
BENDERGC_PRIVATE void bender_slab_merge_free(void);
BENDERGC_PRIVATE void bender_gc_release_on(BenderSlabState *ss, BenderGCObject *mem,
                                           BenderSlabPage *page);

/* gc_trim.c */
BENDERGC_PRIVATE void bender_slab_major_reset(void);
BENDERGC_PRIVATE size_t bender_slab_trim_pages_ex(BenderSlabState *ss, int os_return);
BENDERGC_PRIVATE void bender_slab_trim_verify(BenderSlabState *ss);

/* gc_sweep_heaps.c */
BENDERGC_PRIVATE int bender_heap_verify_on(void);
BENDERGC_PRIVATE void bender_slab_live_verify(const char *where);
BENDERGC_PRIVATE void bender_heap_verify(const char *where);
BENDERGC_PRIVATE void bender_sweep_kind(int kind, int is_minor, uint32_t only_owner, int walk_fibers);
BENDERGC_PRIVATE void bender_sweep_drain_pending(void);
BENDERGC_PRIVATE void bender_sweep_heaps(int walk_fibers);
BENDERGC_PRIVATE void bender_sweep_fiber_owned(BenderFiber *f);
BENDERGC_PRIVATE void bender_sweep_proc_owned(BenderFiber *f);
BENDERGC_PRIVATE void bender_sweep_heaps_owned(BenderFiber *f);

/* gc_census.c */
BENDERGC_PRIVATE void bender_census_remove(BenderFiber *f);

/* gc_barrier.c */
BENDERGC_PRIVATE int bender_gc_minor_skip(BenderGCObject *mem);
/* C4: everything bender_gcalloc_fast (gc_alloc_fast.h) declines. Kept out of
 * line so the inline fast path and bender_gcalloc stay small. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
BENDERGC_PRIVATE void *bender_gcalloc_slow(enum BenderMemoryType type, size_t size);
/* As above; `charge` is added to the major trigger instead of `size`. */
BENDERGC_PRIVATE void *bender_gcalloc_slow_charge(enum BenderMemoryType type, size_t size, size_t charge);

/* gc_roots.c */
BENDERGC_PRIVATE void bender_mark_roots(void);
BENDERGC_PRIVATE void bender_mark_drain_deferred(size_t base);
BENDERGC_PRIVATE void bender_free_all_scratch(void);
BENDERGC_PRIVATE void free_one_scratch(BenderScratch *s);
BENDERGC_PRIVATE BenderScratch *bender_mem2scratch(void *mem);

/* gc_verify.c */
BENDERGC_PRIVATE int bender_gc_verify_minor(void);

/* gc_collect_scoped.c */
BENDERGC_PRIVATE void bender_xfb_bucket_append(BenderSlabState *ss, uint32_t owner, Bender cobj);
BENDERGC_PRIVATE void bender_xfb_bucket_append_once(BenderSlabState *ss, uint32_t owner, Bender cobj);
BENDERGC_PRIVATE void bender_xfb_mark_owned(BenderSlabState *ss, uint32_t owner);
BENDERGC_PRIVATE void bender_fiber_minor_reset(BenderFiber *f);
BENDERGC_PRIVATE int bender_proc_minor_has_candidates(BenderFiber *f);
BENDERGC_PRIVATE void bender_proc_minor_clear_stamps(BenderFiber *f);

/* AI-authored B5b fresh unlisted births (gc_nursery_unlisted.c). Hooks sit on
 * existing collector lines and expand to nothing unless nursery pages are
 * compiled in. A page's objects stay off the object lists from birth until
 * something needs them listed; every list-walking collector path is either
 * preceded by materialization or enumerates unlisted extents. */
#if BENDER_NURSERY_PAGES
BENDERGC_PRIVATE int bender_np_unlisted_birth(void *page, BenderGCObject *mem);
BENDERGC_PRIVATE void bender_np_list_page(BenderSlabState *ss, void *page);
BENDERGC_PRIVATE void bender_np_list_owner(BenderFiber *f);
BENDERGC_PRIVATE void bender_np_list_all(void);
BENDERGC_PRIVATE void bender_np_list_teardown(void);
BENDERGC_PRIVATE void bender_np_fiber_death(BenderFiber *f);
BENDERGC_PRIVATE void bender_np_quarantine_debt(BenderGCObject *mem);
BENDERGC_PRIVATE void bender_np_unlisted_verify(BenderSlabState *ss, const char *where);
BENDERGC_PRIVATE void bender_np_unlisted_count_pages(BenderSlabState *ss);
BENDERGC_PRIVATE size_t bender_np_unlisted_total(void);
#define BENDER_NP_UNLISTED_BIRTH(page, mem) bender_np_unlisted_birth((page), (mem))
#define BENDER_NP_LIST_ENTRY() bender_np_list_all()
#define BENDER_NP_LIST_TEARDOWN() bender_np_list_teardown()
#define BENDER_NP_LIST_OWNER(f) bender_np_list_owner(f)
#define BENDER_NP_LIST_PAGE(ss, page) bender_np_list_page((ss), (page))
#define BENDER_NP_FIBER_DEATH(f) bender_np_fiber_death(f)
#define BENDER_NP_QUARANTINE_DEBT(m) bender_np_quarantine_debt(m)
#define BENDER_NP_UNLISTED_TOTAL() bender_np_unlisted_total()
#ifdef BENDER_NP_TEST_SKIP_ENTRY_LIST
#undef BENDER_NP_LIST_ENTRY
#define BENDER_NP_LIST_ENTRY() ((void) 0)
#endif
#ifdef BENDER_NP_TEST_SKIP_TEARDOWN_LIST
#undef BENDER_NP_LIST_TEARDOWN
#define BENDER_NP_LIST_TEARDOWN() ((void) 0)
#endif
#ifdef BENDER_NP_TEST_SKIP_MIXED_LIST
#undef BENDER_NP_LIST_PAGE
#define BENDER_NP_LIST_PAGE(ss, page) ((void) 0)
#endif
#ifdef BENDER_NP_TEST_SKIP_DEATH_LIST
#undef BENDER_NP_FIBER_DEATH
#define BENDER_NP_FIBER_DEATH(f) ((void) 0)
#endif
#ifdef BENDER_NP_TEST_MARK_SKIP
/* Mutant: the marker skips objects born on a fresh unlisted page. */
BENDERGC_PRIVATE int bender_np_test_fresh(void *head);
#undef bender_gc_mark
#define bender_gc_mark(m) do { if (!bender_np_test_fresh(bender_gc_header(m))) \
    bender_gc_stamp((BenderGCObject *) bender_gc_header(m), bender_gc_epoch); } while (0)
#endif
#ifdef BENDER_NP_TEST_SWEEP_LIVE
/* Mutant: the sweep treats a live, formerly unlisted object as dead. */
BENDERGC_PRIVATE int bender_np_test_fresh(void *head);
#define BENDER_NP_SWEEP_REACHABLE(m) && !bender_np_test_fresh(m)
#endif
#else
#define BENDER_NP_UNLISTED_BIRTH(page, mem) 0
#define BENDER_NP_LIST_ENTRY() ((void) 0)
#define BENDER_NP_LIST_TEARDOWN() ((void) 0)
#define BENDER_NP_LIST_OWNER(f) ((void) 0)
#define BENDER_NP_LIST_PAGE(ss, page) ((void) 0)
#define BENDER_NP_FIBER_DEATH(f) ((void) 0)
#define BENDER_NP_QUARANTINE_DEBT(m) ((void) 0)
#define BENDER_NP_UNLISTED_TOTAL() 0
#endif
#ifndef BENDER_NP_SWEEP_REACHABLE
#define BENDER_NP_SWEEP_REACHABLE(m)
#endif

#endif

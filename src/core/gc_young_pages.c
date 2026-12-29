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

/* AI-authored (G1/G2 nursery Step 1): young pages, the allocation side.
 * Page claim and bump, the reserve, a dying fiber's hand-over to the orphan
 * list, enumeration of every young object, the stamp pre-clear, and the typed
 * barrier entries with the young fast exit. See gc_young.h and
 * docs/internals/gc-nursery-design.md sections 4 and 6.7. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include <unistd.h>
#include "symcache.h"
#include "gc.h"
#include "gc_internal.h"
#include "gc_young.h"
#include "proc.h"
#include "util.h"
#include "fiber.h"
#include "ev.h"
#include "vector.h"
#include "compile.h"
#include "arena.h"
#include "array_cells.h"
#include "native_frame.h"
#include "gc_alloc_fast.h"
#include "gc_gen_barrier.h"
#endif

/* The young bit must be disjoint from every other bit of the GC header: the
 * type mask, the epoch mask, DISABLED, ISOLATED, the array, buffer and fiber
 * header flags, and the record descriptor id (bits 16 and up). The table's
 * stack flag is asserted in table.c, where it is defined. */
_Static_assert((BENDER_MEM_YOUNG & BENDER_MEM_TYPEBITS) == 0, "YOUNG overlaps the type bits");
_Static_assert((BENDER_MEM_YOUNG & BENDER_MEM_EPOCH_MASK) == 0, "YOUNG overlaps the epoch");
_Static_assert((BENDER_MEM_YOUNG & BENDER_MEM_DISABLED) == 0, "YOUNG overlaps DISABLED");
_Static_assert((BENDER_MEM_YOUNG & BENDER_MEM_ISOLATED) == 0, "YOUNG overlaps ISOLATED");
_Static_assert((BENDER_MEM_YOUNG & BENDER_ARRAY_FLAGS_IN_OBJECT) == 0,
               "YOUNG overlaps an array flag");
_Static_assert((BENDER_MEM_YOUNG & BENDER_BUFFER_FLAG_NO_REALLOC) == 0, "YOUNG overlaps a buffer flag");
_Static_assert((BENDER_MEM_YOUNG & (BENDER_FIBER_EV_GCFLAG_CANCELED | BENDER_FIBER_EV_GCFLAG_SUSPENDED |
                                    BENDER_FIBER_EV_GCFLAG_ROOT)) == 0, "YOUNG overlaps a fiber GC flag");
_Static_assert(BENDER_MEM_YOUNG < (1 << 16), "YOUNG overlaps the record descriptor id");

/* AI-authored (G1 Step 5, design section 1.4): OLD, REMEMBERED and AGED are
 * disjoint from each other and from every other header bit, below the record
 * descriptor id, and the type mask still holds every memory type. */
#define BENDER_GEN_BITS_ (BENDER_MEM_OLD | BENDER_MEM_REMEMBERED | BENDER_MEM_AGED)
_Static_assert((BENDER_MEM_OLD & BENDER_MEM_REMEMBERED) == 0 && (BENDER_MEM_OLD & BENDER_MEM_AGED) == 0 &&
               (BENDER_MEM_REMEMBERED & BENDER_MEM_AGED) == 0, "generational bits overlap");
_Static_assert((BENDER_GEN_BITS_ & BENDER_MEM_TYPEBITS) == 0, "a generational bit overlaps the type bits");
_Static_assert((BENDER_GEN_BITS_ & BENDER_MEM_EPOCH_MASK) == 0, "a generational bit overlaps the epoch");
_Static_assert((BENDER_GEN_BITS_ & (BENDER_MEM_YOUNG | BENDER_MEM_DISABLED | BENDER_MEM_ISOLATED)) == 0,
               "a generational bit overlaps YOUNG, DISABLED or ISOLATED");
_Static_assert((BENDER_GEN_BITS_ & BENDER_ARRAY_FLAGS_IN_OBJECT) == 0, "a generational bit overlaps an array flag");
_Static_assert((BENDER_GEN_BITS_ & BENDER_BUFFER_FLAG_NO_REALLOC) == 0, "a generational bit overlaps a buffer flag");
_Static_assert((BENDER_GEN_BITS_ & BENDER_TUPLE_FLAG_BRACKETCTOR) == 0, "a generational bit overlaps a tuple flag");
_Static_assert((BENDER_GEN_BITS_ & BENDER_FUNCFLAG_TRACE) == 0, "a generational bit overlaps a function flag");
_Static_assert((BENDER_GEN_BITS_ & (BENDER_FIBER_EV_GCFLAG_CANCELED | BENDER_FIBER_EV_GCFLAG_SUSPENDED |
                                    BENDER_FIBER_EV_GCFLAG_ROOT)) == 0, "a generational bit overlaps a fiber GC flag");
_Static_assert(BENDER_GEN_BITS_ < (1 << 16), "a generational bit overlaps the record descriptor id");
_Static_assert(BENDER_MEMORY_ARRAY_WEAK <= BENDER_MEM_TYPEBITS, "the type mask is too narrow");
_Static_assert(BENDER_MEM_TYPEBITS == BENDER_GC_TYPE_MASK, "BENDER_GC_TYPE_MASK (bender.h) must equal BENDER_MEM_TYPEBITS");
#undef BENDER_GEN_BITS_

/* AI-authored (Step 2): the constants generated code builds young objects
 * with (bender-native-alloc.h) are this runtime's. Those that hold on every
 * target are asserted; the inline-array tiers depend on the pointer size and
 * the inline maximum, so bender_young_init compares them at run time and
 * leaves inline native births off on a mismatch (for example on a 32-bit
 * target), where generated code then calls the constructors. */
_Static_assert(BENDER_NA_PAGE_SIZE == BENDER_SLAB_PAGE_SIZE, "native alloc: page size");
_Static_assert(BENDER_NA_MEM_YOUNG == BENDER_MEM_YOUNG, "native alloc: young bit");
_Static_assert(BENDER_NA_MEM_OLD == BENDER_MEM_OLD, "native alloc: old bit");
_Static_assert(BENDER_NA_MEM_REMEMBERED == BENDER_MEM_REMEMBERED, "native alloc: remembered bit");
_Static_assert(BENDER_NA_MEMORY_ARRAY == BENDER_MEMORY_ARRAY, "native alloc: array type");
_Static_assert(BENDER_NA_ARRAY_FLAG_INLINE == BENDER_ARRAY_FLAG_INLINE, "native alloc: inline flag");

static int bender_young_native_layout_ok(void) {
#if BENDER_ARRAY_INLINE_MAX == 8 && !defined(BENDER_EXPERIMENTAL_ARRAY_INLINE8)
    static const int cls[3] = {BENDER_NA_ARRAY_T1_CLS, BENDER_NA_ARRAY_T2_CLS, BENDER_NA_ARRAY_T3_CLS};
    static const size_t slot[3] = {BENDER_NA_ARRAY_T1_SLOT, BENDER_NA_ARRAY_T2_SLOT, BENDER_NA_ARRAY_T3_SLOT};
    static const int32_t cap[3] = {BENDER_NA_ARRAY_T1_CAP, BENDER_NA_ARRAY_T2_CAP, BENDER_NA_ARRAY_T3_CAP};
    /* The tiers of array.c: the class one element, one more than the first
     * tier's capacity, and BENDER_ARRAY_INLINE_MAX elements round to. */
    int32_t need[3] = {1, BENDER_NA_ARRAY_T1_CAP + 1, BENDER_ARRAY_INLINE_MAX};
    if (BENDER_NA_ARRAY_INLINE_OFFSET != BENDER_ARRAY_INLINE_OFFSET) return 0;
    if (BENDER_NA_ARRAY_HEADER_SLOT != bender_slab_classes[bender_gcalloc_fast_class(sizeof(BenderArray))])
        return 0;
    for (int t = 0; t < 3; t++) {
        int c = bender_gcalloc_fast_class(BENDER_ARRAY_INLINE_OFFSET + (size_t) need[t] * sizeof(Bender));
        if (c != cls[t] || bender_slab_classes[c] != slot[t] ||
                (int32_t) ((slot[t] - BENDER_ARRAY_INLINE_OFFSET) / sizeof(Bender)) != cap[t])
            return 0;
    }
    return BENDER_NA_ARRAY_T3_CAP == BENDER_ARRAY_INLINE_MAX;
#else
    return 0;
#endif
}

BENDERGC_PRIVATE void bender_young_init(BenderSlabState *ss) {
#if BENDER_GC_YOUNG
    /* Narrow scoped marking is incomplete: every allocation stays listed. */
    ss->young_on = (BENDER_GC_SCOPED_NARROW != bender_gc_scoped_mode());
    ss->young_native_ok = ss->young_on && bender_young_native_layout_ok();
    /* AI-authored (G1 Step 5.4): tenuring follows young pages. */
    ss->gen_on = (uint8_t) (BENDER_GC_GENERATIONAL && ss->young_on);
#else
    ss->young_on = 0;
    ss->young_native_ok = 0;
#endif
}

/* The page behind the class's reserve or a fresh arena page, initialised as a
 * young page of `req`, linked as the new chain head over `prev`. NULL on
 * out-of-memory (the caller reports it). */
static BenderSlabPage *bender_young_claim(BenderSlabState *ss, BenderFiber *req, int cls,
                                          BenderSlabPage *prev) {
    BenderSlabPage *page = ss->young_reserve;
    if (NULL != page) {
        ss->young_reserve = page->next;
        ss->young_reserve_n--;
    } else {
        page = bender_slab_page_alloc(ss);
        if (NULL == page) return NULL;
        BENDER_SLAB_UNPOISON(page, BENDER_SLAB_PAGE_SIZE);
        page->magic = BENDER_SLAB_MAGIC;
        if (!BENDER_SLAB_IN_ARENA(ss, page)) {
            if (!bender_slab_dir_insert(page)) {
                bender_slab_page_free(ss, page);
                return NULL;
            }
            ss->young_fallback_pages++;
        }
        if (BENDER_SLAB_IN_ARENA(ss, page))
            BENDER_SLAB_POISON(BENDER_SLAB_SLOTS(page), BENDER_SLAB_USABLE);
    }
    page->next = NULL;
    page->class_index = (int32_t) cls;
    page->age = 0;
    page->dirty = 0;
    page->bump = 0;
    page->live = 0;
    page->mixed = 0;
    page->isolated = 0;
    page->kind = BENDER_PAGE_YOUNG;
    page->visit = 0;
    page->aging = 0;
    page->marked = 0;
    page->mark_cycle = 0;
    page->recount = 0;
    page->owner = req->gc_owner;
    page->owner_prev = (NULL != prev && BENDER_PAGE_YOUNG == prev->kind) ? prev : NULL;
    if (NULL != prev) prev->cursor = 0;
    page->cursor = 1;
    ss->young_pages++;
    return page;
}

/* AI-authored (Step 2): charge everything born on f's young cursor pages
 * since their last sync, and write their extents back to `bump`. The births
 * were made by f while it was the running plain fiber, so each slot counts
 * toward f's nursery and total bytes, the VM's young bytes, the major trigger
 * and the block count, less the credits the births recorded (their own,
 * smaller charges: gc_young_alloc.h, array.c). This is the per-object
 * accounting of Step 1, deferred to page granularity. Every sweep of f's
 * chains, every cursor change and f's hand-over sync first; the read-only
 * walks (bender_young_each_page) read a cursor page's live extent from
 * young_top instead, and count objects from the synced extents, which is
 * what block_count holds. */
BENDERGC_PRIVATE void bender_young_sync(BenderFiber *f) {
    size_t bytes = 0, objs = 0;
    for (int cls = 0; cls < BENDER_SLAB_NCLASSES; cls++) {
        char *top = f->young_top[cls];
        if (NULL == top) continue;
        BenderSlabPage *p = bender_young_top_page(top);
        /* AI-authored (G1 Step 5.5): an aging cursor page's top marks it full;
         * its extent is its bump, already charged. */
        if (p->aging) continue;
        int32_t ext = (int32_t) (top - (char *) BENDER_SLAB_SLOTS(p));
        if (ext == p->bump) continue;
        size_t d = (size_t) (ext - p->bump);
        bytes += d;
        objs += d / bender_slab_classes[cls];
        p->bump = ext;
    }
    size_t cmin = f->young_credit_minor, cmaj = f->young_credit_major;
    f->young_credit_minor = 0;
    f->young_credit_major = 0;
    if (cmin > bytes || cmaj > bytes) {
        /* A credit without its birth: a cursor moved without a sync. */
        fprintf(stderr, "young sync: credits %zu/%zu exceed %zu synced bytes\n", cmin, cmaj, bytes);
        abort();
    }
    if (0 == bytes) return;
    f->gc_nursery_bytes += bytes - cmin;
    f->gc_total_bytes += bytes;
    bender_vm.gc_young_bytes += bytes - cmin;
    bender_vm.next_collection += bytes - cmaj; BENDER_PRESSURE_CHARGE(bytes - cmaj);
    bender_vm.block_count += objs;
}

/* NfCtx.ytop (native_frame.h): generated code may bump f's young cursors
 * inline exactly when that is the runtime's own birth: young pages on, no
 * construction override, no work counters, the inline-array layout of
 * bender-native-alloc.h, and a build whose young birth has no hook (no
 * allocation counting, arena poisoning, test effect, census check or
 * fast-path kill switch). The cursor array itself is returned, so the
 * refills the fallback constructors make are seen by the next inline
 * birth. */
char **bender_young_native_cursor(BenderFiber *f) {
#if BENDER_GC_YOUNG && BENDER_GC_ALLOC_FAST && !defined(BENDER_ALLOC_COUNT) && \
        !defined(BENDER_ARENA_ASAN) && !defined(BENDER_NATIVE_V2_TEST)
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == f || NULL == ss || !ss->young_native_ok || NULL != bender_vm.gc_alloc_ctx ||
            BENDER_WORK_COUNTING_FAST())
        return NULL;
    return f->young_top;
#else
    (void) f;
    return NULL;
#endif
}

/* Birth of an eligible object on the requesting plain fiber's own young
 * cursor (the inline path found no room, or the slow path was taken). A full
 * or missing cursor page is synced and replaced by a reserve or fresh page.
 * The object is NOT listed, `page->live` is not maintained for a young page,
 * and nothing is charged here: the page's next sync charges the slot, and
 * the caller records the birth's credit. The caller writes the header. */
BENDERGC_PRIVATE void *bender_young_bump(BenderSlabState *ss, BenderFiber *req, int cls,
                                         BenderSlabPage **page_out) {
    size_t slot = bender_slab_classes[cls];
    void *out = bender_native_young_bump(&req->young_top[cls], slot);
    if (NULL == out) {
        BenderSlabPage *old = bender_young_top_page(req->young_top[cls]);
        if (NULL != old) bender_young_sync(req);
        BenderSlabPage *page = bender_young_claim(ss, req, cls, old);
        if (NULL == page) return NULL;
        req->young_top[cls] = (char *) BENDER_SLAB_SLOTS(page);
        out = bender_native_young_bump(&req->young_top[cls], slot);
    }
    BENDER_SLAB_UNPOISON(out, slot);
    *page_out = (BenderSlabPage *) ((uintptr_t) out & BENDER_SLAB_PAGE_MASK);
    return out;
}

/* A page that no longer holds any object: onto the fixed reserve, or, past
 * its cap, back to the arena, or, for a fallback page (arena off, refused or
 * full), out of the directory and back to the allocator. A reset page holds
 * no free-list slot and is on no chain once it leaves its own, so nothing
 * points into it; bender_slab_page_for misses it once the entry is gone. */
BENDERGC_PRIVATE void bender_young_page_to_reserve(BenderSlabState *ss, BenderSlabPage *p) {
    p->kind = BENDER_PAGE_RESERVE;
    p->owner_prev = NULL;
    p->cursor = 0;
    p->aging = 0;
    p->bump = 0;
    p->visit = 0;
    ss->young_pages--;
    if (ss->young_reserve_n >= BENDER_YOUNG_RESERVE_MAX) {
        /* BENDER_GC_ARENA_TRIM=0 frees no arena page (gc_trim.c): the excess
         * then stays on the reserve, as a listed empty page stays on its
         * class list. */
        if (BENDER_SLAB_IN_ARENA(ss, p)) {
            if (0 != bender_gc_arena_trim_mode()) {
                p->magic = 0;
                BENDER_SLAB_POISON(BENDER_SLAB_SLOTS(p), BENDER_SLAB_USABLE);
                (void) bender_arena_page_put(&ss->arena, p);
                return;
            }
        } else if (bender_slab_dir_remove(p)) {
            /* No magic clear: the page is freed at once, and once out of the
             * directory bender_slab_page_for no longer reads its header. */
            ss->young_fallback_pages--;
            ss->young_fallback_returned++;
            bender_slab_page_free(ss, p);
            return;
        }
    }
    p->next = ss->young_reserve;
    ss->young_reserve = p;
    ss->young_reserve_n++;
}

/* A dying fiber's young chains become orphans: O(1) per class, no page walk
 * (design section 6.7). The sync writes the cursor extents back first.
 * Called before any early return of the retire path. */
BENDERGC_PRIVATE void bender_young_handover(BenderFiber *f) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    bender_young_sync(f);
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        BenderSlabPage *p = bender_young_top_page(f->young_top[i]);
#ifdef BENDER_YOUNG_TEST_DROP_HANDOVER
        /* Mutant: abandon the chain. */
        if (NULL != p) { f->young_top[i] = NULL; continue; }
#endif
        if (NULL == p) continue;
        f->young_top[i] = NULL;
        p->cursor = 0;
        /* An empty head (a reset cursor: every collection that sweeps the
         * chain leaves it so, in particular the major whose globals sweep
         * frees this fiber) holds nothing to decide: it goes straight to the
         * reserve, and only the older pages, if any, become an orphan chain.
         * So a fiber freed by a major leaves no orphan for a later one. */
        if (0 == p->bump) {
            BenderSlabPage *older = p->owner_prev;
            bender_young_page_to_reserve(ss, p);
            p = older;
            if (NULL == p) continue;
        }
        p->next = ss->young_orphans;
        ss->young_orphans = p;
        ss->young_orphan_pages++;
    }
}

/* Visit every young page chain: each census fiber's, then the orphans'.
 * `extent` is each page's live extent: a cursor page's runs to its fiber's
 * young_top, beyond the `bump` its last sync wrote. The walk is read-only (it
 * syncs nothing), so a verifier that enumerates moves no counter. */
typedef void (*BenderYoungPageFn)(BenderSlabState *, BenderSlabPage *, size_t, void *);
static void bender_young_each_page(BenderSlabState *ss, BenderYoungPageFn fn, void *ctx) {
    for (size_t fi = 0; fi < ss->fibers_count; fi++) {
        BenderFiber *f = ss->fibers[fi];
        for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
            BenderSlabPage *p = bender_young_top_page(f->young_top[i]);
            if (NULL == p) continue;
            fn(ss, p, p->aging ? (size_t) p->bump : (size_t) (f->young_top[i] - (char *) BENDER_SLAB_SLOTS(p)), ctx);
            for (p = p->owner_prev; NULL != p; p = p->owner_prev) fn(ss, p, (size_t) p->bump, ctx);
        }
    }
    for (BenderSlabPage *h = ss->young_orphans; NULL != h; h = h->next)
        for (BenderSlabPage *p = h; NULL != p; p = p->owner_prev) fn(ss, p, (size_t) p->bump, ctx);
}

typedef struct {
    void (*fn)(BenderGCObject *, BenderSlabPage *, void *);
    void *ctx;
} BenderYoungEach;

static void bender_young_each_cb(BenderSlabState *ss, BenderSlabPage *p, size_t extent, void *vctx) {
    BenderYoungEach *e = (BenderYoungEach *) vctx;
    size_t slot = bender_slab_classes[p->class_index];
    (void) ss;
    for (size_t off = 0; off + slot <= extent; off += slot)
        e->fn((BenderGCObject *) ((char *) BENDER_SLAB_SLOTS(p) + off), p, e->ctx);
}

/* Every unlisted young object (each slot below its page's live extent). */
BENDERGC_PRIVATE void bender_young_each(void (*fn)(BenderGCObject *, BenderSlabPage *, void *), void *ctx) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    BenderYoungEach e = { fn, ctx };
    if (NULL == ss || !ss->young_on) return;
    bender_young_each_page(ss, bender_young_each_cb, &e);
}

static void bender_young_clear_cb(BenderSlabState *ss, BenderSlabPage *p, size_t extent, void *ctx) {
    size_t slot = bender_slab_classes[p->class_index];
    (void) ss; (void) ctx;
    for (size_t off = 0; off + slot <= extent; off += slot)
        ((BenderGCObject *) ((char *) BENDER_SLAB_SLOTS(p) + off))->flags &= ~BENDER_MEM_EPOCH_MASK;
}

/* bender_clear_all_reachable_bits for the unlisted objects: the major
 * pre-clear, the stamp-log overflow fallback and BENDER_GC_STAMP_LOG=0. */
BENDERGC_PRIVATE void bender_young_clear_stamps(void) {
#ifndef BENDER_YOUNG_TEST_SKIP_CLEAR
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || !ss->young_on) return;
    bender_young_each_page(ss, bender_young_clear_cb, NULL);
#endif
}

static void bender_young_total_cb(BenderSlabState *ss, BenderSlabPage *p, size_t extent, void *ctx) {
    (void) ss; (void) extent;
    *(size_t *) ctx += (size_t) p->bump / bender_slab_classes[p->class_index];
}

/* Unlisted objects counted from the SYNCED extents (`bump`): exactly the
 * young objects block_count includes (a cursor page's later births are
 * counted at its next sync). */
BENDERGC_PRIVATE size_t bender_young_total(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    size_t n = 0;
    if (NULL == ss || !ss->young_on) return 0;
    bender_young_each_page(ss, bender_young_total_cb, &n);
    return n;
}

/* Free the young and reserve pages (teardown). Arena pages go with the
 * arena; fallback pages are freed here. */
BENDERGC_PRIVATE void bender_young_free_all(BenderSlabState *ss) {
    for (size_t fi = 0; fi < ss->fibers_count; fi++) {
        BenderFiber *f = ss->fibers[fi];
        for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
            BenderSlabPage *p = bender_young_top_page(f->young_top[i]);
            if (NULL == p) continue;
            f->young_top[i] = NULL;
            while (NULL != p) { BenderSlabPage *prev = p->owner_prev; bender_slab_page_free(ss, p); p = prev; }
        }
    }
    for (BenderSlabPage *h = ss->young_orphans; NULL != h;) {
        BenderSlabPage *nexth = h->next;
        for (BenderSlabPage *p = h; NULL != p;) { BenderSlabPage *prev = p->owner_prev; bender_slab_page_free(ss, p); p = prev; }
        h = nexth;
    }
    for (BenderSlabPage *p = ss->young_reserve; NULL != p;) {
        BenderSlabPage *next = p->next;
        bender_slab_page_free(ss, p);
        p = next;
    }
    ss->young_orphans = NULL;
    ss->young_reserve = NULL;
    ss->young_reserve_n = 0;
    ss->young_pages = 0;
    ss->young_orphan_pages = 0;
    ss->young_fallback_pages = 0;
    ss->young_fallback_returned = 0;
}

/* ------------------------------------------------------------------------
 * Typed barrier entries (design section 5.3, review finding 9). The
 * container is known to be a GC object of that type, unlike the generic
 * entry, whose obj may be a thread-handle payload (ev.c). A store of a
 * young value into a young container of the same owner needs nothing the
 * generic barrier would do (both pages are young, unowned-by-nobody and
 * unisolated), so it returns before any page lookup.
 * ---------------------------------------------------------------------- */
static inline int bender_young_same_owner(void *container, Bender value) {
#if BENDER_GC_YOUNG
    BenderGCObject *c = (BenderGCObject *) container;
    if (!(c->flags & BENDER_MEM_YOUNG)) return 0;
    /* The header switch is shared with the verifiers (gc_gen_barrier.h).
     * Only young-eligible types (gc_young.h) can carry YOUNG, so the wider
     * switch exits for exactly the values the narrow one did, plus young
     * records, for which the generic barrier also does nothing. */
    BenderGCObject *v = bender_gc_value_header(value);
    if (NULL == v || !(v->flags & BENDER_MEM_YOUNG)) return 0;
    BenderSlabPage *pc = (BenderSlabPage *) ((uintptr_t) c & BENDER_SLAB_PAGE_MASK);
    BenderSlabPage *pv = (BenderSlabPage *) ((uintptr_t) v & BENDER_SLAB_PAGE_MASK);
    return pc == pv || (!pc->mixed && !pv->mixed && pc->owner == pv->owner);
#else
    (void) container; (void) value;
    return 0;
#endif
}

void bender_gc_barrier_array(BenderArray *array, Bender value) {
    if (bender_young_same_owner(array, value)) {
        BENDER_GC_WORK_TICK(work_barrier_calls); /* counter parity with the generic entry */
        return;
    }
#ifndef BENDER_GEN_TEST_DROP_ARRAY_BARRIER
    bender_gc_gen_barrier(&array->gc, value);
#endif
    bender_gc_barrier(array, value);
}

void bender_gc_barrier_table(BenderTable *table, Bender value) {
    if (bender_young_same_owner(table, value)) {
        BENDER_GC_WORK_TICK(work_barrier_calls); /* counter parity with the generic entry */
        return;
    }
#ifndef BENDER_GEN_TEST_DROP_TABLE_BARRIER
    bender_gc_gen_barrier(&table->gc, value);
#endif
    bender_gc_barrier(table, value);
}

void bender_gc_barrier_record(void *header, Bender value) {
    if (bender_young_same_owner(header, value)) {
        BENDER_GC_WORK_TICK(work_barrier_calls); /* counter parity with the generic entry */
        return;
    }
#ifndef BENDER_GEN_TEST_DROP_RECORD_BARRIER
    bender_gc_gen_barrier((BenderGCObject *) header, value);
#endif
    bender_gc_barrier(header, value);
}

/* AI-authored (G1 Step 5, design 2.3): the typed entry for any other GC
 * header (a detached closure environment, a table reached as a header). */
void bender_gc_barrier_object(BenderGCObject *object, Bender value) {
    if (bender_young_same_owner(object, value)) {
        BENDER_GC_WORK_TICK(work_barrier_calls); /* counter parity with the generic entry */
        return;
    }
    bender_gc_gen_barrier(object, value);
    bender_gc_barrier(object, value);
}

/* The public barrier (bender.h): gcobject starts with a BenderGCObject. */
BENDER_API void bender_gc_write_barrier(void *gcobject, Bender value) {
    bender_gc_barrier_object((BenderGCObject *) gcobject, value);
}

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
#include "features.h"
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

BENDERGC_PRIVATE void bender_young_init(BenderSlabState *ss) {
#if BENDER_GC_YOUNG
    /* Narrow scoped marking is incomplete: every allocation stays listed. */
    ss->young_on = (BENDER_GC_SCOPED_NARROW != bender_gc_scoped_mode());
#else
    ss->young_on = 0;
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

/* Birth of an eligible object on the requesting plain fiber's own young
 * cursor: bender_slab_alloc has already found no free-list hole (holes
 * first). Counters are exactly those of the listed bump path, so the GC
 * schedule is unchanged; the object is NOT listed and `page->live` is not
 * maintained for a young page. The caller writes the header. */
BENDERGC_PRIVATE void *bender_young_bump(BenderSlabState *ss, BenderFiber *req, int cls,
                                         BenderSlabPage **page_out) {
    size_t slot = bender_slab_classes[cls];
    BenderSlabPage *page = req->nursery_cur[cls];
    if (NULL == page || BENDER_PAGE_YOUNG != page->kind ||
            (size_t) page->bump + slot > (size_t) BENDER_SLAB_USABLE) {
        page = bender_young_claim(ss, req, cls, page);
        if (NULL == page) return NULL;
        req->nursery_cur[cls] = page;
    }
    void *out = (char *) BENDER_SLAB_SLOTS(page) + page->bump;
    BENDER_SLAB_UNPOISON(out, slot);
    page->bump += (int32_t) slot;
    req->gc_nursery_bytes += slot;
    req->gc_total_bytes += slot;
    /* The listed bump path's young-bytes rule for a plain running fiber. */
    if (req == bender_vm.fiber && NULL == req->proc) bender_vm.gc_young_bytes += slot;
    *page_out = page;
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
    p->bump = 0;
    p->visit = 0;
    ss->young_pages--;
    if (ss->young_reserve_n >= BENDER_YOUNG_RESERVE_MAX) {
        if (BENDER_SLAB_IN_ARENA(ss, p)) {
            p->magic = 0;
            BENDER_SLAB_POISON(BENDER_SLAB_SLOTS(p), BENDER_SLAB_USABLE);
            (void) bender_arena_page_put(&ss->arena, p);
            return;
        }
        if (bender_slab_dir_remove(p)) {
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
 * (design section 6.7). The page extents are current (bump is advanced per
 * allocation). Called before any early return of the retire path. */
BENDERGC_PRIVATE void bender_young_handover(BenderFiber *f) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        BenderSlabPage *p = f->nursery_cur[i];
#ifdef BENDER_YOUNG_TEST_DROP_HANDOVER
        /* Mutant: abandon the chain. */
        if (NULL != p && BENDER_PAGE_YOUNG == p->kind) { f->nursery_cur[i] = NULL; continue; }
#endif
        if (NULL == p || BENDER_PAGE_YOUNG != p->kind) continue;
        f->nursery_cur[i] = NULL;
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

/* Visit every young page chain: each census fiber's, then the orphans'. */
typedef void (*BenderYoungPageFn)(BenderSlabState *, BenderSlabPage *, void *);
static void bender_young_each_page(BenderSlabState *ss, BenderYoungPageFn fn, void *ctx) {
    for (size_t fi = 0; fi < ss->fibers_count; fi++) {
        BenderFiber *f = ss->fibers[fi];
        for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
            BenderSlabPage *p = f->nursery_cur[i];
            if (NULL == p || BENDER_PAGE_YOUNG != p->kind) continue;
            for (; NULL != p; p = p->owner_prev) fn(ss, p, ctx);
        }
    }
    for (BenderSlabPage *h = ss->young_orphans; NULL != h; h = h->next)
        for (BenderSlabPage *p = h; NULL != p; p = p->owner_prev) fn(ss, p, ctx);
}

typedef struct {
    void (*fn)(BenderGCObject *, BenderSlabPage *, void *);
    void *ctx;
} BenderYoungEach;

static void bender_young_each_cb(BenderSlabState *ss, BenderSlabPage *p, void *vctx) {
    BenderYoungEach *e = (BenderYoungEach *) vctx;
    size_t slot = bender_slab_classes[p->class_index];
    (void) ss;
    for (size_t off = 0; off + slot <= (size_t) p->bump; off += slot)
        e->fn((BenderGCObject *) ((char *) BENDER_SLAB_SLOTS(p) + off), p, e->ctx);
}

/* Every unlisted young object (each slot below its page's extent). */
BENDERGC_PRIVATE void bender_young_each(void (*fn)(BenderGCObject *, BenderSlabPage *, void *), void *ctx) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    BenderYoungEach e = { fn, ctx };
    if (NULL == ss || !ss->young_on) return;
    bender_young_each_page(ss, bender_young_each_cb, &e);
}

static void bender_young_clear_cb(BenderSlabState *ss, BenderSlabPage *p, void *ctx) {
    size_t slot = bender_slab_classes[p->class_index];
    (void) ss; (void) ctx;
    for (size_t off = 0; off + slot <= (size_t) p->bump; off += slot)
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

static void bender_young_total_cb(BenderSlabState *ss, BenderSlabPage *p, void *ctx) {
    (void) ss;
    *(size_t *) ctx += (size_t) p->bump / bender_slab_classes[p->class_index];
}

/* Unlisted objects, counted from the extents (block_count includes them). */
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
            BenderSlabPage *p = f->nursery_cur[i];
            if (NULL == p || BENDER_PAGE_YOUNG != p->kind) continue;
            f->nursery_cur[i] = NULL;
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
    BenderGCObject *v;
    if (!(c->flags & BENDER_MEM_YOUNG)) return 0;
    switch (bender_type(value)) {
        case BENDER_ARRAY: v = (BenderGCObject *) bender_unwrap_array(value); break;
        case BENDER_TUPLE: v = (BenderGCObject *) bender_tuple_head(bender_unwrap_tuple(value)); break;
        case BENDER_STRUCT: v = (BenderGCObject *) bender_struct_head(bender_unwrap_struct(value)); break;
        case BENDER_STRING: v = (BenderGCObject *) bender_string_head(bender_unwrap_string(value)); break;
        case BENDER_FUNCTION: v = (BenderGCObject *) bender_unwrap_function(value); break;
        default: return 0;
    }
    if (!(v->flags & BENDER_MEM_YOUNG)) return 0;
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
    bender_gc_barrier(array, value);
}

void bender_gc_barrier_table(BenderTable *table, Bender value) {
    if (bender_young_same_owner(table, value)) {
        BENDER_GC_WORK_TICK(work_barrier_calls); /* counter parity with the generic entry */
        return;
    }
    bender_gc_barrier(table, value);
}

void bender_gc_barrier_record(void *header, Bender value) {
    if (bender_young_same_owner(header, value)) {
        BENDER_GC_WORK_TICK(work_barrier_calls); /* counter parity with the generic entry */
        return;
    }
    bender_gc_barrier(header, value);
}

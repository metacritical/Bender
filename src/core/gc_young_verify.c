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

/* AI-authored (G1/G2 nursery Step 1): BENDER_HEAP_VERIFY checks for young
 * pages (design section 6.7). Development only: O(young pages + free-list
 * slots), never run in a normal build. */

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
#endif

static void bender_young_fail(const char *where, const char *what, void *page) {
    fprintf(stderr, "young-verify(%s): %s (page %p)\n", where, what, page);
    abort();
}

/* A page about to be reset: no slot may carry a stamp, and an array slot
 * that owns separate storage on a page not flagged `visit` would leak. */
BENDERGC_PRIVATE void bender_young_verify_reset(BenderSlabPage *p, size_t extent) {
    size_t slot = bender_slab_classes[p->class_index];
    for (size_t off = 0; off + slot <= extent; off += slot) {
        BenderGCObject *obj = (BenderGCObject *) ((char *) BENDER_SLAB_SLOTS(p) + off);
        if (bender_gc_reachable(obj))
            bender_young_fail("reset", "stamped object on a page being reset", p);
        if (!p->visit && BENDER_MEMORY_ARRAY == (obj->flags & BENDER_MEM_TYPEBITS) &&
                !(obj->flags & BENDER_ARRAY_FLAGS_IN_OBJECT) && NULL != ((BenderArray *) obj)->data)
            bender_young_fail("reset", "array owns storage on a page without `visit`", p);
    }
}

/* BENDER_PROC_VERIFY candidates: unmarked young objects of `owner`. */
typedef struct { uint32_t owner; BenderGCObject **cands; size_t *n; size_t max; } BenderYoungCandCtx;
static void bender_young_cand_cb(BenderGCObject *obj, BenderSlabPage *p, void *vctx) {
    BenderYoungCandCtx *c = (BenderYoungCandCtx *) vctx;
    if (*c->n >= c->max || p->mixed || p->owner != c->owner || bender_gc_reachable(obj)) return;
    c->cands[(*c->n)++] = obj;
}

BENDERGC_PRIVATE void bender_young_proc_candidates(uint32_t owner, BenderGCObject **cands, size_t *n,
                                                   size_t max) {
    BenderYoungCandCtx c = { owner, cands, n, max };
    bender_young_each(bender_young_cand_cb, &c);
}

/* A fiber's young cursor page is flagged as a cursor. */
BENDERGC_PRIVATE void bender_young_verify_cursor(BenderSlabPage *p, const char *where) {
    if (p->magic != BENDER_SLAB_MAGIC || BENDER_PAGE_YOUNG != p->kind || !p->cursor)
        bender_young_fail(where, "young cursor page is not flagged", p);
}

static void bender_young_verify_page(BenderSlabState *ss, BenderSlabPage *p, const char *where,
                                     uint32_t owner, int check_owner) {
    size_t slot;
    if (p->magic != BENDER_SLAB_MAGIC) bender_young_fail(where, "bad magic", p);
    if (BENDER_PAGE_YOUNG != p->kind) bender_young_fail(where, "page on a chain is not young", p);
    if (p->class_index < 0 || p->class_index >= BENDER_SLAB_NCLASSES)
        bender_young_fail(where, "bad class", p);
    slot = bender_slab_classes[p->class_index];
    if (p->bump < 0 || (size_t) p->bump > (size_t) BENDER_SLAB_USABLE || 0 != (size_t) p->bump % slot)
        bender_young_fail(where, "extent is not a multiple of the class size", p);
    if (check_owner && !p->mixed && p->owner != owner) bender_young_fail(where, "chain is not owner-pure", p);
    if (p->age != 0) bender_young_fail(where, "young page has aged", p);
    /* AI-authored (G1 Step 5.5): an aging page holds survivors (bump > 0). */
    if (p->aging && p->bump <= 0) bender_young_fail(where, "aging page is empty", p);
    if (p->bump > 0 && bender_slab_page_for(BENDER_SLAB_SLOTS(p)) != p)
        bender_young_fail(where, "page not findable by address", p);
    for (size_t off = 0; off < (size_t) p->bump; off += slot) {
        BenderGCObject *obj = (BenderGCObject *) ((char *) BENDER_SLAB_SLOTS(p) + off);
        if (BENDER_MEMORY_NONE == (obj->flags & BENDER_MEM_TYPEBITS) || !(obj->flags & BENDER_MEM_YOUNG))
            bender_young_fail(where, "slot below the extent is not a young object", p);
        if (!bender_young_type_ok(obj->flags & BENDER_MEM_TYPEBITS))
            bender_young_fail(where, "ineligible type on a young page", p);
        if (NULL != obj->data.next) bender_young_fail(where, "young object has a list link", p);
    }
    (void) ss;
}

static size_t bender_young_verify_chain(BenderSlabState *ss, BenderSlabPage *head, const char *where,
                                        uint32_t owner, int check_owner) {
    size_t n = 0;
    for (BenderSlabPage *p = head; NULL != p; p = p->owner_prev) {
        if (++n > ss->young_pages + 1) bender_young_fail(where, "cycle in a young chain", p);
        bender_young_verify_page(ss, p, where, owner, check_owner);
    }
    return n;
}

#ifdef BENDER_GC_ALLOC_VERIFY
BENDERGC_PRIVATE void bender_young_verify_listed_bump(BenderFiber *f, BenderSlabPage *p) {
    static int on = -1;
    if (NULL == p || BENDER_PAGE_YOUNG != p->kind) return;
    if (on < 0) on = bender_heap_verify_on() || NULL != getenv("BENDER_GC_VERIFY");
    if (!on) return;
    /* A host birth has no requesting fiber. */
    fprintf(stderr, "young-verify(alloc): a listed bump of fiber %p (proc=%d strict=%d) "
            "would land on young page %p\n", (void *) f, NULL != f && NULL != f->proc,
            NULL != f ? (int) f->heap_strict : 0, (void *) p);
    abort();
}
#endif

BENDERGC_PRIVATE void bender_young_verify(const char *where) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    size_t pages = 0;
    if (NULL == ss || !ss->young_on) return;
    for (size_t fi = 0; fi < ss->fibers_count; fi++) {
        BenderFiber *f = ss->fibers[fi];
        for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
            BenderSlabPage *p = bender_young_top_page(f->young_top[i]);
            if (NULL == p) continue;
            if (NULL != f->proc || f->heap_strict)
                bender_young_fail(where, "a proc or strict fiber has a young cursor", p);
            /* The cursor sits inside its page's slots (an empty page's top is
             * its first slot, a full one's the next page's base), at or past
             * the extent its last sync wrote, on a slot boundary. */
            {
                size_t ext = (size_t) (f->young_top[i] - (char *) BENDER_SLAB_SLOTS(p));
                if (ext > (size_t) BENDER_SLAB_USABLE || ext < (size_t) p->bump ||
                        0 != ext % bender_slab_classes[i] || p->class_index != i)
                    bender_young_fail(where, "cursor outside its page's slots", p);
            }
            bender_young_verify_cursor(p, where);
            pages += bender_young_verify_chain(ss, p, where, f->gc_owner, 1);
        }
    }
    for (BenderSlabPage *h = ss->young_orphans; NULL != h; h = h->next) {
        if (h->cursor) bender_young_fail(where, "orphan chain head is a cursor", h);
        pages += bender_young_verify_chain(ss, h, where, h->owner, 1);
    }
    if (pages != ss->young_pages) {
        fprintf(stderr, "young-verify(%s): %zu pages on chains, %zu counted\n", where, pages, ss->young_pages);
        abort();
    }
    size_t reserve = 0;
    for (BenderSlabPage *p = ss->young_reserve; NULL != p; p = p->next) {
        if (BENDER_PAGE_RESERVE != p->kind || 0 != p->bump)
            bender_young_fail(where, "reserve page is not empty", p);
        if (++reserve > ss->young_reserve_n + 1) bender_young_fail(where, "cycle in the reserve", p);
    }
    if (reserve != ss->young_reserve_n) bender_young_fail(where, "reserve count mismatch", NULL);
    /* No free-list slot lies on a young page. */
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        BenderGCObject *lists[3] = {ss->young_free[i], ss->strict_free[i], ss->old_free[i]};
        for (int l = 0; l < 3; l++) {
            for (BenderGCObject *s = lists[l]; NULL != s; s = s->data.next) {
                BenderSlabPage *p = bender_slab_page_for(s);
                if (NULL != p && BENDER_PAGE_LISTED != p->kind)
                    bender_young_fail(where, "free-list slot on a young page", p);
            }
        }
    }
}

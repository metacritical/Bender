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

/* AI-authored (G1/G2 nursery Step 1): the young sweep. A page with no marked
 * object is reset in O(1) (a page that owns separate array storage is walked
 * first, to free it). Any other page is promoted in place: its survivors are
 * filed on the owner's heap lists with their epoch stamp INTACT (the list
 * sweep that follows keeps and unstamps them like any listed survivor, and
 * would free them if they were unstamped here), and its dead slots go back to
 * the free lists. Objects never move. See gc_young.h and
 * docs/internals/gc-nursery-design.md section 6.4. */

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

/* Where the survivors of one chain are filed: the owner's three heap lists,
 * or the global ones for an orphan chain. */
typedef struct {
    BenderGCObject **heads[3];
} BenderYoungLists;

/* A minor that could not clear every weak entry (registry overflow) stops
 * releasing; promotion frees dead slots a weak entry could then alias, so
 * young pages are left untouched until a major (design section 6.6). */
static int bender_young_sweep_off(void) {
    return bender_vm.gc_minor_phase && !bender_vm.gc_minor_release;
}

static int bender_young_page_stamped(const BenderGCObject *obj) {
    return bender_gc_reachable(obj);
}

/* A page whose every object is dead and which owns no separate storage.
 * Slots are poisoned (ASan arena; 0xDB fill under BENDER_HEAP_VERIFY). */
static void bender_young_reset(BenderSlabState *ss, BenderSlabPage *p, size_t nslots) {
    if (bender_heap_verify_on()) {
        bender_young_verify_reset(p, (size_t) p->bump);
        memset(BENDER_SLAB_SLOTS(p), 0xDB, (size_t) p->bump);
    }
    BENDER_SLAB_POISON(BENDER_SLAB_SLOTS(p), BENDER_SLAB_USABLE);
    bender_vm.block_count -= nslots;
    p->bump = 0;
    p->visit = 0;
    p->marked = 0;
    ss->young_resets++;
}

/* One page: reset when exactly nothing on it is marked, else age or promote.
 * `exact` says every unstamped object here is certainly dead (a full trace
 * marked everything reachable); an inexact page (mixed, or another owner's
 * under a scoped sweep) files every slot and lets the list sweep apply its
 * usual owner filter. AI-authored (G1 Step 5.5, design 4.4): with
 * `aging_ok` (a generational minor's own chain) an exact page with
 * survivors first ages: it stays young and is never allocated into again,
 * its survivors keep YOUNG with their stamps zeroed, and its dead slots wait
 * for the next minor. A promoting exact page of a generational minor (an
 * aging page, or an orphan chain's) or of a major tenures its tenurable
 * survivors. Returns 1 when the page was reset, 2 when it aged (both still
 * young), 0 when it was promoted. */
#define BENDER_YOUNG_RESET 1
#define BENDER_YOUNG_AGED 2
static int bender_young_page(BenderSlabState *ss, BenderSlabPage *p, BenderYoungLists *lists,
                             int exact, int aging_ok) {
    size_t slot = bender_slab_classes[p->class_index];
    size_t extent = (size_t) p->bump;
    size_t nslots = extent / slot;
    uint32_t marked = (p->mark_cycle == bender_vm.gc_visit_cycle) ? p->marked : 0;
#ifdef BENDER_YOUNG_TEST_RESET_MARKED
    /* Mutant: reset a page whose mark count is nonzero. */
    marked = 0;
#endif
    if (0 == marked && exact) {
        if (p->visit) {
            for (size_t off = 0; off < extent; off += slot) {
                BenderGCObject *obj = (BenderGCObject *) ((char *) BENDER_SLAB_SLOTS(p) + off);
                bender_deinit_block(obj);
            }
        }
        bender_young_reset(ss, p, nslots);
        p->aging = 0;
        return BENDER_YOUNG_RESET;
    }
#ifndef BENDER_GEN_TEST_NO_AGING
    if (aging_ok && exact && !p->aging) {
        p->aging = 1;
        p->marked = 0;
        for (size_t off = 0; off < extent; off += slot) {
            BenderGCObject *obj = (BenderGCObject *) ((char *) BENDER_SLAB_SLOTS(p) + off);
            obj->flags &= ~BENDER_MEM_EPOCH_MASK;
        }
        return BENDER_YOUNG_AGED;
    }
#endif
    p->aging = 0;
    /* Promote in place. */
    p->kind = BENDER_PAGE_LISTED;
    p->owner_prev = NULL;
    p->visit = 0;
    p->live = (int32_t) nslots;
    p->marked = 0;
    int verify = bender_heap_verify_on();
    /* AI-authored (G1 Step 5.4, 5.5): a major, or a generational minor's
     * second look at a page, tenures the survivors. */
    int tenure = exact && (bender_gen_sweep_tenure || (bender_vm.gc_minor_phase && bender_vm.gc_gen_minor));
    for (size_t off = 0; off < extent; off += slot) {
        BenderGCObject *obj = (BenderGCObject *) ((char *) BENDER_SLAB_SLOTS(p) + off);
        if (bender_young_page_stamped(obj) || !exact) {
#ifndef BENDER_YOUNG_TEST_KEEP_YOUNG_BIT
            obj->flags &= ~BENDER_MEM_YOUNG;
#endif
#ifdef BENDER_YOUNG_TEST_ZERO_STAMPS
            /* Mutant: survivors enter the lists unstamped, so the list sweep
             * frees them. */
            obj->flags &= ~BENDER_MEM_EPOCH_MASK;
#endif
            if (tenure && bender_gc_tenurable(obj)) {
#ifndef BENDER_YOUNG_TEST_PROMOTE_UNLISTED
                bender_gen_tenure(obj, p);
#endif
#ifdef BENDER_YOUNG_TEST_KEEP_YOUNG_BIT
                obj->flags |= BENDER_MEM_YOUNG; /* mutant: the survivor stays young */
#endif
                continue;
            }
            int kind = (BENDER_MEMORY_STRING == (obj->flags & BENDER_MEM_TYPEBITS)) ? 1 : 0;
#ifndef BENDER_YOUNG_TEST_PROMOTE_UNLISTED
            obj->data.next = *lists->heads[kind];
            *lists->heads[kind] = obj;
#endif
        } else {
            /* Dead: free it like a listed dead slot. Array storage (the only
             * resource an eligible type owns) is freed here. */
            bender_vm.block_count--;
            bender_deinit_block(obj);
            /* AI-authored (G4): under BENDER_HEAP_VERIFY a dead slot is
             * filled like a reset page's, so a wrongly freed survivor reads
             * garbage whether or not a later birth reuses the hole (young
             * births no longer pop holes first). */
            if (verify) memset(obj, 0xDB, slot);
            obj->flags = BENDER_MEMORY_NONE;
            bender_gc_release_on(ss, obj, p);
        }
    }
    p->next = ss->pages[p->class_index];
    ss->pages[p->class_index] = p;
    ss->young_promoted++;
    ss->young_pages--;
    if (!BENDER_SLAB_IN_ARENA(ss, p)) ss->young_fallback_pages--; /* now an ordinary listed page */
    return 0;
}

/* Sweep one chain. `f` is the fiber whose cursor heads it (NULL for an orphan
 * chain, which has no cursor), `exact_owner` the owner whose pages a scoped
 * sweep may decide (0: a global sweep decides every page). Resets are
 * cursor-aware: a reset cursor page stays the cursor with an empty extent;
 * a promoted page leaves the chain; every other reset page goes to the
 * reserve. AI-authored (G1 Step 5.5): aged pages stay on the chain, relinked
 * in order below the kept cursor. When the cursor itself left, the first
 * aged page becomes the chain head and the cursor, with its top at the end
 * of its last whole slot, so the room test sends the next birth to a fresh
 * page and the chain stays enumerable from young_top. */
static void bender_young_chain(BenderSlabState *ss, BenderSlabPage *head, BenderFiber *f, int cls,
                               BenderYoungLists *lists, uint32_t exact_owner, int aging_ok) {
    BenderSlabPage *first = NULL, *last = NULL;
    for (BenderSlabPage *p = head; NULL != p;) {
        BenderSlabPage *older = p->owner_prev;
        int is_cursor = (p == head && NULL != f);
        int exact = (0 == exact_owner) || (!p->mixed && p->owner == exact_owner);
        int r = bender_young_page(ss, p, lists, exact, aging_ok && NULL != f);
        int kept = (BENDER_YOUNG_AGED == r) || (BENDER_YOUNG_RESET == r && is_cursor);
        if (BENDER_YOUNG_RESET == r && !is_cursor) bender_young_page_to_reserve(ss, p);
        if (!kept) {
            if (is_cursor) p->cursor = 0;
        } else {
            p->owner_prev = NULL;
            if (NULL == last) first = p;
            else last->owner_prev = p;
            last = p;
        }
        p = older;
    }
    if (NULL == f) return;
    if (NULL == first) {
        f->young_top[cls] = NULL;
        return;
    }
    first->cursor = 1;
    if (first->aging) {
        size_t slot = bender_slab_classes[cls];
        f->young_top[cls] = (char *) BENDER_SLAB_SLOTS(first) + (BENDER_SLAB_USABLE / slot) * slot;
    } else {
        f->young_top[cls] = (char *) BENDER_SLAB_SLOTS(first);
    }
}

static void bender_young_lists_of(BenderFiber *f, BenderYoungLists *l) {
    for (int k = 0; k < 3; k++) l->heads[k] = (BenderGCObject **) &f->heap_lists[k];
}

static void bender_young_lists_global(BenderYoungLists *l) {
    l->heads[0] = (BenderGCObject **) &bender_vm.blocks;
    l->heads[1] = (BenderGCObject **) &bender_vm.string_blocks;
    l->heads[2] = (BenderGCObject **) &bender_vm.weak_blocks;
}

static void bender_young_fiber_chains(BenderSlabState *ss, BenderFiber *f, uint32_t exact_owner) {
    BenderYoungLists lists;
    bender_young_lists_of(f, &lists);
    /* Step 2: the cursor pages' extents and counters first. */
    bender_young_sync(f);
    for (int cls = 0; cls < BENDER_SLAB_NCLASSES; cls++) {
        BenderSlabPage *head = bender_young_top_page(f->young_top[cls]);
        if (NULL == head) continue;
        bender_young_chain(ss, head, f, cls, &lists, exact_owner,
                           bender_vm.gc_minor_phase && bender_vm.gc_gen_minor);
    }
}

/* Fiber minor: the collecting fiber's own chains. Runs after the minor weak
 * pass and BEFORE the list sweep. */
BENDERGC_PRIVATE void bender_young_sweep_fiber(BenderFiber *f) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || !ss->young_on || bender_young_sweep_off()) return;
    bender_young_fiber_chains(ss, f, f->gc_owner);
}

static void bender_young_orphan_chains(BenderSlabState *ss) {
    BenderYoungLists lists;
    BenderSlabPage *h = ss->young_orphans;
    bender_young_lists_global(&lists);
    ss->young_orphans = NULL;
    ss->young_orphan_pages = 0;
    while (NULL != h) {
        BenderSlabPage *nexth = h->next;
        h->next = NULL;
        bender_young_chain(ss, h, NULL, h->class_index, &lists, 0, 0);
        h = nexth;
    }
}

/* Global minor: orphan chains only (a global minor sweeps only the global
 * lists; live fibers' pages wait for their own minors or a major). */
BENDERGC_PRIVATE void bender_young_sweep_orphans(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || !ss->young_on || bender_young_sweep_off()) return;
    bender_young_orphan_chains(ss);
}

/* Major: every census fiber's chains, then the orphans, BEFORE the globals
 * sweep (which can free dead fibers and hand their chains over). */
BENDERGC_PRIVATE void bender_young_sweep_major(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || !ss->young_on || bender_young_sweep_off()) return;
    for (size_t fi = 0; fi < ss->fibers_count; fi++)
        bender_young_fiber_chains(ss, ss->fibers[fi], 0);
    bender_young_orphan_chains(ss);
}

/* Teardown: free the separate storage of every array that owns it. The pages
 * themselves go with bender_slab_free_pages. Dead young objects are never
 * walked otherwise. */
static void bender_young_teardown_page(BenderSlabState *ss, BenderSlabPage *p, void *ctx) {
    size_t slot = bender_slab_classes[p->class_index];
    (void) ss; (void) ctx;
    if (!p->visit) return;
    for (size_t off = 0; off + slot <= (size_t) p->bump; off += slot)
        bender_deinit_block((BenderGCObject *) ((char *) BENDER_SLAB_SLOTS(p) + off));
    p->visit = 0;
}

BENDERGC_PRIVATE void bender_young_teardown(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || !ss->young_on) return;
    for (size_t fi = 0; fi < ss->fibers_count; fi++) {
        BenderFiber *f = ss->fibers[fi];
        bender_young_sync(f);
        for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
            BenderSlabPage *p = bender_young_top_page(f->young_top[i]);
            for (; NULL != p; p = p->owner_prev) bender_young_teardown_page(ss, p, NULL);
        }
    }
    for (BenderSlabPage *h = ss->young_orphans; NULL != h; h = h->next)
        for (BenderSlabPage *p = h; NULL != p; p = p->owner_prev) bender_young_teardown_page(ss, p, NULL);
}

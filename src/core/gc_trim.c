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


/* AI-authored module split: page trimming and the major reset. The trim mode
 * switch, the freelist purge on an unlinked page, the trim pass that hands
 * empty pages back, its accounting check, and the generational reset a full
 * sweep ends with. Moved verbatim from src/core/gc.c (behavior-preserving
 * refactor); see docs/internals/gc-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include <unistd.h>
#include "symcache.h"
#include "gc.h"
#include "gc_internal.h"
#include "proc.h"
#include "util.h"
#include "fiber.h"
#include "ev.h"
#include "vector.h"
#include "compile.h"
#include "arena.h"
#include "gc_minor_reclaim.h"
#include "gc_young.h"
#endif

/* G1b switch: BENDER_GC_ARENA_TRIM=0 never frees pages (counts are still
 * kept), =always frees every empty page and trims with no hot reserve at
 * every major (testing), anything else is the default (free empty pages,
 * keep a hot reserve). Only active when the arena is on. */
#define BENDER_TRIM_OFF 0
#define BENDER_TRIM_MAJOR 1
#define BENDER_TRIM_ALWAYS 2
BENDERGC_PRIVATE int bender_gc_arena_trim_mode(void) {
    static int mode = -1;
    if (mode < 0) {
        const char *e = getenv("BENDER_GC_ARENA_TRIM");
        if (NULL != e && 0 == strcmp(e, "0")) mode = BENDER_TRIM_OFF;
        else if (NULL != e && 0 == strcmp(e, "always")) mode = BENDER_TRIM_ALWAYS;
        else mode = BENDER_TRIM_MAJOR;
    }
    return mode;
}

/* Drop every slot on a just-unlinked page (magic 0) from one freelist. The
 * header read is safe: the slot's page is in the arena and committed. */
BENDERGC_PRIVATE void bender_slab_purge_list(BenderSlabState *ss, BenderGCObject **pp) {
    while (NULL != *pp) {
        BenderGCObject *s = *pp;
        if (BENDER_SLAB_IN_ARENA(ss, s) &&
                ((BenderSlabPage *) ((uintptr_t) s & BENDER_SLAB_PAGE_MASK))->magic
                != BENDER_SLAB_MAGIC) {
            *pp = s->data.next;
        } else {
            pp = &s->data.next;
        }
    }
}

/* G1b trim pass (plan §3.3), at the end of a major: the quarantine has been
 * drained and old_free merged, so `live` is exact and every free slot is on
 * young_free or strict_free.
 *  1. unlink empty, non-cursor arena pages and clear their magic;
 *  2. purge the freelists of slots on those pages -- before any page is
 *     handed back, or the next pop would land on a recycled/trimmed page;
 *  3. hand the pages back to the arena (lowest address is reused first);
 *  4. return whole units beyond a hot reserve of max(64, listed/8) free
 *     pages to the OS, highest address first.
 * AI-authored: minor collections run steps 1-3 only (os_return 0) on the
 * pages their immediate releases emptied (gc_minor_reclaim.c); returns the
 * number of pages left listed. */
BENDERGC_PRIVATE size_t bender_slab_trim_pages_ex(BenderSlabState *ss, int os_return) {
    int mode = bender_gc_arena_trim_mode();
    BenderSlabPage *dead = NULL;
    size_t listed = 0, freed = 0;
    if (!ss->arena_on || BENDER_TRIM_OFF == mode) return 0;
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        BenderSlabPage **prev = &ss->pages[i];
        while (NULL != *prev) {
            BenderSlabPage *p = *prev;
            if (0 == p->live && !p->cursor && BENDER_SLAB_IN_ARENA(ss, p)) {
                *prev = p->next;
                p->magic = 0;
                p->next = dead;
                dead = p;
                freed++;
            } else {
                prev = &p->next;
                listed++;
            }
        }
    }
    if (freed > 0) {
        for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
            bender_slab_purge_list(ss, &ss->young_free[i]);
            bender_slab_purge_list(ss, &ss->strict_free[i]);
            bender_slab_purge_list(ss, &ss->old_free[i]);
        }
        while (NULL != dead) {
            BenderSlabPage *next = dead->next;
            BENDER_SLAB_POISON(BENDER_SLAB_SLOTS(dead), BENDER_SLAB_USABLE);
            /* On bitmap OOM the page just stays out of use (magic 0). */
            BENDER_NP_REMOVE(ss, dead); (void) bender_arena_page_put(&ss->arena, dead);
            dead = next;
        }
    }
    if (!os_return) return listed;
    size_t hot;
    if (BENDER_TRIM_ALWAYS == mode) {
        hot = 0;
    } else {
        const char *e = getenv("BENDER_GC_ARENA_HOT");
        hot = (NULL != e && '\0' != e[0]) ? (size_t) strtoull(e, NULL, 10)
              : ((listed / 8 > 64) ? listed / 8 : 64);
    }
    bender_arena_trim(&ss->arena, hot);
    return listed;
}

BENDERGC_PRIVATE void bender_slab_trim_pages(BenderSlabState *ss) {
    bender_gc_minor_pages_reset(bender_slab_trim_pages_ex(ss, 1));
}

/* G1b (BENDER_HEAP_VERIFY): after the trim pass, no freelist slot, cursor or
 * listed page lies on a handed-back page. */
BENDERGC_PRIVATE void bender_slab_trim_verify(BenderSlabState *ss) {
    if (!ss->arena_on) return;
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        BenderGCObject *lists[3] = {ss->young_free[i], ss->strict_free[i], ss->old_free[i]};
        BenderSlabPage *curs[2] = {ss->cur[i], ss->shy_cur[i]};
        for (BenderSlabPage *p = ss->pages[i]; NULL != p; p = p->next) {
            if (BENDER_SLAB_IN_ARENA(ss, p) && bender_arena_page_is_free(&ss->arena, p)) {
                fprintf(stderr, "slab-trim: listed page %p is free\n", (void *) p);
                abort();
            }
        }
        for (int l = 0; l < 3; l++) {
            for (BenderGCObject *s = lists[l]; NULL != s; s = s->data.next) {
                if (BENDER_SLAB_IN_ARENA(ss, s) &&
                        (bender_arena_page_is_free(&ss->arena, s) ||
                         NULL == bender_slab_page_for(s))) {
                    fprintf(stderr, "slab-trim: freelist slot %p on a free page\n", (void *) s);
                    abort();
                }
            }
        }
        for (int c = 0; c < 2; c++) {
            if (NULL != curs[c] && BENDER_SLAB_IN_ARENA(ss, curs[c]) &&
                    bender_arena_page_is_free(&ss->arena, curs[c])) {
                fprintf(stderr, "slab-trim: cursor %p on a free page\n", (void *) curs[c]);
                abort();
            }
        }
    }
    for (size_t fi = 0; fi < ss->fibers_count; fi++) {
        for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
            BenderSlabPage *cps[2] = {ss->fibers[fi]->nursery_cur_listed[i],
                                      bender_young_top_page(ss->fibers[fi]->young_top[i])};
            for (int c = 0; c < 2; c++) {
                BenderSlabPage *p = cps[c];
                if (NULL != p && BENDER_SLAB_IN_ARENA(ss, p) &&
                        bender_arena_page_is_free(&ss->arena, p)) {
                    fprintf(stderr, "slab-trim: fiber cursor %p on a free page\n", (void *) p);
                    abort();
                }
            }
        }
    }
}

/* Reset generational state after a full sweep: all pages back to young
 * (conservative restart -- the next minors re-segregate), dirty flags
 * clear, freelists merged, nursery counter restarted. O(pages). */
BENDERGC_PRIVATE void bender_slab_major_reset(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        for (BenderSlabPage *p = ss->pages[i]; NULL != p; p = p->next) {
            p->age = 0;
            p->dirty = 0;
        }
    }
    /* No page is old now (see bender_gc_minor_skip). */
    bender_vm.gc_old_clean = 0;
    if (bender_heap_verify_on()) bender_slab_live_verify("major");
    bender_slab_merge_free();
    bender_slab_trim_pages(ss);
    if (bender_heap_verify_on()) {
        bender_slab_trim_verify(ss);
        bender_stack_pool_verify(ss, "post-trim");
    }
    bender_vm.gc_young_bytes = 0;
    /* P3.1 cross-fiber epoch: a major saw every edge, so the set
     * restarts empty (stale entries would pin dead containers as
     * roots forever; stuck clears too — capacity is per-epoch now).
     * Behavior-neutral today (marking is complete without xfb; the
     * census carries fiber minors). Load-bearing later: a per-proc
     * collection younger than the last major sees complete edges. */
    ss->xfb_count = 0;
    ss->xfb_stuck = 0;
    /* Buckets reset with the main set -- a major saw every edge, so
     * both restart empty (see bender_xfb_buckets_free's comment). */
    bender_xfb_buckets_free(ss);
}

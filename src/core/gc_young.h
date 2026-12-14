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

/* AI-authored (G1/G2 nursery Step 1, docs/internals/gc-nursery-design.md,
 * revision 2): private interface of the young-page modules
 * (gc_young_pages.c, gc_young_sweep.c, gc_young_verify.c).
 *
 * A young page is an ordinary slab page (same magic, class table and
 * bender_slab_page_for) whose objects are born UNLISTED: on no heap list, with
 * BENDER_MEM_YOUNG set in the header and data.next NULL. They are
 * bump-allocated only, one fiber and one class per page. At a collection a
 * page with no marked object is reset in O(1); otherwise it is promoted in
 * place: survivors are filed on the owner's heap lists with their epoch stamp
 * intact, dead slots go back to the free lists. Objects never move.
 *
 * The chain of a fiber's young pages starts at the page of its one-word
 * cursor young_top[cls] (Step 2, bender_young_top_page) and runs through
 * BenderSlabPage.owner_prev. The cursor page's `bump` is written back only
 * by bender_young_sync, which every sweep of a fiber's chains, cursor change
 * and hand-over calls first; read-only walks take the cursor page's live
 * extent from young_top. Pages handed over by a dead fiber
 * hang on ss->young_orphans (linked through `next`); reset pages wait on
 * ss->young_reserve (also through `next`).
 *
 * Listed after gc_internal.h in the amalgamation headers; the code is in the
 * young modules at the very end of the amalgamation source list. */
#ifndef BENDER_GC_YOUNG_H
#define BENDER_GC_YOUNG_H

#ifndef BENDER_AMALG
#include "gc_internal.h"
#endif

/* BenderSlabPage.kind */
#define BENDER_PAGE_LISTED 0
#define BENDER_PAGE_YOUNG 1
#define BENDER_PAGE_RESERVE 2

/* Fixed reserve of reset pages (512 KiB). Excess arena pages go back to the
 * arena. */
#define BENDER_YOUNG_RESERVE_MAX 128

/* AI-authored (G4): 1 = a young-eligible birth of a plain fiber's own route
 * bumps its young page before it pops a free-list hole, as long as that
 * costs no fresh memory: while the cursor page has room, or a reset page
 * waits on the reserve. Only when a fresh arena page would be claimed do the
 * holes go first, so the peak footprint stays that of holes-first (design
 * rev 2, Step 2, owner answer to Q6, bounded by the RSS gate). 0 restores
 * Step 1's holes-first order, for differential testing. */
#ifndef BENDER_GC_YOUNG_BUMP_FIRST
#define BENDER_GC_YOUNG_BUMP_FIRST 1
#endif

/* Types that may be born young in Step 1: no resource, no finalizer, not
 * interned, not weak. The mask is indexed by BenderMemoryType. */
#define BENDER_YOUNG_TYPE_MASK \
    ((1u << BENDER_MEMORY_ARRAY) | (1u << BENDER_MEMORY_TUPLE) | \
     (1u << BENDER_MEMORY_STRUCT) | (1u << BENDER_MEMORY_STRING) | \
     (1u << BENDER_MEMORY_FUNCTION) | (1u << BENDER_MEMORY_RECORD))

static inline int bender_young_type_ok(int type) {
    return type < 32 && ((BENDER_YOUNG_TYPE_MASK >> type) & 1u);
}

/* A plain fiber: not a proc, not strict. Its young-eligible own-route
 * births bump young_top; every other own-route birth, of any fiber, bumps
 * the listed cursor page nursery_cur_listed. */
static inline int bender_young_fiber_plain(BenderSlabState *ss, BenderFiber *f) {
#if BENDER_GC_YOUNG
    return ss->young_on && NULL == f->proc && !f->heap_strict;
#else
    (void) ss; (void) f;
    return 0;
#endif
}

/* Step 2: the young cursor page of a one-word cursor, or NULL. */
static inline BenderSlabPage *bender_young_top_page(const char *top) {
    return NULL == top ? NULL
        : (BenderSlabPage *) (((uintptr_t) top - 1u) & BENDER_SLAB_PAGE_MASK);
}

/* The cursor `top` has room for one more `slot`-byte object (the room test of
 * bender_native_young_bump). */
static inline int bender_young_top_room(const char *top, size_t slot) {
    return ((((uintptr_t) top - 1u) & (uintptr_t) (BENDER_SLAB_PAGE_SIZE - 1)) + slot)
        <= (uintptr_t) (BENDER_SLAB_PAGE_SIZE - 1);
}

/* G4: the young route bumps without consulting the free list. `top` is the
 * fiber's young cursor (young_top[cls]). */
static inline int bender_young_bump_now(BenderSlabState *ss, const char *top, int cls) {
#if BENDER_GC_YOUNG && BENDER_GC_YOUNG_BUMP_FIRST
    if (bender_young_top_room(top, bender_slab_classes[cls])) return 1;
    return NULL != ss->young_reserve || NULL == ss->young_free[cls];
#else
    (void) ss; (void) top; (void) cls;
    return 0;
#endif
}

/* Mark a young array's page as owning separate storage (spilled or born with
 * it), so the sweep visits it instead of resetting it blindly. No-op for a
 * listed array. Called from array.c where the storage is attached. */
static inline void bender_young_note_storage(void *obj) {
#if BENDER_GC_YOUNG
    BenderGCObject *h = (BenderGCObject *) obj;
    if (h->flags & BENDER_MEM_YOUNG)
        ((BenderSlabPage *) ((uintptr_t) h & BENDER_SLAB_PAGE_MASK))->visit = 1;
#else
    (void) obj;
#endif
}

/* gc_young_pages.c */
BENDERGC_PRIVATE void bender_young_init(BenderSlabState *ss);
BENDERGC_PRIVATE void bender_young_sync(BenderFiber *f);
BENDERGC_PRIVATE void *bender_young_bump(BenderSlabState *ss, BenderFiber *req, int cls,
                                         BenderSlabPage **page_out);
BENDERGC_PRIVATE void bender_young_handover(BenderFiber *f);
BENDERGC_PRIVATE void bender_young_page_to_reserve(BenderSlabState *ss, BenderSlabPage *p);
BENDERGC_PRIVATE void bender_young_free_all(BenderSlabState *ss);
BENDERGC_PRIVATE void bender_young_clear_stamps(void);
BENDERGC_PRIVATE size_t bender_young_total(void);
BENDERGC_PRIVATE void bender_young_each(void (*fn)(BenderGCObject *, BenderSlabPage *, void *), void *ctx);

/* gc_young_sweep.c */
BENDERGC_PRIVATE void bender_young_sweep_fiber(BenderFiber *f);
BENDERGC_PRIVATE void bender_young_sweep_orphans(void);
BENDERGC_PRIVATE void bender_young_sweep_major(void);
BENDERGC_PRIVATE void bender_young_teardown(void);

/* AI-authored (G1 follow-up): a listed bump (a proc or strict fiber's own
 * cursor, a plain fiber's listed cursor) must never land on a young page,
 * whose objects are unlisted. Compiled in only with BENDER_GC_ALLOC_VERIFY
 * (the allocator fixtures build with it) and active only under
 * BENDER_HEAP_VERIFY or BENDER_GC_VERIFY; nothing otherwise. */
#ifdef BENDER_GC_ALLOC_VERIFY
BENDERGC_PRIVATE void bender_young_verify_listed_bump(BenderFiber *f, BenderSlabPage *p);
#define BENDER_YOUNG_VERIFY_LISTED_BUMP(f, p) bender_young_verify_listed_bump((f), (p))
#else
#define BENDER_YOUNG_VERIFY_LISTED_BUMP(f, p) ((void) 0)
#endif

/* gc_young_verify.c */
BENDERGC_PRIVATE void bender_young_verify(const char *where);
BENDERGC_PRIVATE void bender_young_verify_reset(BenderSlabPage *p, size_t extent);
BENDERGC_PRIVATE void bender_young_verify_cursor(BenderSlabPage *p, const char *where);
BENDERGC_PRIVATE void bender_young_proc_candidates(uint32_t owner, BenderGCObject **cands, size_t *n,
                                                   size_t max);

#endif

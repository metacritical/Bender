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


/* AI-authored module split: allocation and freeing. The slab slot allocator
 * with its bump, shy and recycled routes, the whole-object free that returns a
 * slot to the matching list, a dying fiber's nursery cursors, every-slab-page
 * teardown, and the major merge of the old lists. Moved verbatim from
 * src/core/gc.c (behavior-preserving refactor); see
 * docs/internals/gc-module-map.md. */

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
#endif

/* C2 (AI-authored): on success *page_out is the slot's page -- the page the
 * free-list pop already looked up, or the bump cursor -- which is exactly
 * what bender_slab_page_for(slot) returns, so bender_gcalloc reads its
 * isolated bit without a second lookup. Untouched when NULL is returned. */
#if BENDER_NURSERY_PAGES
int bender_np_routing(void) {
    return bender_slab_state()->nursery_pages_on;
}
void *bender_slab_alloc_typed(int class_index, void *page_output, int type) {
    BenderSlabPage **page_out = page_output;
#else
/* AI-authored (nursery Step 1): the birth type selects a young page for the
 * eligible types of a plain fiber (gc_young.h). */
BENDERGC_PRIVATE void *bender_slab_alloc_typed(int class_index, BenderSlabPage **page_out, int type) {
#endif
    BenderSlabState *ss = bender_slab_state();
    size_t slot = bender_slab_classes[class_index];
    (void) type;
    /* Step 1.2 requester: the running fiber (possibly NULL on host)
     * pays nursery bytes and owns bump pages; recycled slots keep
     * their page and mark it mixed on cross-owner reuse. P3.5c: a
     * spawn-construction override redirects attribution to the child
     * being built (owner id, strict bit, nursery, filing). */
    BenderFiber *req = (NULL != bender_vm.gc_alloc_ctx)
        ? bender_vm.gc_alloc_ctx : bender_vm.fiber;
    uint32_t reqid = (NULL != req) ? req->gc_owner : 0;
    /* P3.3b: freelists segregate by strictness (see release). The
     * pop logic below is unchanged (young/old skip + mixed-marking
     * still apply within each list). */
    int req_strict = (NULL != req && req->heap_strict);
    BenderGCObject **freep = req_strict ?
        &ss->strict_free[class_index] : &ss->young_free[class_index];
#if BENDER_NURSERY_PAGES
    int np_private = bender_np_routing() && req && reqid && !req_strict &&
        !bender_vm.gc_alloc_ctx && req->gc_total_bytes >= BENDER_SLAB_PAGE_SIZE;
#ifdef BENDER_NP_TEST_NO_ROUTE
    np_private = 0;
#endif
    int np_eligible = np_private && (type == BENDER_MEMORY_TUPLE ||
        type == BENDER_MEMORY_STRUCT || type == BENDER_MEMORY_STRING);
#endif
#if BENDER_GC_YOUNG && BENDER_GC_YOUNG_BUMP_FIRST
    /* AI-authored (G4, nursery design rev 2 Step 2, owner answer to Q6): a
     * young-eligible birth on a plain fiber's own route bumps its young
     * cursor before popping a hole while that claims no fresh arena page
     * (bender_young_bump_now). The route test is exactly the bump path's
     * young branch below: req is the running fiber (no construction
     * override), not shy, plain, and the type is eligible. */
    if (NULL != req && NULL == bender_vm.gc_alloc_ctx &&
            req->gc_total_bytes >= (size_t) BENDER_SLAB_PAGE_SIZE &&
            bender_young_fiber_plain(ss, req) && bender_young_type_ok(type) &&
            bender_young_bump_now(ss, req->nursery_cur[class_index], class_index))
        return bender_young_bump(ss, req, class_index, page_out);
#endif
    /* Pop a young slot, skipping (to the old list) any slot whose page
     * has aged out since the slot was freed. Self-correcting: every pop
     * either uses or re-files the head, so it always terminates. */
    for (;;) {
        BenderGCObject *slot_obj = *freep;
        if (NULL == slot_obj) break;
#if BENDER_NURSERY_PAGES
        /* Only dedicated nursery births need owner-pure pages. Ordinary
         * objects retain freelist reuse, including foreign strict slots. */
        if (np_eligible) break;
#endif
        *freep = slot_obj->data.next;
        BenderSlabPage *page = bender_slab_page_for(slot_obj);
#if BENDER_NURSERY_PAGES
        /* Only tracked pages are dedicated nursery storage. An owner record
         * does not make its ordinary alternate (or strict) pages dedicated. */
        if (bender_np_routing() && page && bender_np_lookup(&ss->nursery_pages, page)) {
            slot_obj->data.next = ss->old_free[class_index];
            ss->old_free[class_index] = slot_obj;
            continue;
        }
#endif
        /* AI-authored fix: strict_free is one list shared by every strict
         * fiber, but a strict fiber may reuse only its OWN pure-strict slots.
         * Taking another strict owner's slot marks the page mixed (below),
         * which strips BENDER_MEM_ISOLATED from the new object in
         * bender_gcalloc, so the fiber's own container reads as shared and its
         * next fresh-page value trips the export rule in bender_gc_barrier
         * (a spurious "escaping to a shared container" panic once the foreign
         * slots run out mid-structure). Such a slot is surrendered to
         * young_free, where release would have filed a non-pure slot. A
         * non-strict pop from there rightly gives its NEW object no bit, but
         * it also marks the page mixed, and that page may be a LIVE strict
         * owner's nursery cursor; the bump-path guard below makes that owner
         * abandon a mixed cursor, so its later objects keep the bit (objects
         * already on the page keep theirs). Each slot moves at most once, so
         * the pop stays amortized O(1). */
        if (req_strict && NULL != page && page->age < BENDER_SLAB_OLD_AGE &&
                (page->owner != reqid || page->mixed || !page->isolated)) {
            slot_obj->data.next = (BenderGCObject *) ss->young_free[class_index];
            ss->young_free[class_index] = slot_obj;
            continue;
        }
        if (NULL != page && page->age < BENDER_SLAB_OLD_AGE) {
            if (0 != page->owner && page->owner != reqid) {
                /* AI-authored safety net: tracked pages normally cannot pop. */
                BENDER_NP_LIST_PAGE(ss, page); BENDER_NP_REMOVE_TEARDOWN(ss, page);
                page->mixed = 1;
            }
            page->live++;
            if (NULL != req) {
                req->gc_nursery_bytes += slot;
                req->gc_total_bytes += slot;
            }
            if (bender_vm.trace_strict && NULL != req &&
                    req->heap_strict) {
                bender_eprintf("[slab-pop-strict] req_owner=%d "
                        "class=%d page(owner=%d mixed=%d isolated=%d)\n",
                        (int) reqid, class_index, (int) page->owner,
                        page->mixed, page->isolated);
            }
            /* TEMPORARY 2b-iii bisect: zero recycled slots to test for
             * uninitialized-field reads. */
            BENDER_SLAB_UNPOISON(slot_obj, slot);
            memset(slot_obj, 0, slot);
            *page_out = page;
            return slot_obj;
        }
        slot_obj->data.next = (BenderGCObject *) ss->old_free[class_index];
        ss->old_free[class_index] = slot_obj;
    }
    /* Bump path.
     *
     * Historically every fiber drew from its OWN cur page so young pages
     * stayed pure-owned, which keeps a scoped sweep exact.

     * That costs a full page per fiber even when the fiber allocates one
     * small object: measured 2.20 pages/proc for a 5000-proc burst, with
     * class c1 (64 B, 64 slots/page) and c5 (256 B, 16 slots/page) each
     * claiming ~0.92 pages per proc -- i.e. pages ~1/64 full.
     *
     * A SHORT-LIVED allocation context (a proc being constructed, which is
     * exactly gc_alloc_ctx) does not need purity: it allocates a couple of
     * small objects and then either runs or dies. Route those through the
     * SHARED cur so a page is filled by many constructing procs; a page that
     * receives more than one owner is marked `mixed` on reuse, and mixed pages
     * read as owner 0 everywhere, which is sound because owner 0 means
     * "shared": they float until a global collection instead of a scoped one.
     * Steady-state fibers (allocating during real execution) keep their own
     * cur page exactly as before. */
    /* STRICT (spawn-isolated) construction must keep its private cursor: the
     * export/escape rule depends on the child's stores landing on pages only
     * it owns, and sharing them makes an intra-heap store look like a
     * cross-heap escape (measured: suite-proc's P3.3 export tests fail). So
     * the shared cursor applies ONLY to ordinary construction. */
    int constructing = (NULL != req && req == bender_vm.gc_alloc_ctx &&
                        !req->heap_strict);
    /* HYBRID CURSOR. The construction case above fixed proc BIRTH, but a proc
     * that then runs, allocates a little and parks forever went back to a
     * private page and held it: measured 1.45 private 4 KiB pages per live
     * proc, 93% of all page claims private, against ~378 bytes of real data
     * per proc -- 93.6% of per-process memory was empty space inside private
     * pages, and 84% of the 7,078 B marginal cost per live proc.
     *
     * So the gate is not "is this fiber being constructed" but "has this
     * fiber earned a page". A fiber that has not yet allocated one page's
     * worth cannot fill a private page, so it draws from the SHARED cursor
     * and many such procs pack into one page. Once it has allocated
     * BENDER_SLAB_PAGE_SIZE in total it is a genuine allocator, and purity
     * starts paying for itself, so it is promoted to its own cursor
     * permanently (gc_total_bytes never decreases).
     *
     * Soundness is the same argument the construction case already relies on:
     * a scoped sweep walks the ALLOCATING fiber's own heap_lists[], with the
     * page-owner check as a secondary filter, so a block on a shared page
     * simply reads owner 0 and is spared -- it floats to a global collection
     * instead of a scoped one. Nothing can be freed early; the cost is
     * deferred reclamation, which is why the spawn curve is an acceptance
     * gate alongside bytes-per-proc.
     *
     * STRICT (spawn-isolated) fibers are excluded unconditionally: the P3.3
     * export rule needs the child's stores on pages only it owns, and sharing
     * makes an intra-heap store look like a cross-heap escape (measured:
     * suite-proc's export tests fail). */
    int page_shy = (NULL != req && !req->heap_strict &&
                    req->gc_total_bytes < (size_t) BENDER_SLAB_PAGE_SIZE);
    BenderSlabPage **curp;
    int shared_page;
    if (NULL != req && !constructing && page_shy) {
        curp = &ss->shy_cur[class_index];
        shared_page = 1;
    } else if (NULL != req && !constructing) {
#if BENDER_GC_YOUNG
        /* AI-authored (nursery Step 1): a plain fiber's own route. A
         * young-eligible birth bumps its young cursor (the free-list holes
         * above came first); any other type keeps a listed own cursor. */
        if (bender_young_fiber_plain(ss, req)) {
            if (bender_young_type_ok(type))
                return bender_young_bump(ss, req, class_index, page_out);
            curp = &req->nursery_cur_listed[class_index];
        } else
#endif
        curp = &req->nursery_cur[class_index];
        shared_page = 0;
    } else {
        curp = &ss->cur[class_index];
        shared_page = 0;
    }
#if BENDER_NURSERY_PAGES
    BenderNurseryOwner *np_owner = np_private ?
        bender_np_owner(&ss->nursery_pages, reqid) : NULL;
    BenderSlabPage *np_previous = NULL;
    BenderSlabPage *np_alternate = NULL;
    int np_using_alternate = 0;
    if (np_private) {
        /* A mixed exit detaches current[] but leaves the fiber's listed
         * cursor pinned. If an alternate already owns the other pin, drop
         * this detached cursor rather than overwrite the alternate. */
        if (np_owner && !np_owner->current[class_index] &&
                np_owner->alternate[class_index] && *curp) {
            if (*curp != np_owner->alternate[class_index]) (*curp)->cursor = 0;
            *curp = NULL;
        }
        if (np_eligible) {
            if (!np_owner || !np_owner->current[class_index]) {
                np_previous = *curp;
                *curp = NULL; /* Existing listed cursor becomes the alternate. */
            }
        } else if (np_owner) {
            if (!np_owner->current[class_index] && *curp) {
                np_owner->alternate[class_index] = *curp;
                *curp = NULL;
            }
            np_alternate = np_owner->alternate[class_index];
            curp = &np_alternate;
            np_using_alternate = 1;
        }
    }
#endif
    BenderSlabPage *page = *curp;
    /* AI-authored: a strict fiber abandons a cursor page that became mixed (a
     * non-strict pop of one of its slots re-filed to young_free above, or
     * merged there from old_free at a major): bumping on it would birth its
     * objects without BENDER_MEM_ISOLATED (bender_gcalloc reads mixed as
     * shared) and trip the export rule on its next store of a fresh value. */
    if (NULL == page || page->age >= BENDER_SLAB_OLD_AGE ||
            (size_t) page->bump + slot > (size_t) BENDER_SLAB_USABLE ||
#if BENDER_NURSERY_PAGES
            (np_eligible && (page->mixed || page->owner != reqid)) ||
#endif
            (NULL != req && req->heap_strict && page->mixed)) {
#if BENDER_NURSERY_PAGES
        int np_reused = 0;
#ifndef BENDER_NP_TEST_NO_REUSE
        if (np_eligible) {
            page = bender_np_take_empty(&ss->nursery_pages, np_owner, class_index);
            if (page) {
                if (page->live || page->cursor || page->owner != reqid) abort();
                page->bump = 0; page->age = 0; page->dirty = 0; bender_np_extent_reset(&ss->nursery_pages, page);
                page->mixed = 0; page->isolated = 0;
                np_reused = 1;
                goto np_page_ready;
            }
        }
#endif
#endif
        page = bender_slab_page_alloc(ss);
        if (NULL == page) {
#if BENDER_NURSERY_PAGES
            if (np_previous) *curp = np_previous;
#endif
            return NULL;
        }
        BENDER_SLAB_UNPOISON(page, BENDER_SLAB_PAGE_SIZE);
        page->next = ss->pages[class_index];
        page->magic = BENDER_SLAB_MAGIC;
        page->class_index = (int32_t) class_index;
        page->age = 0;
        page->dirty = 0;
        page->bump = 0;
        page->live = 0;
        page->cursor = 0;
        /* AI-authored (Step 1a): reserved young-page fields start clear. */
        page->kind = 0; page->visit = 0; page->owner_prev = NULL;
        page->marked = 0; page->mark_cycle = 0; page->recount = 0;
        /* Step 1: claiming fiber's owner id (0 when host-allocated).
         * A HYBRID page (shy_cur) is multi-owner by construction, so it is
         * stamped shared rather than with whichever fiber claimed it first:
         *  - a scoped sweep then spares every block on it uniformly, instead
         *    of treating the first claimer's blocks as its own while sparing
         *    later claimers' blocks on the same page;
         *  - bender_gc_barrier skips when either side reads shared, so a
         *    same-fiber store stays silent even when the fiber's objects
         *    straddle a shared page and its own page. Without this the
         *    append-only remembered set fills with spurious cross-owner edges
         *    (caught by suite-process-heaps:139, "same-fiber silent").
         * Construction pages (cur) and private pages keep the existing
         * stamping, so the spawn-construction ownership that A3 of
         * test/c/test-gc-proc-minor-no-candidates.c pins is untouched. */
        page->owner = shared_page ? 0 : reqid;
        page->mixed = shared_page ? 1 : 0;
        /* P3.3: claiming fiber's strict flag rides with the owner. */
        page->isolated = (NULL != req && req->heap_strict) ? 1 : 0;
        /* Arena pages are found by address; only fallback pages need a
         * directory entry. */
        if (!BENDER_SLAB_IN_ARENA(ss, page) && !bender_slab_dir_insert(page)) {
            bender_slab_page_free(ss, page);
#if BENDER_NURSERY_PAGES
            if (np_previous) *curp = np_previous;
#endif
            return NULL;
        }
        if (BENDER_SLAB_IN_ARENA(ss, page))
            BENDER_SLAB_POISON(BENDER_SLAB_SLOTS(page), BENDER_SLAB_USABLE);
        ss->pages[class_index] = page;
        /* G1b: the replaced cursor page becomes freeable; the new one is
         * pinned until it is replaced or its fiber dies. */
#if BENDER_NURSERY_PAGES
np_page_ready:
        if (np_eligible) {
            if (*curp) {
#ifndef BENDER_NP_TEST_NO_SEAL
                bender_np_transition(&ss->nursery_pages, *curp, BENDER_NP_SEALED);
#endif
                (*curp)->cursor = 0;
                if (!(*curp)->live)
                    bender_np_empty(&ss->nursery_pages, *curp, class_index);
            }
            if (!np_reused) bender_np_create(&ss->nursery_pages, page, reqid,
                             np_owner ? np_owner->head : NULL);
            np_owner = bender_np_owner(&ss->nursery_pages, reqid);
            np_owner->current[class_index] = page;
            if (np_previous) {
                if (!np_previous->mixed && np_previous->owner == reqid)
                    np_owner->alternate[class_index] = np_previous;
                else np_previous->cursor = 0;
            }
        } else
#endif
        if (NULL != *curp) (*curp)->cursor = 0;
        page->cursor = 1;
        *curp = page;
#if BENDER_NURSERY_PAGES
        if (np_using_alternate) {
            np_owner->alternate[class_index] = page;
#ifdef BENDER_NP_TEST_UNPIN_ALTERNATE
            page->cursor = 0;
#endif
        }
#endif
    }
    BENDER_YOUNG_VERIFY_LISTED_BUMP(req, page); /* verify builds only */
    void *out = (char *) BENDER_SLAB_SLOTS(page) + page->bump;
    BENDER_SLAB_UNPOISON(out, slot);
    BENDER_NP_EXTENT_ALLOC(ss, page, (size_t)page->bump, slot); page->bump += (int32_t) slot;
    page->live++;
    if (NULL != req) {
        req->gc_nursery_bytes += slot;
        req->gc_total_bytes += slot;
    }
    /* P3.5c: strict-owned young is managed per-proc (nursery pressure
     * routes to per-proc collections; deaths float bounded by majors).
     * Counting it toward the global young threshold would fire
     * O(world) global minors on proc churn (the spawn scaler).
     * Spawn-construction attribution (override, never the running
     * fiber) is likewise per-proc managed. Shared/host bump still
     * counts. */
    if (NULL == req || (req == bender_vm.fiber && NULL == req->proc)) {
        /* Phase 1.1: every proc fiber's churn is per-fiber-scoped
         * (maybe_collect routes its nursery pressure to
         * collect_fiber_minor, which sweeps only its own lists);
         * counting it toward the global young threshold fires
         * O(world) global minors on proc churn — the spawn-scaler
         * grind (300k-string churn ran 90s; every global minor
         * sweeps every list). Strict procs were already excluded
         * (P3.5c); non-strict proc fibers join them. Shared/host and
         * plain-fiber bump still counts. */
        bender_vm.gc_young_bytes += slot;
    }
    *page_out = page;
    return out;
}

BENDERGC_PRIVATE void *bender_slab_alloc(int class_index, BenderSlabPage **page_out) {
    return bender_slab_alloc_typed(class_index, page_out, BENDER_MEMORY_FIBER);
}

/* The one filing rule for a released whole GC object (AI-authored split, e1
 * in docs/internals/gc-sweep-drain-design.md). `page` must be
 * bender_slab_page_for(mem) and `ss` the VM's slab state: a slab slot goes
 * back to the free list matching its page's current age and strictness,
 * and a large-path object (page NULL) is plain freed. The sweep and the
 * quarantine drain call it with a page they reused from the previous
 * object; every other caller goes through bender_gc_release below. */
BENDERGC_PRIVATE void bender_gc_release_on(BenderSlabState *ss, BenderGCObject *mem,
                                           BenderSlabPage *page) { BN_RETURN();
    if (NULL != page) {
        int cls = page->class_index;
        BENDER_NP_EXTENT_RELEASE(ss, page, mem); page->live--;
#if BENDER_NURSERY_PAGES
        /* Dedicated pages are bump-only. Never leave free-list links into a
         * page that can be reset, even if the runtime switch later changes. */
        if (bender_np_lookup(&ss->nursery_pages, page)) {
            if (!page->live) bender_np_empty(&ss->nursery_pages, page, cls);
            BENDER_SLAB_POISON((char *) mem + sizeof(BenderGCObject),
                               bender_slab_classes[cls] - sizeof(BenderGCObject));
            return;
        }
#endif
        if (BENDER_SLAB_IN_ARENA(ss, page))
            BENDER_SLAB_POISON((char *) mem + sizeof(BenderGCObject),
                               bender_slab_classes[cls] - sizeof(BenderGCObject));
        /* AI-authored: emptied pages pace the minor trim pass
         * (gc_minor_reclaim.c). */
        if (0 == page->live) bender_vm.gc_pages_emptied++;
        if (page->age < BENDER_SLAB_OLD_AGE) {
            /* P3.3b: pure-strict young slots segregate (see state). */
            if (!page->mixed && page->isolated && 0 != page->owner) {
                mem->data.next = (BenderGCObject *) ss->strict_free[cls];
                ss->strict_free[cls] = mem;
            } else {
                mem->data.next = (BenderGCObject *) ss->young_free[cls];
                ss->young_free[cls] = mem;
            }
        } else {
            mem->data.next = (BenderGCObject *) ss->old_free[cls];
            ss->old_free[cls] = mem;
        }
        return;
    }
    bender_free(mem);
}

/* Release a whole GC object: slab slot back to the free list matching
 * its page's current age, or plain free for large-path objects. All
 * whole-object frees route here (or through bender_gc_release_on). */
void bender_gc_release(BenderGCObject *mem) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    bender_gc_release_on(ss, mem, NULL != ss ? bender_slab_page_for(mem) : NULL);
}

/* G1b: a dying fiber's nursery pages stop being cursors (plan §3.2). Its
 * pages are still listed here: a flagged page is never freed, so the
 * header write is safe. P3b (cursors in f->gcx) must call this where it
 * frees gcx. */
#if BENDER_NURSERY_PAGES
static void np_drop_page(const BenderNurseryPageEntry *e, void *ctx) {
    (void) ctx;
    BenderSlabPage *p = e->page;
    p->age = BENDER_SLAB_OLD_AGE;
    bender_vm.gc_old_clean = 1; /* old without the promotion dirty bit */
    p->cursor = 0;
}
#endif
BENDERGC_PRIVATE void bender_fiber_drop_cursors(BenderFiber *f) {
#if BENDER_NURSERY_PAGES
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    BenderNurseryOwner *r = ss ? bender_np_owner(&ss->nursery_pages, f->gc_owner) : NULL;
    if (r) {
        bender_np_chain(&ss->nursery_pages, r->head, np_drop_page, NULL);
        for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
            BenderSlabPage *p = r->alternate[i];
            if (p) {
                p->age = BENDER_SLAB_OLD_AGE;
                bender_vm.gc_old_clean = 1;
#ifndef BENDER_NP_TEST_LEAK_PIN
                p->cursor = 0;
#endif
            }
        }
#ifndef BENDER_NP_TEST_NO_RETIRE
        bender_np_retire_owner(&ss->nursery_pages, f->gc_owner);
#endif
    }
#endif
#if BENDER_GC_YOUNG
    /* AI-authored (nursery Step 1): young chains become orphans; the young
     * cursors are then cleared, so the loop below sees listed pages only. */
    bender_young_handover(f);
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        BenderSlabPage *p = f->nursery_cur_listed[i];
        if (NULL == p) continue;
        p->cursor = 0;
        f->nursery_cur_listed[i] = NULL;
    }
#endif
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        BenderSlabPage *p = f->nursery_cur[i];
        if (NULL == p) continue;
        p->cursor = 0;
        f->nursery_cur[i] = NULL;
    }
}


/* Free all slab pages (used at clear; freelists die with them). */
BENDERGC_PRIVATE void bender_slab_free_pages(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
#if BENDER_GC_YOUNG
    bender_young_free_all(ss);
#endif
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        BenderSlabPage *page = ss->pages[i];
        while (NULL != page) {
            BenderSlabPage *next = page->next;
            BENDER_NP_REMOVE_TEARDOWN(ss, page);
            bender_slab_page_free(ss, page);
            page = next;
        }
        ss->pages[i] = NULL;
        ss->cur[i] = NULL;
        /* Every page above was just freed, so the hybrid cursor must drop
         * with cur[]: a surviving shy_cur[] entry is a dangling page the next
         * allocation would bump into. */
        ss->shy_cur[i] = NULL;
        ss->young_free[i] = NULL;
        ss->old_free[i] = NULL;
        ss->strict_free[i] = NULL;
    }
    BENDER_NP_CLEAR(ss);
    bender_free(ss->dir);
    ss->dir = NULL;
    ss->dir_count = 0;
    ss->dir_cap = 0;
    /* Every fiber has returned its stack before arena teardown. Raw C API
     * clients that omitted put are reclaimed with VM state as well. */
    if (ss->stack_pages || ss->stack_slots) abort();
#ifndef BENDER_NO_STACK_WINDOWS
    bender_stack_windows_destroy(&ss->stack_windows); /* aborts if one is live */
#endif
    bender_array_cells_clear(); while (ss->pool_runs) {
        BenderLaneRun *r = ss->pool_runs;
        bender_lane_page_put(r->base, r->pages);
    }
    /* G1a: the whole arena goes back in one call (or is protected with
     * BENDER_GC_ARENA_TEARDOWN=protect). Full teardown only: the
     * process-exit path (bender_deinit_for_exit) never gets here unless
     * BENDER_FULL_TEARDOWN=1. */
    bender_arena_destroy(&ss->arena);
    ss->arena_on = 0;
    /* Step 1.2: remembered set dies with the pages. */
    bender_free(ss->xfb);
    ss->xfb = NULL;
    ss->xfb_count = 0;
    ss->xfb_cap = 0;
    ss->xfb_stuck = 0;
    bender_xfb_buckets_free(ss);
    /* Step 1.3: census resets with the pages (fibers are gone too). */
    bender_free(ss->fibers);
    ss->fibers = NULL;
    ss->fibers_count = 0;
    ss->fibers_cap = 0;
    bender_vm.gc_young_bytes = 0;
}

/* Merge old freelists back into young ones (used at major collections,
 * when all ages reset below). O(chains), no searching. */
BENDERGC_PRIVATE void bender_slab_merge_free(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        if (NULL == ss->old_free[i]) continue;
        BenderGCObject *tail = ss->old_free[i];
        while (NULL != tail->data.next) {
            tail = tail->data.next;
        }
        tail->data.next = (BenderGCObject *) ss->young_free[i];
        ss->young_free[i] = ss->old_free[i];
        ss->old_free[i] = NULL;
    }
}

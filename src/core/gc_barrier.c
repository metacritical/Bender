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


/* AI-authored module split: the write barrier and the allocating collector
 * entry point. The cross-fiber remembered-set cap, the generational write
 * barrier that records an old container's new reference and the owner-bucket
 * append it feeds, and bender_gcalloc with the large-object path. Moved
 * verbatim from src/core/gc.c (behavior-preserving refactor); see
 * docs/internals/gc-module-map.md. */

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
#include "gc_alloc_fast.h"
#include "record.h"
#endif

/* Generational write barrier (Phase 2b-iii policy): record an old
 * container that newly references a heap value, so minor collections
 * (which skip clean old tables/arrays) still find the edge. Immediates
 * (nil/boolean/number/cfunction/pointer) never create edges; young and
 * large containers are always traversed, so only old slab pages are
 * marked dirty. Call after every store of a Bender value into a heap
 * table, array, or equivalent long-lived container.
 *
 * Step 1.2 cross-fiber recording rides along: when container and value
 * live on pages owned by different fibers (mixed pages read as shared),
 * the container joins the cross-fiber remembered set for per-fiber
 * minors (1.3). Shared either side needs nothing (shared space is
 * always traversed). Hot path unchanged when same-owner. */
/* AI-authored (G5): the barrier's page lookup. Both ends of a store are live
 * GC objects, so an arena address is always a slab page: the magic, class and
 * bump checks of bender_slab_page_for stay (they keep the answer exact), but
 * the out-of-line pool and free-bitmap probes (which only matter for a
 * non-object address) and the repeated thread-local slab-state read are
 * skipped. Anything the fast route cannot vouch for falls back to
 * bender_slab_page_for. */
static inline BenderSlabPage *bender_barrier_page_for(BenderSlabState *ss, void *ptr) {
    if (BENDER_SLAB_IN_ARENA(ss, ptr)) {
        BenderSlabPage *page = (BenderSlabPage *) ((uintptr_t) ptr & BENDER_SLAB_PAGE_MASK);
#ifdef BENDER_WINDOWS
        if (ss->arena.trimmed_units > 0) return bender_slab_page_for(ptr);
#endif
        if (page->magic == BENDER_SLAB_MAGIC && page->class_index >= 0 &&
                page->class_index < BENDER_SLAB_NCLASSES && page->bump >= 0 &&
                (size_t) page->bump <= (size_t) BENDER_SLAB_USABLE &&
                (char *) ptr >= (char *) BENDER_SLAB_SLOTS(page) &&
                (char *) ptr < (char *) page + BENDER_SLAB_PAGE_SIZE)
            return page;
    }
    return bender_slab_page_for(ptr);
}

/* AI-authored (G1 Step 5.4, review item 4): this generic entry has no
 * generational (OLD) test. Every container with a GC header goes through a
 * typed entry (gc_young_pages.c), which tests OLD first; the callers left
 * here pass an abstract payload (ev.c's thread handles), and abstracts are
 * never tenured (design 3.4). A caller that passes an old GC object would
 * lose its remembered-log record. */
BENDER_HOT void bender_gc_barrier(void *obj, Bender value) {
    BENDER_GC_WORK_TICK(work_barrier_calls);
    BenderType t = bender_type(value);
    if (t == BENDER_NIL || t == BENDER_BOOLEAN || t == BENDER_NUMBER ||
            t == BENDER_CFUNCTION || t == BENDER_POINTER) {
        return;
    }
    /* P3.3 strict-export rule, header bits only (no page walks, so the
     * shared-container fast path stays fast): an isolated-heap value
     * must not land in a non-isolated container — the edge would be
     * invisible to per-proc majors. Imports pass silently; immutable
     * string-heap values (no outgoing refs, ever) are exempt;
     * malloc-large either side carries the bit via gcalloc, so no
     * NULL-page hole. Cross-strict sharing (both bits, different
     * owners) is checked on the slow path below, reusing its pages.
     * Gated behind heap_strict_live: legacy VMs (never strict) skip
     * the whole check for one predicted branch. */
    int iso_v = 0;
    int iso_o = 0;
    if (bender_vm.heap_strict_live &&
            t != BENDER_STRING && t != BENDER_SYMBOL && t != BENDER_KEYWORD) {
        iso_o = (bender_gc_header(obj)->flags & BENDER_MEM_ISOLATED) ? 1 : 0;
        /* Object starts (NOT unwrapped data pointers: tuples and
         * structs point past their heads — reading flags there sees
         * element bits as garbage and panics spuriously). */
        void *vobj = NULL;
        switch (t) {
            case BENDER_ARRAY:
                vobj = (void *) bender_unwrap_array(value);
                break;
            case BENDER_TUPLE:
                vobj = (void *) bender_tuple_head(bender_unwrap_tuple(value));
                break;
            case BENDER_TABLE:
                vobj = (void *) bender_unwrap_table(value);
                break;
            case BENDER_STRUCT:
                vobj = (void *) bender_struct_head(bender_unwrap_struct(value));
                break;
            case BENDER_BUFFER:
                vobj = (void *) bender_unwrap_buffer(value);
                break;
            case BENDER_FUNCTION:
                vobj = (void *) bender_unwrap_function(value);
                break;
            case BENDER_ABSTRACT:
                vobj = (void *) bender_abstract_gcobject(bender_unwrap_abstract(value));
                break;
            case BENDER_FIBER:
                vobj = (void *) bender_unwrap_fiber(value);
                break;
            default:
                break;
        }
        if (NULL != vobj) {
            iso_v = (bender_gc_header(vobj)->flags & BENDER_MEM_ISOLATED) ? 1 : 0;
        }
        if (bender_vm.trace_strict) {
            BenderSlabPage *tp = bender_slab_page_for(obj);
            BenderFiber *treq = (NULL != bender_vm.gc_alloc_ctx)
                ? bender_vm.gc_alloc_ctx : bender_vm.fiber;
            bender_eprintf("[strict-put] obj=%p iso_o=%d "
                    "page(owner=%d mixed=%d isolated=%d) ",
                    obj, iso_o,
                    (NULL != tp) ? tp->owner : -1,
                    (NULL != tp) ? tp->mixed : -1,
                    (NULL != tp) ? tp->isolated : -1);
            if (t == BENDER_TABLE) {
                BenderTable *ct = (BenderTable *) obj;
                bender_eprintf("obj-table(count=%d proto=%p) ",
                        ct->count, (void *) ct->proto);
            }
            bender_eprintf("vobj=%p iso_v=%d req=%p req_strict=%d "
                    "req_owner=%d cur_fiber=%p",
                    vobj, iso_v, (void *) treq,
                    (NULL != treq) ? treq->heap_strict : -1,
                    (NULL != treq) ? (int) treq->gc_owner : -1,
                    (void *) bender_vm.fiber);
            fprintf(stderr, " ra0=%p\n", __builtin_return_address(0));
        }
        if (iso_v && !iso_o) {
            bender_panic("strict proc value escaping to a shared container "
                        "(copy it across: messages and spawn entries copy)");
        }
    }
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    BenderSlabPage *page = bender_barrier_page_for(ss, obj);
    /* (A record on the malloc-large path also stops here; record.c then
     * records its owner-0 edge, gc_record.c. obj is not always a GC
     * header, ev.c passes thread-handle payloads, so it is not inspected.) */
    if (NULL == page) return;
    if (page->age >= BENDER_SLAB_OLD_AGE) page->dirty = 1;
    /* Cross-fiber edge below; same-owner stores skip it. A SHARED container
     * (owner 0: mixed, unowned or shy page) is not skipped any more: no
     * scoped sweep frees the container itself, but the young VALUE stored
     * into it is still owned by one fiber, whose scoped minor marks only its
     * own roots. If that fiber drops the container while another holder
     * keeps it, the value is unmarked and freed under the holder (the
     * gmp-scheduler-design.md §16.2 hazard, test/suite-gc-owner0-barrier.ben).
     * So that edge is recorded below, under the value's owner. */
    uint32_t own_o = page->mixed ? 0 : page->owner;
    void *vptr = NULL;
    Bender cobj = bender_wrap_nil();
    switch (bender_gc_type((BenderGCObject *) obj)) {
        case BENDER_MEMORY_ARRAY:
        case BENDER_MEMORY_ARRAY_WEAK:
            cobj = bender_wrap_array((BenderArray *) obj);
            break;
        case BENDER_MEMORY_TABLE:
        case BENDER_MEMORY_TABLE_WEAKK:
        case BENDER_MEMORY_TABLE_WEAKV:
        case BENDER_MEMORY_TABLE_WEAKKV:
            cobj = bender_wrap_table((BenderTable *) obj);
            break;
        case BENDER_MEMORY_RECORD:
            /* AI-authored: records (payload after the bare GC header). */
            cobj = bender_wrap_abstract((char *) obj + sizeof(BenderGCObject));
            break;
        default:
            return;
    }
    switch (t) {
        case BENDER_STRING:
        case BENDER_SYMBOL:
        case BENDER_KEYWORD:
            vptr = (void *) bender_unwrap_string(value);
            break;
        case BENDER_ARRAY:
            vptr = (void *) bender_unwrap_array(value);
            break;
        case BENDER_TUPLE:
            vptr = (void *) bender_unwrap_tuple(value);
            break;
        case BENDER_TABLE:
            vptr = (void *) bender_unwrap_table(value);
            break;
        case BENDER_STRUCT:
            vptr = (void *) bender_unwrap_struct(value);
            break;
        case BENDER_BUFFER:
            vptr = (void *) bender_unwrap_buffer(value);
            break;
        case BENDER_FUNCTION:
            vptr = (void *) bender_unwrap_function(value);
            break;
        case BENDER_ABSTRACT:
            vptr = (void *) bender_unwrap_abstract(value);
            break;
        case BENDER_FIBER:
            vptr = (void *) bender_unwrap_fiber(value);
            break;
        default:
            return;
    }
    /* C3 (AI-authored): same-page early exit. bender_slab_page_for only ever
     * answers NULL or the page at its argument's page base (the arena case
     * returns that base, a directory hit equals it), so a value on the
     * container's own page gets pv == NULL or pv == page. NULL returns
     * below; page reads own_v == own_o and returns too. Either way nothing
     * after this point runs, so the lookup is skipped. The dirty mark above
     * has already been made. */
    if (((uintptr_t) vptr & BENDER_SLAB_PAGE_MASK) == (uintptr_t) page) return;
    BenderSlabPage *pv = bender_barrier_page_for(ss, vptr);
    if (NULL == pv) return;
    uint32_t own_v = pv->mixed ? 0 : pv->owner;
    if (0 == own_v || own_v == own_o) return;
    if (0 == own_o) {
        /* Shared container, owned value. Only a YOUNG value can be freed by
         * its owner's scoped sweep (minors skip old pages); strict values
         * never reach a shared container (the export rule above panics).
         * Record the container in the value owner's bucket only -- the main
         * xfb array is not needed, global collections mark from real roots
         * -- and skip an immediate repeat, so a loop of stores into one
         * container costs one entry. Buckets reset at every major. */
        if (pv->age >= BENDER_SLAB_OLD_AGE) return;
        bender_xfb_bucket_append_once(ss, own_v, cobj);
        return;
    }
    /* P3.3 cross-strict sharing: both bits set but different owners
     * (two strict heaps, or strict + claimed-strict page) — refuse
     * (message-passing keeps heaps disjoint). Reuses this path's
     * pages: zero extra walks. Unreachable when no strict fiber ever
     * ran (bits never set — iso_* stay 0 above). */
    if (iso_v && iso_o) {
        bender_panic("strict proc value shared across isolated heaps "
                    "(copy it across: messages and spawn entries copy)");
    }
    if (ss->xfb_stuck) return;
    if (ss->xfb_count == ss->xfb_cap) {
        size_t ncap = ss->xfb_cap ? ss->xfb_cap * 2 : 64;
        if (ncap > BENDER_XFB_MAX) {
            ss->xfb_stuck = 1;
            return;
        }
        Bender *nxfb = bender_malloc(ncap * sizeof(Bender));
        if (NULL == nxfb) {
            ss->xfb_stuck = 1;
            return;
        }
        if (NULL != ss->xfb) {
            memcpy(nxfb, ss->xfb, ss->xfb_count * sizeof(Bender));
            bender_free(ss->xfb);
        }
        ss->xfb = nxfb;
        ss->xfb_cap = ncap;
    }
    ss->xfb[ss->xfb_count++] = cobj;
    /* Erlang-parity messaging fix: dual-write into the owner-bucket
     * side-structure at the SAME insert site (own_o already computed
     * above, no extra lookup). The main array above is unaffected;
     * this is purely additive. */
    bender_xfb_bucket_append(ss, own_o, cobj);
    /* Bucket keyed by the VALUE's owner as well.
     *
     * bender_xfb_mark_owned(ss, f->gc_owner) is called from a fiber's own
     * minor and looks up ITS owner's bucket, then marks those entries to
     * keep foreign young blocks alive. The append above keys on the
     * CONTAINER's owner (own_o), so it only protects the container. That
     * asymmetry loses the container itself whenever a parent-heap
     * container holds a value born on a child fiber's heap: the child's
     * minor looks up the child's bucket, finds nothing recorded for the
     * parent's array, and sweeps the parent's array (or its young
     * elements) as its own garbage.
     *
     * Observed: a captured function-scope array mutated inside an ev/go
     * fiber reads correctly on every iteration and turns to garbage at
     * completion (docs/internals/known-issues-fiber-child-minor.md).
     * Recording the edge under the value's owner too makes the marking
     * symmetric, so whichever of the two heaps runs a minor finds it. */
    if (own_v != own_o) {
        bender_xfb_bucket_append(ss, own_v, cobj);
    }
}

/* C4 (AI-authored): the inline bump fast path first; every other route,
 * unchanged, in bender_gcalloc_slow below. See gc_alloc_fast.h. */
BENDER_HOT void *bender_gcalloc(enum BenderMemoryType type, size_t size) {
    return bender_gcalloc_inline(type, size);
}

BENDER_HOT BENDERGC_PRIVATE void *bender_gcalloc_slow(enum BenderMemoryType type, size_t size) {
    return bender_gcalloc_slow_charge(type, size, size);
}

BENDER_HOT BENDERGC_PRIVATE void *bender_gcalloc_slow_charge(enum BenderMemoryType type, size_t size, size_t charge) {
    BenderGCObject *mem;
    BenderSlabPage *slab_page = NULL;

    /* Make sure everything is inited */
    bender_assert(NULL != bender_vm.cache, "please initialize bender before use");
    /* Phase 2b-iii: slab pages for size-classed objects, malloc large
     * path otherwise. Either way the object joins a heap list below. */
    int slab_class = bender_slab_class_for(size);
    if (slab_class >= 0) {
        mem = bender_slab_alloc_typed(slab_class, &slab_page, type);
    } else {
        mem = bender_malloc(size);
    }

    /* Check for bad malloc */
    if (NULL == mem) {
        BENDER_OUT_OF_MEMORY;
    }

    /* Requested bytes, not slab occupancy or external buffer storage. */
    BENDER_WORK_ALLOC(type, size);
#ifdef BENDER_ALLOC_COUNT
    if (type == BENDER_MEMORY_BUFFER) bender_vm.alloc_count_buffers++;
#endif
    /* Configure block */
    mem->flags = type;
    BN_WEAK_BIRTH(type);
    /* P3.3 strict bit: slab objects follow their page's quarantine
     * (mixed pages read shared for owner AND bit — a non-strict
     * reuse of a strict slot must not inherit strictness, or
     * compile-time tables built on recycled slots would trip the
     * export rule); fresh pages carry the claimer's flag; malloc-
     * large objects (never recycled) take the allocating fiber's
     * flag (P3.5c: attribution override included). Single funnel:
     * every birth passes here. C2: the page is the one bender_slab_alloc
     * handed the slot out from, which is bender_slab_page_for(mem), so it
     * is not looked up again. */
    if (slab_class >= 0) {
        BenderSlabPage *pg = slab_page;
        if (NULL != pg && !pg->mixed && pg->isolated) {
            mem->flags |= BENDER_MEM_ISOLATED;
        }
    } else {
        BenderFiber *breq = (NULL != bender_vm.gc_alloc_ctx)
            ? bender_vm.gc_alloc_ctx : bender_vm.fiber;
        if (NULL != breq && breq->heap_strict) {
            mem->flags |= BENDER_MEM_ISOLATED;
        }
    }

    /* Prepend block to heap list. Immutable strings (strings, symbols,
     * keywords -- keywords intern to symbols) live on their own heap so
     * collection policy can treat them independently (Phase 2b-ii).
     * P3.5b Slice A (owner-segregated filing): non-fiber births file
     * into the running fiber's per-heap lists (0 main, 1 strings,
     * 2 weak) instead of the globals, so per-fiber sweeps can walk
     * O(own) (Slice B). Fiber objects and host births (no running
     * fiber) stay global: fibers are scheduler roots (census), always
     * discoverable; this also keeps construction UAF-impossible (a
     * half-built fiber is never filed behind an uninitialized
     * heap_lists head — gcalloc never triggers a collection itself,
     * and no maybe_collect runs mid-construction). Same free-set as
     * before: every sweep path walks globals + all fiber lists. */
#if BENDER_GC_YOUNG
    if (NULL != slab_page && BENDER_PAGE_YOUNG == slab_page->kind) {
        /* AI-authored (nursery Steps 1-2): an unlisted young birth of the
         * running fiber (the young route has no construction override). Its
         * slot, its block and its counters are charged when the page is
         * synced (bender_young_sync); its own charge is a credit, exactly as
         * on the inline path. */
        mem->flags |= BENDER_MEM_YOUNG;
        mem->data.next = NULL;
        bender_young_charge(bender_vm.fiber, bender_slab_classes[slab_class], charge);
        return (void *) mem;
    }
#endif
    bender_vm.next_collection += charge; BENDER_PRESSURE_CHARGE(charge);
    {
        int kind;
        BenderGCObject **head;
        if (type == BENDER_MEMORY_STRING || type == BENDER_MEMORY_SYMBOL) {
            kind = 1;
        } else if (type < BENDER_MEMORY_TABLE_WEAKK) {
            kind = 0;
        } else {
            kind = 2;
        }
        /* P3.5c: attribution override (strict spawn construction)
         * redirects births to the child being built (owner id, strict
         * bit, nursery, filing). Fiber objects always stay global. */
        BenderFiber *eff = (NULL != bender_vm.gc_alloc_ctx)
            ? bender_vm.gc_alloc_ctx : bender_vm.fiber;
        if (NULL != eff && type != BENDER_MEMORY_FIBER) {
            head = (BenderGCObject **) &eff->heap_lists[kind];
#ifdef BENDER_HEAP_FILE_CHECK
            {
                BenderSlabState *css = (BenderSlabState *) bender_vm.slab_state;
                int cfound = 0;
                size_t ci;
                if (NULL != css) {
                    for (ci = 0; ci < css->fibers_count; ci++) {
                        if (css->fibers[ci] == eff) { cfound = 1; break; }
                    }
                }
                if (!cfound) {
                    fprintf(stderr, "file-check: filing fiber %p not in census (%d) for type %d kind %d\n",
                            (void *) eff,
                            NULL != css ? (int) css->fibers_count : -1,
                            (int) type, kind);
                    abort();
                }
            }
#endif
        } else if (kind == 1) {
            head = (BenderGCObject **) &bender_vm.string_blocks;
        } else if (kind == 0) {
            head = (BenderGCObject **) &bender_vm.blocks;
        } else {
            head = (BenderGCObject **) &bender_vm.weak_blocks;
        }
        if (!BENDER_NP_UNLISTED_BIRTH(slab_page, mem)) { mem->data.next = *head;
        *head = mem; }
    }
    bender_vm.block_count++;

    return (void *)mem;
}

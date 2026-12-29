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

/* AI-authored (G1 Step 5.4, docs/internals/gc-generational-step5-design.md
 * sections 3.4 and 4): the old generation.
 *
 * - Tenure: an object becomes old (BENDER_MEM_OLD) and moves from its
 *   owner's heap list, or from a young page, to one of two per-VM old lists.
 *   Only majors (and, from 5.5, minors on a second survival) tenure.
 * - Majors: drop the log at entry; after the list sweeps, sweep the old
 *   lists (free the dead, zero the survivors' stamps) and rebuild the log
 *   authoritatively from every survivor (bender_gc_rem_assign).
 * - Minors: a generational minor detaches the log, traces each entry's
 *   children and the old C-root containers one level deep, and filters the
 *   log at its end. Every other partial collection (per-proc, proc fibers)
 *   traces fully, through old objects, and also traces the log's entries:
 *   they may be dead old objects whose non-old children only the log keeps
 *   alive, and a partial collection must not free those children.
 *
 * Invariant G: every old object holding a reference to a non-old heap object
 * is REMEMBERED and in the log (gc_remember.c). */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "gc_internal.h"
#include "gc_young.h"
#include "gc_stats.h"
#include "gc_minor_reclaim.h"
#include "fiber.h"
#include "record.h"
#include "gc_gen_barrier.h"
#endif

BENDERGC_TLS_DEF(int, bender_gen_sweep_tenure, 0);

/* Classes that may be tenured (a FUNCENV only when detached, tested per
 * object). Every young-page type is tenurable, so a promoting page can
 * tenure each survivor; Step 3 (environments and plain abstracts on young
 * pages) must keep the per-object test of bender_gc_tenurable, which the
 * sweep already makes. */
#define BENDER_GEN_TENURABLE_TYPE_MASK \
    ((1u << BENDER_MEMORY_STRING) | (1u << BENDER_MEMORY_SYMBOL) | (1u << BENDER_MEMORY_ARRAY) | \
     (1u << BENDER_MEMORY_TUPLE) | (1u << BENDER_MEMORY_TABLE) | (1u << BENDER_MEMORY_STRUCT) | \
     (1u << BENDER_MEMORY_BUFFER) | (1u << BENDER_MEMORY_FUNCTION) | (1u << BENDER_MEMORY_FUNCDEF) | \
     (1u << BENDER_MEMORY_RECORD))
_Static_assert((BENDER_YOUNG_TYPE_MASK & ~BENDER_GEN_TENURABLE_TYPE_MASK) == 0,
               "a young-page type is not tenurable");

/* The tenure predicate (design 3.4). Fibers, abstracts, weak containers,
 * disabled and strict objects and attached environments are never old. */
BENDERGC_PRIVATE int bender_gc_tenurable(const BenderGCObject *h) {
    int32_t fl = h->flags;
    if (fl & (BENDER_MEM_DISABLED | BENDER_MEM_ISOLATED | BENDER_MEM_OLD)) return 0;
    switch (fl & BENDER_MEM_TYPEBITS) {
        case BENDER_MEMORY_STRING:
        case BENDER_MEMORY_SYMBOL:
        case BENDER_MEMORY_ARRAY:
        case BENDER_MEMORY_TUPLE:
        case BENDER_MEMORY_TABLE:
        case BENDER_MEMORY_STRUCT:
        case BENDER_MEMORY_BUFFER:
        case BENDER_MEMORY_FUNCTION:
        case BENDER_MEMORY_FUNCDEF:
        case BENDER_MEMORY_RECORD:
            return 1;
        case BENDER_MEMORY_FUNCENV:
#ifdef BENDER_GEN_TEST_ENV_NEG_OFFSET
            return ((const BenderFuncEnv *) h)->offset <= 0; /* mutant */
#else
            return ((const BenderFuncEnv *) h)->offset == 0;
#endif
        default:
            return 0;
    }
}

/* Bytes of a malloc-large object (no slab page), for old_large_bytes. Only
 * variable-size types can exceed the largest slab class. */
static size_t bender_gen_large_bytes(const BenderGCObject *h) {
    switch (h->flags & BENDER_MEM_TYPEBITS) {
        case BENDER_MEMORY_STRING:
        case BENDER_MEMORY_SYMBOL:
            return sizeof(BenderStringHead) + (size_t) ((const BenderStringHead *) h)->length + 1;
        case BENDER_MEMORY_TUPLE:
            return sizeof(BenderTupleHead) + (size_t) ((const BenderTupleHead *) h)->length * sizeof(Bender);
        case BENDER_MEMORY_STRUCT:
            return sizeof(BenderStructHead) + (size_t) ((const BenderStructHead *) h)->capacity * sizeof(BenderKV);
        case BENDER_MEMORY_FUNCTION: {
            const BenderFunction *f = (const BenderFunction *) h;
            size_t n = (NULL != f->def) ? (size_t) f->def->environments_length : 0;
            return sizeof(BenderFunction) + n * sizeof(BenderFuncEnv *);
        }
        case BENDER_MEMORY_RECORD: {
            const BenderRecordType *d = bender_record_desc((const char *) h + sizeof(BenderGCObject));
            return sizeof(BenderGCObject) + (NULL != d ? (size_t) d->size : 0);
        }
        default:
            return 0;
    }
}

/* Account one old object (tenure and the major's recount). */
static size_t bender_gen_old_bytes(const BenderGCObject *h, const BenderSlabPage *page) {
    return NULL != page ? bender_slab_classes[page->class_index] : bender_gen_large_bytes(h);
}

/* Tenure h (design 4.4, 4.5): OLD set, YOUNG and AGED cleared, filed on the
 * old list of its kind. The epoch stamp is kept: a major's old-list sweep,
 * which runs after every tenure decision, zeroes it. The caller has unlinked
 * h from its list (young-page objects are on none). Promotion pacing counts
 * its bytes once, here. */
BENDERGC_PRIVATE void bender_gen_tenure(BenderGCObject *h, void *page) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    int32_t type = h->flags & BENDER_MEM_TYPEBITS;
    int kind = (type == BENDER_MEMORY_STRING || type == BENDER_MEMORY_SYMBOL) ? 1 : 0;
    h->flags = (h->flags & ~(BENDER_MEM_YOUNG | BENDER_MEM_AGED | BENDER_MEM_REMEMBERED)) | BENDER_MEM_OLD;
    h->data.next = ss->old_lists[kind];
    ss->old_lists[kind] = h;
    size_t bytes = bender_gen_old_bytes(h, (const BenderSlabPage *) page);
    if (NULL == page) ss->old_large_bytes += bytes;
    ss->old_blocks++;
    ss->old_bytes += bytes;
    ss->gen_tenured++;
    bender_gc_promoted(bytes);
    bender_gc_stats_promoted(bytes);
    if (bender_vm.gc_minor_phase) {
        /* A minor's sweep decisions do not read this stamp again, and old
         * objects carry none out of a minor. A newly tenured reference
         * holder is logged; the end-of-minor filter keeps it only while it
         * holds a non-old child (design 4.4). */
        h->flags &= ~BENDER_MEM_EPOCH_MASK;
#ifndef BENDER_GEN_TEST_NO_TENURE_LOG
        if (kind == 0 && type != BENDER_MEMORY_BUFFER) bender_gc_remember(h);
#endif
    }
}

/* The pre-clear and the stamp-log fallback (design 4.6 step 2). */
BENDERGC_PRIVATE void bender_gen_old_clear_stamps(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    for (int k = 0; k < 2; k++)
        for (BenderGCObject *m = ss->old_lists[k]; NULL != m; m = m->data.next)
            m->flags &= ~BENDER_MEM_EPOCH_MASK;
}

/* ------------------------------------------------------------------------
 * Majors (design 4.6).
 * ---------------------------------------------------------------------- */

/* What the rebuild must walk (set at major entry). Invariant G holds at the
 * entry of a major unless the log overflowed or a minor holding it never
 * finished; then every old object's REMEMBERED bit is reassigned from its
 * children (`full`). Otherwise an old object without REMEMBERED has only old
 * children, and nothing turns non-old during a major, so the rebuild walks
 * only the objects tenured by this major (those before the entry heads
 * `seen` on the old lists, since tenure prepends) and the remembered ones. */
static BENDER_THREAD_LOCAL BenderGCObject *bender_gen_major_seen[2];
static BENDER_THREAD_LOCAL int bender_gen_major_full;

/* Entry: the OLD stop is off and the log, with any detached work list, is
 * dropped (its bits are reassigned by the rebuild). */
BENDERGC_PRIVATE void bender_gen_major_begin(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    bender_vm.gc_gen_minor = 0;
    bender_gc_mark_state.gen_stop = 0;
    if (NULL != ss) {
        bender_gen_major_full = ss->rem_overflow || ss->rem_detached;
        bender_gen_major_seen[0] = ss->old_lists[0];
        bender_gen_major_seen[1] = ss->old_lists[1];
    }
    bender_gc_rem_drop();
    /* AI-authored (5.4 review fix 1): the log is empty from here until the
     * rebuild, so a longjmp out of this major must leave the next collection
     * to be a major with a full rebuild. rem_detached says so (minors and
     * per-proc collections test it, and the next major's `full` reads it);
     * unlike rem_overflow it does not stop bender_gc_remember, so a barrier
     * run during this major still sets REMEMBERED and the targeted rebuild
     * re-walks that holder. bender_gen_major_sweep clears it. */
    if (NULL != ss) ss->rem_detached = 1;
}

/* After the list sweeps (every tenure decision made): sweep the old lists
 * and rebuild the log. Dead old objects take the major path of
 * bender_sweep_list (strings freed at once, the rest quarantined); each
 * survivor's stamp is zeroed and its REMEMBERED bit assigned: from its
 * children for a survivor this major tenured, a remembered one, or any one
 * after an overflow (see bender_gen_major_seen); every other survivor keeps
 * its clear bit. old_blocks is recounted; the byte counts move with tenure
 * and death, so a survivor costs no page lookup. rem_overflow ends set only
 * if the rebuild itself overflowed. */
BENDERGC_PRIVATE void bender_gen_major_sweep(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    size_t blocks = 0;
    ss->rem_count = 0;
    ss->rem_overflow = 0;
    ss->rem_detached = 0; /* the major reached its rebuild */
    for (int kind = 0; kind < 2; kind++) {
        BenderGCObject **link = &ss->old_lists[kind];
        BenderSweepPageCache pc = {0, NULL};
        int past = 0; /* reached the objects that were old at entry */
        while (NULL != *link) {
            BenderGCObject *cur = *link;
            if (cur == bender_gen_major_seen[kind]) past = 1;
            if (bender_gc_reachable(cur)) {
                cur->flags &= ~BENDER_MEM_EPOCH_MASK;
                blocks++;
#ifndef BENDER_GEN_TEST_NO_REBUILD
                if (!past || bender_gen_major_full || (cur->flags & BENDER_MEM_REMEMBERED))
                    bender_gc_rem_assign(cur);
#endif
                link = &cur->data.next;
                continue;
            }
            *link = cur->data.next;
            bender_vm.block_count--;
            /* The string heap frees at once and queries its page through the
             * sweep cache, as bender_sweep_list does; the accounting of an
             * object that waits in quarantine looks its page up directly. */
            BenderSlabPage *page = (kind == 1) ? bender_sweep_page_for(&pc, cur) : bender_slab_page_for(cur);
            size_t b = bender_gen_old_bytes(cur, page);
            ss->old_bytes -= b;
            if (NULL == page) ss->old_large_bytes -= b;
            if (kind == 1) {
                bender_deinit_block(cur);
                bender_gc_release_on(ss, cur, page);
            } else {
                cur->flags &= ~BENDER_MEM_EPOCH_MASK;
                cur->data.next = bender_vm.gc_quarantine[0];
                bender_vm.gc_quarantine[0] = cur;
                bender_vm.gc_quarantine_count++;
            }
        }
    }
    ss->old_blocks = blocks;
}

/* ------------------------------------------------------------------------
 * Minors (design 3.2, 3.3, 4.1, 4.2).
 * ---------------------------------------------------------------------- */

/* The next collection must be a major: the log is incomplete (overflow) or
 * a minor holding the detached log never finished (a longjmp). Checked by
 * every partial collection's entry. */
BENDERGC_PRIVATE int bender_gen_minor_due(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return 0;
    int due = 0;
#ifndef BENDER_GEN_TEST_NO_OVERFLOW_MAJOR
    due |= ss->rem_overflow;
#endif
#ifndef BENDER_GEN_TEST_NO_DETACHED_MAJOR
    due |= ss->rem_detached;
#endif
    return due;
}

/* Minor entry: `generational` says the collection may stop at old objects
 * (a global minor, or a full-root plain-fiber minor). Returns whether it is
 * generational on this VM; if so, the log is detached into ss->rem_work. */
BENDERGC_PRIVATE int bender_gen_minor_begin(int generational) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    int gen = generational && NULL != ss && ss->gen_on;
    bender_vm.gc_gen_minor = gen;
    bender_gc_mark_state.gen_stop = gen;
    if (gen) bender_gc_rem_detach();
    return gen;
}

/* Mark one child of a remembered object or an old root container through
 * the ordinary markers (depth budget, deferral and the OLD stop apply). */
static int bender_gen_mark_child(void *ctx, BenderGCObject *holder, BenderGCObject *c) {
    (void) ctx;
    (void) holder;
    switch (c->flags & BENDER_MEM_TYPEBITS) {
        case BENDER_MEMORY_STRING:
        case BENDER_MEMORY_SYMBOL:
            bender_mark(bender_wrap_string(((BenderStringHead *) c)->data));
            break;
        case BENDER_MEMORY_ARRAY:
        case BENDER_MEMORY_ARRAY_WEAK:
            bender_mark(bender_wrap_array((BenderArray *) c));
            break;
        case BENDER_MEMORY_TUPLE:
            bender_mark(bender_wrap_tuple(((BenderTupleHead *) c)->data));
            break;
        case BENDER_MEMORY_TABLE:
        case BENDER_MEMORY_TABLE_WEAKK:
        case BENDER_MEMORY_TABLE_WEAKV:
        case BENDER_MEMORY_TABLE_WEAKKV:
            bender_mark(bender_wrap_table((BenderTable *) c));
            break;
        case BENDER_MEMORY_STRUCT:
            bender_mark(bender_wrap_struct(((BenderStructHead *) c)->data));
            break;
        case BENDER_MEMORY_BUFFER:
            bender_mark(bender_wrap_buffer((BenderBuffer *) c));
            break;
        case BENDER_MEMORY_FUNCTION:
            bender_mark(bender_wrap_function((BenderFunction *) c));
            break;
        case BENDER_MEMORY_FIBER:
            bender_mark(bender_wrap_fiber((BenderFiber *) c));
            break;
        case BENDER_MEMORY_RECORD:
            bender_mark(bender_wrap_abstract((char *) c + sizeof(BenderGCObject)));
            break;
        case BENDER_MEMORY_ABSTRACT:
        case BENDER_MEMORY_THREADED_ABSTRACT:
            bender_mark(bender_wrap_abstract(((BenderAbstractHead *) c)->data));
            break;
        case BENDER_MEMORY_FUNCENV:
            bender_mark_funcenv((BenderFuncEnv *) c);
            break;
        case BENDER_MEMORY_FUNCDEF:
            bender_mark_funcdef((BenderFuncDef *) c);
            break;
        default:
            break;
    }
    return 0;
}

/* Trace the children of every entry of a log vector. AI-authored (5.4
 * review fix 2): the vector and its count are re-read on every step, since
 * marking runs abstract gcmark hooks, which may store through the barrier
 * and so append to (and reallocate) ss->rem while it is walked. */
static void bender_gen_mark_entries(BenderGCObject ***entries, const size_t *n) {
#ifndef BENDER_GEN_TEST_NO_LOG_TRACE
    for (size_t i = 0; i < *n; i++) bender_gen_each_child((*entries)[i], bender_gen_mark_child, NULL);
#else
    (void) entries;
    (void) n;
#endif
}

/* Roots of a partial collection, called from bender_mark_roots before its
 * deferred drain. A generational minor traces the detached work list and
 * the old C-root containers one level deep (they are mutated without the
 * barrier by design, design 2.3 last row). Any other partial collection
 * traces the log's entries (still attached; plus a work list a longjmp left
 * detached), so that it frees no non-old child of a dead old object. */
BENDERGC_PRIVATE void bender_gen_minor_mark(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || !bender_vm.gc_minor_phase) return;
    bender_gen_mark_entries(&ss->rem_work, &ss->rem_work_count);
    if (!bender_vm.gc_gen_minor) {
        bender_gen_mark_entries(&ss->rem, &ss->rem_count);
        return;
    }
#ifndef BENDER_GEN_TEST_NO_ROOT_CONTAINER
    BenderTable *roots[4] = {
        bender_vm.top_dyns, bender_vm.profile_table, bender_vm.proc_registry,
        bender_vm.native_leaf_originals
    };
    for (int i = 0; i < 4; i++) {
        if (NULL != roots[i] && (roots[i]->gc.flags & BENDER_MEM_OLD))
            bender_gen_each_child(&roots[i]->gc, bender_gen_mark_child, NULL);
    }
#endif
}

/* After a generational minor's marking and drains, before its weak pass and
 * sweep: V2 replaces gc_verify.c's minor verifier, which treats an unmarked
 * holder as dead (old holders are unmarked by design). Returns 1 when it
 * ran in place of that verifier. */
BENDERGC_PRIVATE int bender_gen_minor_verify(void) {
    if (!bender_vm.gc_gen_minor) return 0;
    if (BENDER_GC_VERIFY_ON() || BENDER_GC_VERIFY_OLD_HOLDERS_ON()) bender_gen_verify_complete();
    return 1;
}

/* Minor exit, after the sweep (and every tenure decision) and before the
 * stamp log is zeroed: record the marking work and filter the log. */
BENDERGC_PRIVATE void bender_gen_minor_end(int generational, size_t stamp_seg) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    bender_vm.gc_gen_minor = 0;
    bender_gc_mark_state.gen_stop = 0;
    if (!generational || NULL == ss) return;
    size_t stamped = ((size_t) -1 == stamp_seg) ? 0 : bender_stamp_log_count() - stamp_seg;
    ss->minor_marked += stamped;
    ss->minor_work_last = stamped + ss->rem_work_count;
    bender_gc_rem_filter();
}

/* ------------------------------------------------------------------------
 * Teardown and verification.
 * ---------------------------------------------------------------------- */

/* Full teardown: append the old lists to the global lists, after every block
 * already there, so the teardown walk frees them last. */
BENDERGC_PRIVATE void bender_gen_splice_for_teardown(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    void **heads[2] = {(void **) &bender_vm.blocks, (void **) &bender_vm.string_blocks};
    for (int k = 0; k < 2; k++) {
        if (NULL == ss->old_lists[k]) continue;
        BenderGCObject **link = (BenderGCObject **) heads[k];
        while (NULL != *link) link = &(*link)->data.next;
        *link = ss->old_lists[k];
        ss->old_lists[k] = NULL;
    }
    ss->old_blocks = ss->old_bytes = ss->old_large_bytes = 0;
}

/* BENDER_HEAP_VERIFY, at a collection's exit: no old object carries a stamp
 * (design 6.1). Majors zero them in the old-list sweep, generational minors
 * never stamp them, and every other partial collection zeroes them through
 * the stamp log (or the overflow fallback). */
BENDERGC_PRIVATE void bender_gen_verify_unstamped(const char *where) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || !bender_heap_verify_on()) return;
    for (int k = 0; k < 2; k++) {
        for (BenderGCObject *m = ss->old_lists[k]; NULL != m; m = m->data.next) {
            if (m->flags & BENDER_MEM_EPOCH_MASK) {
                fprintf(stderr, "heap-verify(%s): old object %p (type %d) stamped after a collection\n",
                        where, (void *) m, (int) (m->flags & BENDER_MEM_TYPEBITS));
                abort();
            }
        }
    }
}

/* gc.h: the old object list's head, for heap scans outside the GC
 * (bender_debug_find). */
void *bender_gc_old_objects(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    return NULL != ss ? (void *) ss->old_lists[0] : NULL;
}

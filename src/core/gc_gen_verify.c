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

/* AI-authored (G1 Step 5, docs/internals/gc-generational-step5-design.md
 * section 6.1): the generational verifiers. Development only, behind the
 * existing switches; no new environment flags.
 *
 * - V1, invariant G (BENDER_GC_VERIFY): every old holder of a non-old heap
 *   child is REMEMBERED; the REMEMBERED count over the old lists equals the
 *   log's; every log entry is OLD and REMEMBERED, with no duplicates.
 *   Skipped while the log is deliberately incomplete (overflow, detached).
 * - V2, completeness (BENDER_GC_VERIFY_OLD_HOLDERS), after a generational
 *   minor's marking: the stamped set plus the old set is closed under
 *   marking edges. Every non-old child of an old object (live or dead: log
 *   entries are traced either way) and every non-old child of a stamped
 *   non-old holder is stamped. With the roots marked, that is the claim of
 *   design 4.7: every reachable non-old object is stamped.
 * - Structure checks (BENDER_HEAP_VERIFY, from bender_heap_verify).
 *
 * All walks go through bender_gen_old_foreach, which Step 4 extends to
 * per-proc old lists (design 9.6). */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "gc_internal.h"
#include "gc_young.h"
#include "fiber.h"
#include "gc_gen_barrier.h"
#endif

/* Every object on the old lists. */
void bender_gen_old_foreach(void (*fn)(BenderGCObject *, void *), void *ctx) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    for (int k = 0; k < 2; k++) {
        for (BenderGCObject *m = ss->old_lists[k]; NULL != m; m = m->data.next) fn(m, ctx);
    }
}

static const char *bender_gen_child_kind(BenderGCObject *child) {
    if (child->flags & BENDER_MEM_YOUNG) return "young";
    if (child->flags & BENDER_MEM_OLD) return "old";
    return "listed";
}

typedef struct {
    BenderGCObject *child;
} BenderGenFirstChild;

static int bender_gen_first_not_old(void *ctx, BenderGCObject *holder, BenderGCObject *child) {
    (void) holder;
    if (child->flags & BENDER_MEM_OLD) return 0;
    ((BenderGenFirstChild *) ctx)->child = child;
    return 1;
}

/* V1 for one object: 1 (and a report) if h is an old holder of a non-old
 * child without REMEMBERED. */
int bender_gen_verify_object(BenderGCObject *h, const char *when) {
    if (!(h->flags & BENDER_MEM_OLD) || (h->flags & BENDER_MEM_REMEMBERED)) return 0;
    BenderGenFirstChild fc = { NULL };
    if (!bender_gen_each_child(h, bender_gen_first_not_old, &fc)) return 0;
    fprintf(stderr, "gc-gen-verify(%s): old holder %p (type %d) holds non-old %p (type %d, %s) "
            "and is not remembered\n", when, (void *) h, (int) (h->flags & BENDER_MEM_TYPEBITS),
            (void *) fc.child, (int) (fc.child->flags & BENDER_MEM_TYPEBITS),
            bender_gen_child_kind(fc.child));
    return 1;
}

static int bender_gen_ptr_cmp(const void *a, const void *b) {
    uintptr_t x = (uintptr_t) * (BenderGCObject * const *) a;
    uintptr_t y = (uintptr_t) * (BenderGCObject * const *) b;
    return (x > y) - (x < y);
}

/* The log on its own: every entry OLD and REMEMBERED, no duplicates.
 * Returns the number of problems. */
int bender_gen_verify_log(const char *when) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || 0 == ss->rem_count) return 0;
    int bad = 0;
    for (size_t i = 0; i < ss->rem_count; i++) {
        int32_t fl = ss->rem[i]->flags;
        if ((fl & (BENDER_MEM_OLD | BENDER_MEM_REMEMBERED)) != (BENDER_MEM_OLD | BENDER_MEM_REMEMBERED)) {
            fprintf(stderr, "gc-gen-verify(%s): log entry %p lacks %s\n", when, (void *) ss->rem[i],
                    (fl & BENDER_MEM_OLD) ? "REMEMBERED" : "OLD");
            bad++;
        }
    }
    BenderGCObject **sorted = bender_malloc(ss->rem_count * sizeof(BenderGCObject *));
    if (NULL == sorted) return bad;
    memcpy(sorted, ss->rem, ss->rem_count * sizeof(BenderGCObject *));
    qsort(sorted, ss->rem_count, sizeof(BenderGCObject *), bender_gen_ptr_cmp);
    for (size_t i = 1; i < ss->rem_count; i++) {
        if (sorted[i] == sorted[i - 1]) {
            fprintf(stderr, "gc-gen-verify(%s): log entry %p is duplicated\n", when, (void *) sorted[i]);
            bad++;
        }
    }
    bender_free(sorted);
    return bad;
}

typedef struct {
    const char *when;
    size_t remembered;
    int bad;
} BenderGenV1;

/* The C-root containers are mutated without the barrier by design and are
 * traced one level deep at every generational minor instead (design 2.3,
 * last row; gc_gen_old.c), so invariant G does not cover them. */
static int bender_gen_root_container(const BenderGCObject *h) {
    return h == (const BenderGCObject *) bender_vm.top_dyns ||
           h == (const BenderGCObject *) bender_vm.profile_table ||
           h == (const BenderGCObject *) bender_vm.proc_registry ||
           h == (const BenderGCObject *) bender_vm.native_leaf_originals;
}

static void bender_gen_v1_cb(BenderGCObject *h, void *vctx) {
    BenderGenV1 *v = (BenderGenV1 *) vctx;
    if (h->flags & BENDER_MEM_REMEMBERED) v->remembered++;
    if (bender_gen_root_container(h)) return;
    v->bad += bender_gen_verify_object(h, v->when);
}

/* V1 (design 6.1): at every generational minor start and after every
 * major's rebuild, under BENDER_GC_VERIFY. Aborts on a violation. */
void bender_gen_verify_invariant(const char *when) {
    static int on = -1;
    if (on < 0) on = NULL != getenv("BENDER_GC_VERIFY");
    if (!on) return;
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || ss->rem_overflow || ss->rem_detached) return;
    BenderGenV1 v = { when, 0, 0 };
    bender_gen_old_foreach(bender_gen_v1_cb, &v);
    v.bad += bender_gen_verify_log(when);
    if (v.remembered != ss->rem_count) {
        fprintf(stderr, "gc-gen-verify(%s): %zu remembered old objects, %zu log entries\n",
                when, v.remembered, ss->rem_count);
        v.bad++;
    }
    if (v.bad) abort();
}

/* ------------------------------------------------------------------------
 * V2 (design 6.1): closure of the stamped set plus the old set.
 * ---------------------------------------------------------------------- */
typedef struct {
    BenderGCObject *holder_old; /* the old holder being checked, or NULL */
    int bad;
} BenderGenV2;

static int bender_gen_v2_child(void *vctx, BenderGCObject *holder, BenderGCObject *child) {
    BenderGenV2 *v = (BenderGenV2 *) vctx;
    int32_t fl = child->flags;
    int32_t type = fl & BENDER_MEM_TYPEBITS;
    /* Old objects are covered by the old pass; disabled views are not GC
     * objects; threaded abstracts are marked through the registry. */
    if ((fl & (BENDER_MEM_OLD | BENDER_MEM_DISABLED)) || type == BENDER_MEMORY_THREADED_ABSTRACT) return 0;
    if (bender_gc_reachable(child)) return 0;
    if (v->holder_old) {
        fprintf(stderr, "gc-gen-verify-complete: non-old %p (type %d, %s) unstamped below old %p "
                "(type %d, %s)\n", (void *) child, (int) type, bender_gen_child_kind(child),
                (void *) holder, (int) (holder->flags & BENDER_MEM_TYPEBITS),
                (holder->flags & BENDER_MEM_REMEMBERED) ? "remembered" : "not remembered");
    } else {
        fprintf(stderr, "gc-gen-verify-complete: non-old %p (type %d, %s) unstamped below stamped %p "
                "(type %d)\n", (void *) child, (int) type, bender_gen_child_kind(child),
                (void *) holder, (int) (holder->flags & BENDER_MEM_TYPEBITS));
    }
    v->bad++;
    return 0;
}

static void bender_gen_v2_old_cb(BenderGCObject *h, void *vctx) {
    BenderGenV2 *v = (BenderGenV2 *) vctx;
    v->holder_old = h;
    bender_gen_each_child(h, bender_gen_v2_child, v);
    v->holder_old = NULL;
}

static void bender_gen_v2_listed(BenderGCObject *h, BenderGenV2 *v) {
    if (h->flags & BENDER_MEM_OLD) return;
    if (!(bender_gc_reachable(h) || (h->flags & BENDER_MEM_DISABLED))) return;
    bender_gen_each_child(h, bender_gen_v2_child, v);
}

static void bender_gen_v2_young_cb(BenderGCObject *h, BenderSlabPage *page, void *vctx) {
    (void) page;
    if ((h->flags & BENDER_MEM_TYPEBITS) == BENDER_MEMORY_NONE) return;
    bender_gen_v2_listed(h, (BenderGenV2 *) vctx);
}

/* Returns the number of misses (each reported). Pure: touches no stamp. */
int bender_gen_verify_complete_count(void) {
    BenderGenV2 v = { NULL, 0 };
    bender_gen_old_foreach(bender_gen_v2_old_cb, &v);
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    size_t nfib = (NULL != ss) ? ss->fibers_count : 0;
    for (size_t pass = 0; pass <= nfib; pass++) {
        void *heads[3];
        if (pass == nfib) {
            heads[0] = bender_vm.blocks;
            heads[1] = bender_vm.string_blocks;
            heads[2] = bender_vm.weak_blocks;
        } else {
            heads[0] = ss->fibers[pass]->heap_lists[0];
            heads[1] = ss->fibers[pass]->heap_lists[1];
            heads[2] = ss->fibers[pass]->heap_lists[2];
        }
        for (int k = 0; k < 3; k++) {
            for (BenderGCObject *m = (BenderGCObject *) heads[k]; NULL != m; m = m->data.next)
                bender_gen_v2_listed(m, &v);
        }
    }
    bender_young_each(bender_gen_v2_young_cb, &v);
    return v.bad;
}

/* V2 entry: after a generational minor's marking, before its sweep. */
void bender_gen_verify_complete(void) {
    if (bender_gen_verify_complete_count()) abort();
}

/* ------------------------------------------------------------------------
 * BENDER_HEAP_VERIFY structure checks (design 6.1), from bender_heap_verify.
 * ---------------------------------------------------------------------- */
static int bender_gen_never_old(BenderGCObject *h) {
    int32_t type = h->flags & BENDER_MEM_TYPEBITS;
    if (type == BENDER_MEMORY_FIBER || type == BENDER_MEMORY_ABSTRACT ||
            type == BENDER_MEMORY_THREADED_ABSTRACT || type >= BENDER_MEMORY_TABLE_WEAKK)
        return 1;
    if (h->flags & (BENDER_MEM_DISABLED | BENDER_MEM_ISOLATED)) return 1;
    return type == BENDER_MEMORY_FUNCENV && ((BenderFuncEnv *) h)->offset != 0;
}

static void bender_gen_bits_fail(const char *where, const char *what, BenderGCObject *h) {
    fprintf(stderr, "heap-verify(%s): %s: %p (type %d, flags %#x)\n", where, what, (void *) h,
            (int) (h->flags & BENDER_MEM_TYPEBITS), (unsigned) h->flags);
    abort();
}

/* An object on a fiber or global list (or a young-page slot). */
static void bender_gen_check_unlisted_old(BenderGCObject *h, const char *where, int young_slot) {
    int32_t fl = h->flags;
    if ((fl & BENDER_MEM_REMEMBERED) && !(fl & BENDER_MEM_OLD))
        bender_gen_bits_fail(where, "REMEMBERED without OLD", h);
    if (fl & BENDER_MEM_OLD)
        bender_gen_bits_fail(where, young_slot ? "OLD on a young-page slot" : "OLD on a fiber or global list", h);
    if (young_slot && (fl & BENDER_MEM_AGED))
        bender_gen_bits_fail(where, "AGED on a young-page slot", h);
}

static void bender_gen_heap_young_cb(BenderGCObject *h, BenderSlabPage *page, void *ctx) {
    (void) page;
    if ((h->flags & BENDER_MEM_TYPEBITS) == BENDER_MEMORY_NONE) return;
    bender_gen_check_unlisted_old(h, (const char *) ctx, 1);
}

typedef struct {
    const char *where;
} BenderGenHeapCtx;

static void bender_gen_heap_old_cb(BenderGCObject *h, void *vctx) {
    const char *where = ((BenderGenHeapCtx *) vctx)->where;
    int32_t fl = h->flags;
    if (!(fl & BENDER_MEM_OLD)) bender_gen_bits_fail(where, "an old-list object without OLD", h);
    if (fl & (BENDER_MEM_YOUNG | BENDER_MEM_AGED)) bender_gen_bits_fail(where, "an old object with YOUNG or AGED", h);
    /* A generational minor never stamps an old object; other collections
     * zero the stamps they leave at their exit (bender_gen_verify_unstamped). */
    if ((fl & BENDER_MEM_EPOCH_MASK) && bender_vm.gc_gen_minor)
        bender_gen_bits_fail(where, "an old object stamped by a generational minor", h);
    if (bender_gen_never_old(h)) bender_gen_bits_fail(where, "a never-old class with OLD", h);
}

void bender_gen_heap_verify(const char *where) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    size_t nfib = (NULL != ss) ? ss->fibers_count : 0;
    for (size_t pass = 0; pass <= nfib; pass++) {
        for (int k = 0; k < 3; k++) {
            BenderGCObject *head = (BenderGCObject *) (pass == nfib
                ? (k == 0 ? bender_vm.blocks : k == 1 ? bender_vm.string_blocks : bender_vm.weak_blocks)
                : ss->fibers[pass]->heap_lists[k]);
            for (BenderGCObject *m = head; NULL != m; m = m->data.next)
                bender_gen_check_unlisted_old(m, where, 0);
        }
    }
    bender_young_each(bender_gen_heap_young_cb, (void *) where);
    BenderGenHeapCtx hc = { where };
    bender_gen_old_foreach(bender_gen_heap_old_cb, &hc);
}

/* bender_env_detach found an old environment (design 2.3 item 5): only
 * offset == 0 environments are tenurable, and a detaching one has
 * offset > 0. Fatal under BENDER_HEAP_VERIFY. */
void bender_gen_env_detach_old(BenderGCObject *env) {
    if (!bender_heap_verify_on()) return;
    fprintf(stderr, "heap-verify(env-detach): detaching an old environment %p\n", (void *) env);
    abort();
}

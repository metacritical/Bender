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

/* AI-authored (C4, docs/internals/binary-trees-gap-design.md section 2.3 (a)):
 * the inline bump fast path for small GC objects.
 *
 * bender_gcalloc_fast serves exactly one route of the allocator: a running
 * fiber with no spawn-construction override, past its hybrid ("shy") page
 * threshold or strict, whose free list for the size class is empty (not
 * required for a young-eligible birth of a plain fiber, G4, whose cursor
 * has room) and whose own
 * nursery cursor page is young and has room. For that route it performs,
 * in the same order and with the same values, every store that
 * bender_slab_alloc's bump path and bender_gcalloc's header path perform
 * (gc_alloc.c and gc_barrier.c). Any other state returns NULL and the caller
 * takes the unchanged slow path (bender_gcalloc_slow), which owns page claims,
 * free-list pops, the shy and construction cursors, host births, fibers, the
 * large malloc path, the lazy slab-state creation and the init assert.
 *
 * The slow path consults no runtime switch on this route: the arena and lane
 * switches are read once when the slab state is created (which the fast path
 * requires to have happened), the strict trace only on a free-list pop, and
 * the heap and GC verifiers only inside collections. The compile-time hooks
 * on the route are mirrored (BENDER_ALLOC_COUNT) or disable the fast path
 * (BENDER_HEAP_FILE_CHECK); while the runtime work counters are on
 * (bender_native_work_counters), bender_gcalloc_inline skips it.
 * BENDER_GC_ALLOC_FAST=0 compiles it out for differential testing. */
#ifndef BENDER_GC_ALLOC_FAST_H
#define BENDER_GC_ALLOC_FAST_H

#ifndef BENDER_AMALG
#include "gc_internal.h"
#include "gc_young.h"
#endif

#ifndef BENDER_GC_ALLOC_FAST
#define BENDER_GC_ALLOC_FAST 1
#endif
#ifdef BENDER_HEAP_FILE_CHECK
/* The census check lives only in the slow path's filing step. */
#undef BENDER_GC_ALLOC_FAST
#define BENDER_GC_ALLOC_FAST 0
#endif

/* Test and scratch hook: counts fast-path hits. Empty by default. */
#ifndef BENDER_GC_ALLOC_FAST_HIT
#define BENDER_GC_ALLOC_FAST_HIT() ((void) 0)
#endif

#if defined(__GNUC__) || defined(__clang__)
#define BENDER_GC_ALLOC_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define BENDER_GC_ALLOC_UNLIKELY(x) (x)
#endif

/* bender_slab_class_for, spelled inline so a constant size folds to a
 * constant class at the call site. Same table, same first-fit answer. */
static inline int bender_gcalloc_fast_class(size_t size) {
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        if (size <= bender_slab_classes[i]) return i;
    }
    return -1;
}

/* `charge` is what the birth adds to the major trigger (next_collection);
 * ordinary births charge their requested size. Inline small arrays charge
 * what the equivalent classic array charged (array.c). */
/* AI-authored (records, records-design.md section 6): the body below takes
 * the slab class from the caller, so a record constructor can pass its
 * descriptor's cached class. Forced inline, so bender_gcalloc_fast_charge
 * (the only other caller) compiles to exactly the code it had before.
 * Precondition: 0 <= cls < BENDER_SLAB_NCLASSES, size fits class cls, and
 * type is not BENDER_MEMORY_FIBER. */
#if defined(__GNUC__) || defined(__clang__)
#define BENDER_GC_ALLOC_FORCE_INLINE static inline __attribute__((always_inline))
#elif defined(_MSC_VER)
#define BENDER_GC_ALLOC_FORCE_INLINE static __forceinline
#else
#define BENDER_GC_ALLOC_FORCE_INLINE static inline
#endif
BENDER_GC_ALLOC_FORCE_INLINE void *bender_gcalloc_fast_class_charge(enum BenderMemoryType type, int cls,
                                                                    size_t size, size_t charge) {
#if BENDER_GC_ALLOC_FAST
    (void) size; /* read only by the BENDER_ALLOC_COUNT hook */
#if BENDER_NURSERY_PAGES
    if (bender_np_routing()) return NULL;
#endif
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    BenderFiber *req = bender_vm.fiber;
    /* Host births, construction override, lazy state creation and the
     * init assert all stay on the slow path. */
    if (BENDER_GC_ALLOC_UNLIKELY(NULL == ss || NULL == req ||
                                 NULL != bender_vm.gc_alloc_ctx ||
                                 NULL == bender_vm.cache)) return NULL;
    /* bender_slab_alloc's free list for this requester must be empty (on
     * any route but the young one; see below), and its cursor choice must
     * be the requester's own nursery cursor: not
     * constructing (no override), and not shy (strict, or has earned a
     * page). */
    int strict = req->heap_strict;
    if (!strict && req->gc_total_bytes < (size_t) BENDER_SLAB_PAGE_SIZE) return NULL;
    size_t slot = bender_slab_classes[cls];
    /* AI-authored (nursery Step 1): a plain fiber keeps young pages in
     * nursery_cur for the young-eligible types and listed pages in
     * nursery_cur_listed for the rest; every other fiber keeps listed pages
     * in nursery_cur. The type test folds away for a constant type. */
    BenderSlabPage *page;
#if BENDER_GC_YOUNG
    int young = 0;
    if (bender_young_fiber_plain(ss, req)) {
        if (bender_young_type_ok((int) type)) {
            young = 1;
            page = req->nursery_cur[cls];
        } else {
            page = req->nursery_cur_listed[cls];
        }
    } else
#endif
    page = req->nursery_cur[cls];
    /* G4: the young route bumps on a cursor with room regardless of holes
     * (gc_young.h, BENDER_GC_YOUNG_BUMP_FIRST; the room test follows); every
     * other route pops a hole first, so a non-empty class list sends it to
     * the slow path. */
#if BENDER_GC_YOUNG && BENDER_GC_YOUNG_BUMP_FIRST
    if (!young)
#endif
    {
        BenderGCObject *freehead = strict ? ss->strict_free[cls] : ss->young_free[cls];
        if (NULL != freehead) return NULL;
    }
    if (BENDER_GC_ALLOC_UNLIKELY(NULL == page || page->age >= BENDER_SLAB_OLD_AGE ||
                                 (size_t) page->bump + slot > (size_t) BENDER_SLAB_USABLE)) {
        return NULL;
    }
#if BENDER_GC_YOUNG
    /* A young-flagged fiber whose cursor is not a young page: the slow path decides. */
    if (BENDER_GC_ALLOC_UNLIKELY(young && BENDER_PAGE_YOUNG != page->kind)) return NULL;
#endif
    /* A strict requester whose cursor page went mixed (another owner reused
     * one of its slots) must not bump there: its objects would lose the
     * isolated bit. The slow path decides (the strict-slot fix makes it
     * claim a fresh page). */
    if (BENDER_GC_ALLOC_UNLIKELY(strict && page->mixed)) return NULL;
#if BENDER_GC_YOUNG
    if (!young)
#endif
    BENDER_YOUNG_VERIFY_LISTED_BUMP(req, page);
    BENDER_GC_ALLOC_FAST_HIT();
    /* bender_slab_alloc's bump. */
    BenderGCObject *mem = (BenderGCObject *) ((char *) BENDER_SLAB_SLOTS(page) + page->bump);
    BENDER_SLAB_UNPOISON(mem, slot);
    page->bump += (int32_t) slot;
#if BENDER_GC_YOUNG
    if (!young)
#endif
    page->live++;
    req->gc_nursery_bytes += slot;
    req->gc_total_bytes += slot;
    /* The global young-bytes rule with req == bender_vm.fiber. */
    if (NULL == req->proc) {
        bender_vm.gc_young_bytes += slot;
    }
    /* bender_gcalloc's header path. The work counters count here only in a
     * BENDER_ALLOC_COUNT build; otherwise a counted allocation never comes
     * here (bender_gcalloc_inline). */
#ifdef BENDER_ALLOC_COUNT
    BENDER_WORK_ALLOC(size);
    if (type == BENDER_MEMORY_BUFFER) bender_vm.alloc_count_buffers++;
#endif
    mem->flags = type;
#ifndef BENDER_NURSERY_TEST_FAST_WEAK
    BN_WEAK_BIRTH(type);
#endif
    if (!page->mixed && page->isolated) {
        mem->flags |= BENDER_MEM_ISOLATED;
    }
    bender_vm.next_collection += charge; BENDER_PRESSURE_CHARGE(charge);
#if BENDER_GC_YOUNG
    if (young) {
        /* Unlisted birth: the header bit and a NULL link, no list entry. */
        mem->flags |= BENDER_MEM_YOUNG;
        mem->data.next = NULL;
        bender_vm.block_count++;
        return (void *) mem;
    }
#endif
    int kind;
    if (type == BENDER_MEMORY_STRING || type == BENDER_MEMORY_SYMBOL) {
        kind = 1;
    } else if (type < BENDER_MEMORY_TABLE_WEAKK) {
        kind = 0;
    } else {
        kind = 2;
    }
    BenderGCObject **head = (BenderGCObject **) &req->heap_lists[kind];
    mem->data.next = *head;
    *head = mem;
    bender_vm.block_count++;
    return (void *) mem;
#else
    (void) type;
    (void) cls;
    (void) size;
    (void) charge;
    return NULL;
#endif
}

BENDER_GC_ALLOC_FORCE_INLINE void *bender_gcalloc_fast_charge(enum BenderMemoryType type, size_t size, size_t charge) {
#if BENDER_GC_ALLOC_FAST
#if BENDER_NURSERY_PAGES
    if (bender_np_routing()) return NULL;
#endif
    int cls = bender_gcalloc_fast_class(size);
    /* Large path, and fibers (always filed on the global lists). */
    if (cls < 0 || type == BENDER_MEMORY_FIBER) return NULL;
    return bender_gcalloc_fast_class_charge(type, cls, size, charge);
#else
    (void) type;
    (void) size;
    (void) charge;
    return NULL;
#endif
}

BENDER_GC_ALLOC_FORCE_INLINE void *bender_gcalloc_fast(enum BenderMemoryType type, size_t size) {
    return bender_gcalloc_fast_charge(type, size, size);
}

/* The inline entry for the hottest constructors (array, tuple, table). */
static inline void *bender_gcalloc_inline(enum BenderMemoryType type, size_t size) {
#ifdef BENDER_NATIVE_V2_TEST
    bender_native_v2_test_effect();
#endif
    /* AI-authored (P3h): while the runtime work counters are on, every
     * allocation takes the slow path, which counts it. Keeping the check out
     * of bender_gcalloc_fast keeps that function exactly as without
     * executors, which the inliner then treats alike (a check inside it cost
     * the inlining at about 200 call sites). */
    if (BENDER_GC_ALLOC_UNLIKELY(BENDER_WORK_COUNTING_FAST())) return bender_gcalloc_slow(type, size);
    void *mem = bender_gcalloc_fast(type, size);
    if (BENDER_GC_ALLOC_UNLIKELY(NULL == mem)) mem = bender_gcalloc_slow(type, size);
    return mem;
}

/* As bender_gcalloc_inline, with an explicit major-trigger charge. */
static inline void *bender_gcalloc_inline_charge(enum BenderMemoryType type, size_t size, size_t charge) {
#ifdef BENDER_NATIVE_V2_TEST
    bender_native_v2_test_effect();
#endif
    if (BENDER_GC_ALLOC_UNLIKELY(BENDER_WORK_COUNTING_FAST())) return bender_gcalloc_slow_charge(type, size, charge);
    void *mem = bender_gcalloc_fast_charge(type, size, charge);
    if (BENDER_GC_ALLOC_UNLIKELY(NULL == mem)) mem = bender_gcalloc_slow_charge(type, size, charge);
    return mem;
}

#endif

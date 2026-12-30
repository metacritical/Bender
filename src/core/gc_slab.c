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


/* AI-authored module split: the slab storage model. The size-class table, the
 * owner-bucket teardown, the arena switch, the per-VM slab state, the page
 * allocator and its directory (hash, lookup, grow, insert), the hot
 * page-for-pointer probe, and the G1c lane pages. Moved verbatim from
 * src/core/gc.c (behavior-preserving refactor); see
 * docs/internals/gc-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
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

#ifdef BENDER_WINDOWS
#include <malloc.h>
#endif

/* Erlang-parity messaging fix: free every chain node + its data array
 * in the owner-bucket table, then the table itself. Used at both VM
 * clear and major-reset (buckets carry no rollback semantics of
 * their own, see the BenderSlabState.xfb_buckets comment -- safe to
 * drop entirely at either point, same as xfb_count=0 is). */

BENDERGC_PRIVATE void bender_xfb_buckets_free(BenderSlabState *ss) {
    if (NULL == ss->xfb_buckets) return;
    for (size_t b = 0; b < BENDER_XFB_NBUCKETS; b++) {
        struct BenderXfbBucketNode *node = ss->xfb_buckets[b];
        while (NULL != node) {
            struct BenderXfbBucketNode *next = node->next;
            bender_free(node->data);
            bender_free(node);
            node = next;
        }
    }
    bender_free(ss->xfb_buckets);
    ss->xfb_buckets = NULL;
}

/* Arena switch. BENDER_GC_ARENA=1 forces the arena on (under
 * AddressSanitizer with slab slot poisoning, make asan-arena), =0 keeps
 * every slab page on the posix_memalign + hash-directory path. Unset or
 * empty takes the platform default: ON on macOS, where G1b's trim path is
 * built and measured (bench/results/g1b-trim/README.md); OFF on Linux,
 * Windows and everything else until their trim paths are tested, and OFF in
 * AddressSanitizer builds, whose allocator should see every page. */
BENDERGC_PRIVATE int bender_gc_arena_wanted(void) {
    if (!bender_arena_compiled()) return 0;
    const char *e = getenv("BENDER_GC_ARENA");
    if (NULL != e && 0 == strcmp(e, "1")) return 1;
    if (NULL != e && '\0' != e[0]) return 0;
#if defined(__APPLE__) && !defined(BENDER_ARENA_ASAN)
    return 1;
#else
    return 0;
#endif
}

BENDER_HOT BENDERGC_PRIVATE BenderSlabState *bender_slab_state(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) {
        ss = bender_malloc(sizeof(BenderSlabState));
        if (NULL == ss) {
            BENDER_OUT_OF_MEMORY;
        }
        memset(ss, 0, sizeof(BenderSlabState));
        bender_vm.slab_state = ss; BENDER_NP_INIT_SWITCH(ss);
        bender_young_init(ss); /* AI-authored (nursery Step 1) */
        const char *lp = getenv("BENDER_LANE_PAGES");
        ss->lane_pages_on = !lp || strcmp(lp, "0");
        /* G1a: reserve this VM's arena at its first page claim (inside
         * bender_init), so a VM that never allocates reserves nothing. */
        if (bender_gc_arena_wanted() &&
                bender_arena_init(&ss->arena, bender_arena_want(bender_vm.lane_id > 0))) {
            ss->arena_on = 1;
        }
    }
    return ss;
}

/* Size class for a total object size, or -1 for the malloc large path. */
BENDERGC_PRIVATE int bender_slab_class_for(size_t size) {
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        if (size <= bender_slab_classes[i]) return i;
    }
    return -1;
}

BENDERGC_PRIVATE void *bender_slab_page_alloc(BenderSlabState *ss) {
    /* G1a: carve from the arena while it has room; a NULL (reservation
     * exhausted, or the OS refused a commit) falls back to the malloc page
     * below, which joins the hash directory. */
    if (ss->arena_on) {
        void *ap = bender_arena_page(&ss->arena);
        if (NULL != ap) return ap;
    }
#ifdef BENDER_WINDOWS
    return _aligned_malloc(BENDER_SLAB_PAGE_SIZE, BENDER_SLAB_PAGE_SIZE);
#else
    void *p = NULL;
    if (posix_memalign(&p, BENDER_SLAB_PAGE_SIZE, BENDER_SLAB_PAGE_SIZE) != 0) {
        return NULL;
    }
    return p;
#endif
}

BENDERGC_PRIVATE void bender_slab_page_free(BenderSlabState *ss, void *page) { BENDER_NP_REMOVE(ss, page);
    /* Arena pages are released with the whole reservation at teardown. */
    if (BENDER_SLAB_IN_ARENA(ss, page)) return;
#ifdef BENDER_WINDOWS
    _aligned_free(page);
#else
    bender_free(page);
#endif
}

/* Page owning ptr, or NULL (malloc-backed large object, a stack object,
 * or foreign memory -- all treated as old). Membership is established by
 * an open-addressed hash probe over the live-page table first, so the
 * header probe below only ever reads our own mapped pages; the magic +
 * bounds checks then keep the mapping exact.
 *
 * This table was a SORTED ARRAY with binary search until the 4 KB page
 * experiment exposed why that is the wrong shape. Page count scales with
 * heap size / page size, so a smaller page silently multiplied the cost
 * of EVERY object-leaf query -- owner, age, and the write barrier -- by
 * deepening the search, and every claim paid an O(n) insertion memmove.
 * A game holding a few hundred MB therefore ran progressively slower the
 * longer it played, which read as the GC "getting stuck".
 *
 * The table is now a grow-only open-addressed pointer set: O(1) expected
 * lookup and insert regardless of heap size, so page size is once again
 * purely a memory trade and not a speed one. Growth is amortized (capacity
 * doubles, and a rehash is a linear pass with no free/realloc per entry).
 * Listed pages are released en-masse at clear. AI-authored (G1 follow-up):
 * a young fallback page past the reserve cap is removed individually
 * (bender_slab_dir_remove), by backward-shift deletion, so the table still
 * needs no tombstones; an empty slot is simply NULL. */
#define BENDER_SLAB_DIR_EMPTY ((BenderSlabPage *) NULL)
#define BENDER_SLAB_DIR_MINCAP 64u

/* Multiplicative mix: page bases are page-aligned, so the low bits are
 * constant and must be discarded before they dominate the bucket index. */
BENDERGC_PRIVATE size_t bender_slab_dir_hash(uintptr_t base) {
    uint64_t h = (uint64_t) (base >> 12);
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdULL;
    h ^= h >> 33;
    h *= 0xc4ceb9fe1a85ec53ULL;
    h ^= h >> 33;
    return (size_t) h;
}

BENDERGC_PRIVATE BenderSlabPage *bender_slab_dir_lookup(BenderSlabState *ss, uintptr_t base) {
    size_t mask = (size_t) ss->dir_cap - 1;
    size_t i = bender_slab_dir_hash(base) & mask;
    for (;;) {
        BenderSlabPage *slot = ss->dir[i];
        if (NULL == slot) return NULL;                 /* empty: absent */
        if ((uintptr_t) slot == base) return slot;
        i = (i + 1) & mask;                            /* linear probe */
    }
}

/* Rehash into ncap (a power of two >= dir_count). Returns 0 on OOM, in
 * which case the old table is untouched. Raw allocation only. */
BENDERGC_PRIVATE int bender_slab_dir_grow(BenderSlabState *ss, size_t ncap) {
    BenderSlabPage **ntab = bender_calloc(ncap, sizeof(BenderSlabPage *));
    size_t i;
    if (NULL == ntab) return 0;
    for (i = 0; i < ss->dir_cap; i++) {
        BenderSlabPage *page = ss->dir[i];
        if (NULL == page) continue;
        {
            size_t mask = ncap - 1;
            size_t j = bender_slab_dir_hash((uintptr_t) page) & mask;
            while (NULL != ntab[j]) j = (j + 1) & mask;
            ntab[j] = page;
        }
    }
    bender_free(ss->dir);
    ss->dir = ntab;
    ss->dir_cap = ncap;
    return 1;
}

/* Insert a page into the table. Returns 0 on OOM (caller must drop the
 * page). Raw allocation only. */
BENDERGC_PRIVATE int bender_slab_dir_insert(BenderSlabPage *page) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    uintptr_t base = (uintptr_t) page;
    /* Keep load factor <= 1/2 so probe chains stay short. */
    if (0 == ss->dir_cap) {
        if (!bender_slab_dir_grow(ss, BENDER_SLAB_DIR_MINCAP)) return 0;
    } else if ((ss->dir_count + 1) * 2 > ss->dir_cap) {
        if (!bender_slab_dir_grow(ss, ss->dir_cap * 2)) return 0;
    }
    {
        size_t mask = (size_t) ss->dir_cap - 1;
        size_t i = bender_slab_dir_hash(base) & mask;
        while (NULL != ss->dir[i]) {
            /* Identical insert would only happen on a double-claim bug;
             * treat it as success so the caller keeps one entry. */
            if ((uintptr_t) ss->dir[i] == base) return 1;
            i = (i + 1) & mask;
        }
        ss->dir[i] = page;
    }
    ss->dir_count++;
    return 1;
}

/* Remove a page from the table (linear-probe backward-shift deletion: every
 * later entry of the probe run whose home slot is not cyclically in (hole,
 * entry] moves into the hole). Returns 0 when the page is absent. */
BENDERGC_PRIVATE int bender_slab_dir_remove(BenderSlabPage *page) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || 0 == ss->dir_cap) return 0;
    size_t mask = (size_t) ss->dir_cap - 1;
    size_t i = bender_slab_dir_hash((uintptr_t) page) & mask;
    while (ss->dir[i] != page) {
        if (NULL == ss->dir[i]) return 0;
        i = (i + 1) & mask;
    }
    for (size_t j = (i + 1) & mask; NULL != ss->dir[j]; j = (j + 1) & mask) {
        size_t k = bender_slab_dir_hash((uintptr_t) ss->dir[j]) & mask;
        int stays = (i <= j) ? (i < k && k <= j) : (i < k || k <= j);
        if (stays) continue;
        ss->dir[i] = ss->dir[j];
        i = j;
    }
    ss->dir[i] = NULL;
    ss->dir_count--;
    return 1;
}

BENDER_HOT BENDERGC_PRIVATE BenderSlabPage *bender_slab_page_for(void *ptr) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    BenderSlabPage *page;
    uintptr_t base;
    if (NULL == ss) return NULL;
    base = (uintptr_t) ptr & BENDER_SLAB_PAGE_MASK;
    if (BENDER_SLAB_IN_ARENA(ss, ptr)) {
        /* G1a: membership by address. Every page below hw was handed out
         * as a slab page and stays committed, so the header read is safe;
         * the checks below keep the answer exact. */
        page = (BenderSlabPage *) base;
        /* Raw pool bytes may imitate slab magic. Never read their header;
         * handed-back/trimmed pages may be inaccessible on Windows. */
        if (bender_arena_page_is_pool(&ss->arena, page) ||
                bender_arena_page_is_free(&ss->arena, page)) return NULL;
#ifdef BENDER_WINDOWS
        /* G1b: a trimmed unit is decommitted on Windows; its header read
         * would fault (POSIX trims keep the range readable, zero-filled). */
        if (ss->arena.trimmed_units > 0 &&
                bender_arena_page_is_trimmed(&ss->arena, page)) return NULL;
#endif
    } else {
        /* Fallback pages (arena off, refused or full): the hash directory,
         * consulted only when it has entries. */
        if (0 == ss->dir_count) return NULL;
        page = bender_slab_dir_lookup(ss, base);
        if (NULL == page) return NULL;
    }
    if (page->magic != BENDER_SLAB_MAGIC) return NULL;
    if (page->class_index < 0 || page->class_index >= BENDER_SLAB_NCLASSES) return NULL;
    if (page->bump < 0 || (size_t) page->bump > (size_t) BENDER_SLAB_USABLE) return NULL;
    if ((char *) ptr < (char *) BENDER_SLAB_SLOTS(page)) return NULL;
    if ((char *) ptr >= (char *) base + BENDER_SLAB_PAGE_SIZE) return NULL;
    return page;
}

/* G1c raw pages share the arena free/trim set but NEVER a slab class,
 * directory or freelist. Side ownership is installed before returning. */
void *bender_lane_page_get(size_t n, int flags) {
    if (!n || n > SIZE_MAX / BENDER_ARENA_PAGE) return NULL;
    BenderSlabState *ss = bender_slab_state();
    void *p = ss->arena_on ? bender_arena_pages(&ss->arena, n) : NULL;
    if (p && !bender_arena_pool_claim(&ss->arena, p, n)) {
        for (size_t i = 0; i < n; i++)
            (void) bender_arena_page_put(&ss->arena, (char *) p + i * BENDER_ARENA_PAGE);
        p = NULL;
    }
    if (p) {
        ss->pool_stats.arena_pages += n;
        BENDER_SLAB_UNPOISON(p, n * BENDER_ARENA_PAGE);
    } else {
#ifdef BENDER_WINDOWS
        p = _aligned_malloc(n * BENDER_ARENA_PAGE, BENDER_ARENA_PAGE);
#else
        if (posix_memalign(&p, BENDER_ARENA_PAGE, n * BENDER_ARENA_PAGE)) p = NULL;
#endif
        if (!p) return NULL;
        ss->pool_stats.fallback_pages += n;
    }
    BenderLaneRun *r = bender_malloc(sizeof(*r));
    if (!r) BENDER_OUT_OF_MEMORY;
    r->base = p; r->pages = n; r->next = ss->pool_runs; r->prev = NULL;
    if (r->next) r->next->prev = r;
    ss->pool_runs = r;
    size_t bucket = ((uintptr_t) p >> 12) % 1024;
    r->hash_next = ss->pool_hash[bucket];
    ss->pool_hash[bucket] = r;
    ss->pool_stats.pages += n;
    ss->pool_stats.gets++;
    if (flags & BENDER_LPG_ZERO) memset(p, 0, n * BENDER_ARENA_PAGE);
    else *(uint32_t *) p = BENDER_POOL_MAGIC;
    return p;
}

void bender_lane_page_put(void *p, size_t n) {
    if (!p) return;
    BenderSlabState *ss = bender_slab_state();
    size_t bucket = ((uintptr_t) p >> 12) % 1024;
    BenderLaneRun **link = &ss->pool_hash[bucket];
    while (*link && (*link)->base != p) link = &(*link)->hash_next;
    if (!*link || (*link)->pages != n) abort();
    BenderLaneRun *run = *link;
    *link = run->hash_next;
    if (run->next) run->next->prev = run->prev;
    if (run->prev) run->prev->next = run->next;
    else ss->pool_runs = run->next;
    bender_free(run);
    if (!n || n > ss->pool_stats.pages) abort();
    ss->pool_stats.pages -= n;
    ss->pool_stats.puts++;
    if (BENDER_SLAB_IN_ARENA(ss, p)) {
        ss->pool_stats.arena_pages -= n;
        BENDER_SLAB_UNPOISON(p, n * BENDER_ARENA_PAGE);
        memset(p, 0, sizeof(uint32_t));
        bender_arena_pool_put(&ss->arena, p, n);
    } else {
        ss->pool_stats.fallback_pages -= n;
#ifdef BENDER_WINDOWS
        _aligned_free(p);
#else
        bender_free(p);
#endif
    }
}

size_t bender_lane_page_stats(BenderLanePageStats *out) {
    BenderSlabState *ss = bender_slab_state();
    *out = ss->pool_stats;
    return out->pages;
}

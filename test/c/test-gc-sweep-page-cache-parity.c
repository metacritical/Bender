/* AI-authored parity test for the e1 sweep and drain page cache
 * (BenderSweepPageCache, src/core/gc_internal.h;
 * docs/internals/gc-sweep-drain-design.md §4).
 *
 * Built from the same amalgamation once with the cache (default) and once
 * with -DBENDER_GC_SWEEP_PAGE_CACHE=0, which looks every page up again. Both
 * binaries run one deterministic script and print, after every collection,
 * block_count, the quarantine in order, every slab page's state (live, age,
 * bump, owner, mixed, isolated, cursor) and every free list (young, old,
 * strict) slot by slot. `make test-gc-sweep-page-cache-parity` requires the
 * transcripts to be byte-identical, also under BENDER_HEAP_VERIFY=1 and with
 * the arena off.
 *
 * The script reaches every cached query: the free filter of global minors,
 * of scoped minors (only_owner) and of a strict proc fiber's minor, the
 * string heap's immediate free in minors and majors, and the major's drain.
 * Allocations interleave size classes so consecutive list entries alternate
 * pages (cache misses), mix in large-path objects (NULL pages, never
 * cached), and include an abstract whose finalizer allocates during the
 * drain (bump grows on a page being drained).
 *
 * A second pair is built with -DBENDER_GC_SWEEP_PAGE_COUNT. Page queries are
 * printed (equal in both builds); real lookups go to stderr. On a list of
 * contiguous objects the cached build must make at most 5% of the lookups;
 * the uncached one makes exactly one per query. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include SWEEP_PAGE_CACHE_AMALGAMATION

/* Page identity as a first-seen ordinal: addresses differ between runs. */
#define PAGE_HASH 65536
static uintptr_t page_keys[PAGE_HASH];
static int page_vals[PAGE_HASH];
static int page_count;
static int page_ordinal(uintptr_t base) {
    size_t i = (size_t) ((base >> 12) * 2654435761u) & (PAGE_HASH - 1);
    while (0 != page_keys[i]) {
        if (page_keys[i] == base) return page_vals[i];
        i = (i + 1) & (PAGE_HASH - 1);
    }
    assert(page_count < PAGE_HASH / 2);
    page_keys[i] = base;
    page_vals[i] = page_count;
    return page_count++;
}

/* A slot as page ordinal and slot index, or L for a large-path object. The
 * address alone decides, with no lookup of our own: free-list slots are slab
 * slots by construction, and quarantined objects are checked against the
 * slab's own answer. */
static void print_slot(BenderGCObject *o, int large) {
    if (large) {
        printf(" L");
        return;
    }
    uintptr_t base = (uintptr_t) o & BENDER_SLAB_PAGE_MASK;
    BenderSlabPage *pg = (BenderSlabPage *) base;
    size_t off = (size_t) ((char *) o - (char *) BENDER_SLAB_SLOTS(pg));
    printf(" %d.%zu", page_ordinal(base), off / bender_slab_classes[pg->class_index]);
}

static void dump(const char *tag) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    printf("== %s blocks=%zu quarantine=%zu\n", tag, bender_vm.block_count,
           bender_vm.gc_quarantine_count);
    for (int k = 0; k < 3; k++) {
        printf("q%d:", k);
        for (BenderGCObject *o = bender_vm.gc_quarantine[k]; NULL != o; o = o->data.next)
            print_slot(o, NULL == bender_slab_page_for(o));
        printf("\n");
    }
    for (int cls = 0; cls < BENDER_SLAB_NCLASSES; cls++) {
        for (BenderSlabPage *p = ss->pages[cls]; NULL != p; p = p->next)
            printf("page %d cls=%d live=%d age=%d bump=%d owner=%u mixed=%d iso=%d cursor=%d\n",
                   page_ordinal((uintptr_t) p), cls, p->live, p->age, p->bump, p->owner,
                   p->mixed, p->isolated, p->cursor);
        BenderGCObject *lists[3] = {ss->young_free[cls], ss->old_free[cls], ss->strict_free[cls]};
        const char *names[3] = {"young", "old", "strict"};
        for (int l = 0; l < 3; l++) {
            printf("%s[%d]:", names[l], cls);
            for (BenderGCObject *o = lists[l]; NULL != o; o = o->data.next) print_slot(o, 0);
            printf("\n");
        }
    }
#ifdef BENDER_GC_SWEEP_PAGE_COUNT
    printf("queries=%llu\n", (unsigned long long) bender_gc_sweep_page_queries);
    fprintf(stderr, "%s: queries=%llu lookups=%llu\n", tag,
            (unsigned long long) bender_gc_sweep_page_queries,
            (unsigned long long) bender_gc_sweep_page_lookups);
#endif
}

/* An abstract whose finalizer allocates during the drain. */
static int finalized;
static int alloc_on_gc(void *p, size_t len) {
    (void) p;
    (void) len;
    finalized++;
    (void) bender_array(2);
    (void) bender_table(1);
    return 0;
}
static const BenderAbstractType alloc_type = {"test/sweep-page-cache", alloc_on_gc, NULL, BENDER_ATEND_GCMARK};

/* Survivors, one rooted array per allocating context (host, plain, proc,
 * strict): a strict proc's values may not escape to a shared container. */
static BenderArray *keeps[4];
static BenderArray *keep;

/* One allocation of the i-th kind in a rotation over size classes and the
 * large path; every `stride`-th survives through `keep`. */
static void alloc_one(int i, int stride) {
    Bender v;
    char buf[700];
    memset(buf, 'a' + (i % 26), sizeof(buf));
    switch (i % 9) {
        case 0: v = bender_wrap_array(bender_array(i % 5)); break;
        case 1: v = bender_wrap_table(bender_table(i % 7)); break;
        case 2: {
            /* Distinct contents: interning must not merge them. */
            int32_t n = 8 + (i % 40);
            snprintf(buf, sizeof(buf), "s%d-", i);
            buf[strlen(buf)] = 'x';
            v = bender_wrap_string(bender_string((const uint8_t *) buf, n));
            break;
        }
        case 3: {
            int32_t n = (i * 7) % 70; /* classes 0..7 and the large path */
            Bender *t = bender_tuple_begin(n);
            for (int32_t k = 0; k < n; k++) t[k] = bender_wrap_number(k);
            v = bender_wrap_tuple(bender_tuple_end(t));
            break;
        }
        case 4: v = bender_wrap_buffer(bender_buffer(i % 50)); break;
        case 5: {
            /* Large-path string (NULL page on the string heap). */
            snprintf(buf, sizeof(buf), "L%d-", i);
            buf[strlen(buf)] = 'y';
            v = bender_wrap_string(bender_string((const uint8_t *) buf, 600));
            break;
        }
        case 6: v = bender_wrap_abstract(bender_abstract(&alloc_type, (size_t) (8 + i % 300))); break;
        case 7: v = bender_wrap_array(bender_array_weak(1)); break;
        default: v = bender_wrap_array(bender_array(0)); break;
    }
    if (0 == i % stride) bender_array_push(keep, v);
}

static void phase(int n, int stride) {
    for (int i = 0; i < n; i++) alloc_one(i, stride);
}

static BenderFiber *new_fiber(BenderFunction *fn, int with_proc, int strict) {
    BenderFiber *f = bender_fiber(fn, 16, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    if (with_proc) {
        BenderProcess *p = bender_abstract(&bender_proc_type, sizeof(BenderProcess));
        memset(p, 0, sizeof(*p));
        p->exit_reason = bender_wrap_nil();
        p->fiber = f;
        bender_gcroot(bender_wrap_abstract(p));
        f->proc = p;
    }
    if (strict) {
        /* What proc.c does for a spawn-isolated child before it runs. */
        f->heap_strict = 1;
        bender_vm.heap_strict_live = 1;
    }
    return f;
}

#ifdef BENDER_GC_SWEEP_PAGE_COUNT
/* Contiguous dead arrays: the cached build must look up at most 5% of the
 * pages the uncached one does, which looks up every query. */
static void check_contiguous(const char *tag, uint64_t q0, uint64_t l0) {
    uint64_t q = bender_gc_sweep_page_queries - q0, l = bender_gc_sweep_page_lookups - l0;
    fprintf(stderr, "%s: contiguous queries=%llu lookups=%llu\n", tag,
            (unsigned long long) q, (unsigned long long) l);
    assert(q >= 10000);
#if BENDER_GC_SWEEP_PAGE_CACHE
    assert(l * 20 <= q);
#else
    assert(l == q);
#endif
}
#endif

int main(void) {
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender value;
    assert(0 == bender_dostring(env, "(fn [] nil)", "sweep-page-cache-parity", &value));
    bender_gcroot(value);
    BenderFunction *fn = bender_unwrap_function(value);
    BenderFiber *saved_fiber = bender_vm.fiber;
    BenderFiber *saved_ctx = bender_vm.gc_alloc_ctx;
    bender_vm.fiber = NULL;
    bender_vm.gc_alloc_ctx = NULL;
    keeps[0] = keep = bender_array(0);
    bender_gcroot(bender_wrap_array(keep));
    bender_collect();
    dump("start");

    /* Host births: global minors free young host garbage (filter lookups,
     * string frees), then a major drains everything. */
    phase(6000, 11);
    bender_collect_minor();
    dump("host-minor");
    phase(6000, 13);
    bender_collect();
    dump("host-major");

    /* Fiber births: scoped minors (only_owner) over a plain fiber, a proc
     * fiber and a strict proc fiber (strict_free filing on drain). */
    BenderFiber *a = new_fiber(fn, 0, 0);
    BenderFiber *p = new_fiber(fn, 1, 0);
    BenderFiber *s = new_fiber(fn, 1, 1);
    BenderFiber *who[3] = {a, p, s};
    const char *names[3] = {"plain", "proc", "strict"};
    for (int w = 0; w < 3; w++) {
        bender_vm.fiber = who[w];
        keeps[w + 1] = bender_array(0);
        bender_gcroot(bender_wrap_array(keeps[w + 1]));
    }
    bender_vm.fiber = NULL;
    for (int round = 0; round < 3; round++) {
        for (int w = 0; w < 3; w++) {
            char tag[64];
            bender_vm.fiber = who[w];
            keep = keeps[w + 1];
            phase(4000, 7 + w);
            bender_vm.fiber = NULL;
            bender_collect_fiber_minor(who[w]);
            snprintf(tag, sizeof(tag), "%s-scoped-%d", names[w], round);
            dump(tag);
        }
        bender_collect_minor();
        dump("global-minor");
        if (1 == round) {
            /* Pages age old: a later minor must float them. */
            for (int k = 0; k < BENDER_SLAB_OLD_AGE; k++) bender_collect_minor();
            dump("aged");
        }
        bender_collect();
        dump("major");
    }

    /* Drop the survivors: the next major drains every page. */
    for (int k = 0; k < 4; k++) bender_array_setcount(keeps[k], 0);
    bender_collect();
    dump("drop-major");

#ifdef BENDER_GC_SWEEP_PAGE_COUNT
    {
        /* Contiguous host arrays dying at a major: one drain query each.
         * Empty the class-0 free lists first (those slots stay live), so
         * the measured arrays bump-claim consecutive slots. A major first
         * drains what the finalizers allocated at the last drain. */
        bender_collect();
        BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
        while (NULL != ss->young_free[0] || NULL != ss->old_free[0])
            bender_array_push(keeps[0], bender_wrap_array(bender_array(0)));
        uint64_t q0 = bender_gc_sweep_page_queries, l0 = bender_gc_sweep_page_lookups;
        for (int i = 0; i < 20000; i++) (void) bender_array(0);
        bender_collect();
        check_contiguous("major-drain", q0, l0);
        /* Contiguous fiber arrays dying at a scoped minor: one filter query
         * each (they quarantine; the next major drains them). */
        /* AI-authored (nursery Step 1): arrays born in free-list holes are
         * listed and cost one filter query each, as before; arrays born on
         * young pages are reset page by page and cost none, so the contiguous
         * check applies only when no young page was reset by this minor. */
        BenderSlabState *yss = (BenderSlabState *) bender_vm.slab_state;
        size_t resets0 = yss->young_resets;
        bender_vm.fiber = a;
        for (int i = 0; i < 20000; i++) (void) bender_array(0);
        bender_vm.fiber = NULL;
        q0 = bender_gc_sweep_page_queries;
        l0 = bender_gc_sweep_page_lookups;
        bender_collect_fiber_minor(a);
        if (yss->young_resets > resets0) {
            fprintf(stderr, "scoped-filter: young pages reset=%zu queries=%llu\n",
                    yss->young_resets - resets0, (unsigned long long) (bender_gc_sweep_page_queries - q0));
            assert(bender_gc_sweep_page_queries - q0 < 20000);
        } else {
            check_contiguous("scoped-filter", q0, l0);
        }
        bender_collect();
        dump("count-major");
    }
#endif

    printf("finalized=%d pages=%d\n", finalized, page_count);
    bender_vm.fiber = saved_fiber;
    bender_vm.gc_alloc_ctx = saved_ctx;
    bender_collect();
    if (bender_heap_verify_on()) bender_heap_verify("sweep-page-cache-parity");
    bender_deinit();
    return 0;
}

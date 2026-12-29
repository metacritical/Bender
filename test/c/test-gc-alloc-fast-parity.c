/* AI-authored C4 parity test for the inline bump fast path (src/core/gc_alloc_fast.h).
 *
 * Built twice from the same amalgamation, once with the fast path
 * (default) and once with -DBENDER_GC_ALLOC_FAST=0, which sends every
 * allocation down the unchanged slow path. Both binaries run one
 * deterministic allocation script and print, for every allocation, the
 * object header, its list filing, its page's state and the deltas of every
 * allocation counter. `make test-gc-alloc-fast-parity` requires the two
 * transcripts to be byte-identical.
 *
 * The script visits every route the allocator has: host births, a fresh
 * fiber below its shy threshold, then on its own nursery cursor across page
 * boundaries, a proc fiber (no global young bytes), a spawn-construction
 * override, a strict fiber, free-list reuse after a major, a live strict
 * fiber whose cursor page another fiber made mixed (its births must keep
 * BENDER_MEM_ISOLATED on both paths), plain and strict cursor pages aged
 * old by minors, and the large malloc path, through the inline constructors (array, tuple, table) and the
 * out-of-line ones (string, buffer, abstract, fiber).
 *
 * A second pair is built with -DBENDER_ALLOC_COUNT, which compiles in the
 * work counters and the buffer count on every build mode.
 *
 * Fast-path hits go to stderr only (they differ by construction). The
 * fast build must take no hit on the host and construction phases and some
 * hits on the fiber phases; the slow build must take none. */
/* Enable the amalgamation's POSIX interfaces before libc freezes its feature set. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long long fast_hits;
#define BENDER_GC_ALLOC_FAST_HIT() (++fast_hits)
#include GC_ALLOC_FAST_AMALGAMATION

static int abstract_gc(void *p, size_t len) {
    (void) p;
    (void) len;
    return 0;
}
static const BenderAbstractType parity_type = {"test/alloc-fast-parity", abstract_gc, NULL, BENDER_ATEND_GCMARK};

/* Page identity as a first-seen ordinal: addresses differ between runs. */
#define MAX_PAGES 4096
static BenderSlabPage *seen_pages[MAX_PAGES];
static int seen_count;
static int page_ordinal(BenderSlabPage *p) {
    for (int i = 0; i < seen_count; i++)
        if (seen_pages[i] == p) return i;
    assert(seen_count < MAX_PAGES);
    seen_pages[seen_count] = p;
    return seen_count++;
}

typedef struct {
    size_t blocks, next_collection, young, nursery, total;
    uint64_t work_allocs, work_bytes, buffers;
} Snap;

static Snap snap(BenderFiber *f) {
    Snap s;
    s.blocks = bender_vm.block_count;
    s.next_collection = bender_vm.next_collection;
    s.young = bender_vm.gc_young_bytes;
    s.nursery = NULL != f ? f->gc_nursery_bytes : 0;
    s.total = NULL != f ? f->gc_total_bytes : 0;
    s.work_allocs = bender_vm.work_allocations;
    s.work_bytes = bender_vm.work_alloc_bytes;
#ifdef BENDER_ALLOC_COUNT
    s.buffers = bender_vm.alloc_count_buffers;
#else
    s.buffers = 0;
#endif
    return s;
}

static void *expected_head(BenderGCObject *h) {
    int type = h->flags & BENDER_MEM_TYPEBITS;
    int kind = (type == BENDER_MEMORY_STRING || type == BENDER_MEMORY_SYMBOL) ? 1 :
               (type < BENDER_MEMORY_TABLE_WEAKK) ? 0 : 2;
    BenderFiber *eff = NULL != bender_vm.gc_alloc_ctx ? bender_vm.gc_alloc_ctx : bender_vm.fiber;
    if (NULL != eff && type != BENDER_MEMORY_FIBER) return eff->heap_lists[kind];
    return kind == 1 ? bender_vm.string_blocks : kind == 0 ? bender_vm.blocks : bender_vm.weak_blocks;
}

static void record(const char *phase, int i, const char *what, BenderGCObject *h, Snap b) {
    BenderFiber *eff = NULL != bender_vm.gc_alloc_ctx ? bender_vm.gc_alloc_ctx : bender_vm.fiber;
    Snap a = snap(eff);
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    BenderSlabPage *pg = bender_slab_page_for(h);
    printf("%s %d %s flags=%#x head=%d d_blocks=%zu d_next=%zu d_young=%zu d_nursery=%zu d_total=%zu"
           " d_work=%llu/%llu/%llu",
           phase, i, what, (unsigned) h->flags, expected_head(h) == (void *) h,
           a.blocks - b.blocks, a.next_collection - b.next_collection, a.young - b.young,
           a.nursery - b.nursery, a.total - b.total,
           (unsigned long long) (a.work_allocs - b.work_allocs),
           (unsigned long long) (a.work_bytes - b.work_bytes),
           (unsigned long long) (a.buffers - b.buffers));
    if (NULL == pg) {
        printf(" large\n");
        return;
    }
    int cls = pg->class_index;
    printf(" page=%d cls=%d off=%ld bump=%d live=%d age=%d own=%d mixed=%d iso=%d cursor=%d"
           " nursery=%d young=%d shy=%d cur=%d yfree=%d sfree=%d\n",
           page_ordinal(pg), cls, (long) ((char *) h - (char *) pg), pg->bump, pg->live, pg->age,
           NULL != eff && pg->owner == eff->gc_owner ? 1 : (0 == pg->owner ? 0 : 2),
           pg->mixed, pg->isolated, pg->cursor,
           NULL != eff && eff->nursery_cur_listed[cls] == pg,
           NULL != eff && bender_young_top_page(eff->young_top[cls]) == pg,
           ss->shy_cur[cls] == pg, ss->cur[cls] == pg,
           NULL != ss->young_free[cls], NULL != ss->strict_free[cls]);
}

/* One allocation of the i-th kind in a fixed rotation, recorded. */
static void alloc_one(const char *phase, int i) {
    BenderFiber *eff = NULL != bender_vm.gc_alloc_ctx ? bender_vm.gc_alloc_ctx : bender_vm.fiber;
    Snap b = snap(eff);
    Bender three[3] = {bender_wrap_nil(), bender_wrap_true(), bender_wrap_number(3)};
    switch (i % 11) {
        case 0: record(phase, i, "array0", (BenderGCObject *) bender_array(0), b); break;
        case 1: record(phase, i, "array2", (BenderGCObject *) bender_array(2), b); break;
        case 2: record(phase, i, "array_n", (BenderGCObject *) bender_array_n(three, 3), b); break;
        case 3: {
            int32_t n = (i * 7) % 70; /* 16 + 8n bytes: classes 0..7 and the large path */
            Bender *t = bender_tuple_begin(n);
            for (int32_t k = 0; k < n; k++) t[k] = bender_wrap_nil();
            const Bender *done = bender_tuple_end(t);
            record(phase, i, "tuple", (BenderGCObject *) bender_tuple_head(done), b);
            break;
        }
        case 4: record(phase, i, "table0", (BenderGCObject *) bender_table(0), b); break;
        case 5: record(phase, i, "table4", (BenderGCObject *) bender_table(4), b); break;
        case 6: record(phase, i, "weakk", (BenderGCObject *) bender_table_weakk(2), b); break;
        case 7: {
            char buf[64];
            int32_t n = (int32_t) ((i * 5) % 48);
            memset(buf, 'x', sizeof(buf));
            BenderString s = bender_string((const uint8_t *) buf, n);
            record(phase, i, "string", (BenderGCObject *) bender_string_head(s), b);
            break;
        }
        case 8: record(phase, i, "buffer", (BenderGCObject *) bender_buffer((i * 3) % 50), b); break;
        case 9: {
            void *a = bender_abstract(&parity_type, (size_t) ((i * 13) % 600));
            record(phase, i, "abstract", (BenderGCObject *) bender_abstract_head(a), b);
            break;
        }
        default: record(phase, i, "array_weak", (BenderGCObject *) bender_array_weak(1), b); break;
    }
}

static BenderGCObject *alloc_array0(const char *phase_name, int i) {
    BenderFiber *eff = NULL != bender_vm.gc_alloc_ctx ? bender_vm.gc_alloc_ctx : bender_vm.fiber;
    Snap b = snap(eff);
    BenderGCObject *h = (BenderGCObject *) bender_array(0);
    record(phase_name, i, "array0", h, b);
    return h;
}

static unsigned long long phase(const char *name, int n) {
    unsigned long long before = fast_hits;
    for (int i = 0; i < n; i++) alloc_one(name, i);
    unsigned long long hits = fast_hits - before;
    fprintf(stderr, "phase %s: %d allocations, %llu fast hits\n", name, n, hits);
    return hits;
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

int main(void) {
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender value;
    assert(0 == bender_dostring(env, "(fn [] nil)", "alloc-fast-parity", &value));
    bender_gcroot(value);
    BenderFunction *fn = bender_unwrap_function(value);
    BenderFiber *saved_fiber = bender_vm.fiber;
    BenderFiber *saved_ctx = bender_vm.gc_alloc_ctx;
    unsigned long long h;

    /* Host births: no running fiber. */
    bender_vm.fiber = NULL;
    bender_vm.gc_alloc_ctx = NULL;
    unsigned long long host = phase("host", 60);

    /* A plain fiber: shy below one page, then its own nursery cursor. */
    BenderFiber *a = new_fiber(fn, 0, 0);
    BenderFiber *c = new_fiber(fn, 0, 0);
    BenderFiber *p = new_fiber(fn, 1, 0);
    BenderFiber *s = new_fiber(fn, 1, 1);
    bender_vm.fiber = a;
    unsigned long long plain = phase("plain", 1500);
    {
        Snap b = snap(a);
        BenderFiber *f = bender_fiber(fn, 16, 0, NULL);
        record("plain", -1, "fiber", (BenderGCObject *) f, b);
    }

    /* A proc fiber: its bump is not global young bytes. */
    bender_vm.fiber = p;
    unsigned long long procs = phase("proc", 1500);

    /* Spawn construction: the override routes to the shared cursor. */
    bender_vm.fiber = a;
    bender_vm.gc_alloc_ctx = c;
    unsigned long long ctx = phase("ctx", 300);
    bender_vm.gc_alloc_ctx = NULL;

    /* A strict fiber: strict free list, isolated pages and headers. */
    bender_vm.fiber = s;
    unsigned long long strict = phase("strict", 1500);

    /* Free-list reuse: everything above is garbage; a major quarantines and
     * drains it, so the free lists are refilled. */
    bender_vm.fiber = NULL;
    bender_collect();
    printf("collect blocks=%zu young=%zu\n", bender_vm.block_count, bender_vm.gc_young_bytes);
    bender_vm.fiber = a;
    unsigned long long reuse = phase("reuse", 3000);
    bender_vm.fiber = s;
    h = phase("strict-reuse", 600);
    strict += h;

    /* A live strict fiber's cursor page made mixed (the strict-slot fix's
     * live-owner case): s1's garbage on its class-0 cursor page goes to
     * strict_free; another strict fiber s2 may not take those slots and
     * re-files them to young_free; a non-strict proc fiber then pops one, which
     * marks s1's cursor page mixed. s1's next births find strict_free empty
     * and a mixed cursor: the slow path claims a fresh page, and the fast
     * path must defer to it. Both paths must keep ISOLATED. */
    {
        BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
        BenderFiber *s1 = new_fiber(fn, 1, 1);
        BenderFiber *s2 = new_fiber(fn, 1, 1);
        bender_vm.fiber = s1;
        for (int i = 0; i < 200; i++) alloc_array0("strict-mixed-a", i);
        BenderSlabPage *pg = s1->nursery_cur_listed[0];
        assert(NULL != pg && !pg->mixed && pg->isolated);
        bender_vm.fiber = NULL;
        bender_collect();
        int n = 0;
        bender_vm.fiber = s2;
        while (NULL != ss->strict_free[0] && n < 200000) alloc_array0("strict-mixed-b", n++);
        /* G4: a plain fiber's young-eligible births no longer pop holes,
         * so the non-strict popper is the proc fiber (a listed route). */
        bender_vm.fiber = p;
        while (!pg->mixed && n < 200000) alloc_array0("strict-mixed-b", n++);
#if BENDER_NURSERY_PAGES
        /* AI-authored regression: strict cursor pages never become tracked,
         * and ordinary foreign reuse must still make this page mixed. */
        assert(!bender_np_lookup(&ss->nursery_pages, pg));
#endif
        assert(pg->mixed && NULL == ss->strict_free[0] && s1->nursery_cur_listed[0] == pg);
        printf("strict-mixed reuse allocations=%d\n", n);
        bender_vm.fiber = s1;
        unsigned long long before = fast_hits;
        for (int i = 0; i < 100; i++) {
            BenderGCObject *h = alloc_array0("strict-mixed-c", i);
            assert(h->flags & BENDER_MEM_ISOLATED);
        }
        fprintf(stderr, "phase strict-mixed-c: 100 allocations, %llu fast hits\n", fast_hits - before);
    }

    /* Aged cursor pages (from the C4 review): minors age a and s's class-0
     * cursor pages to old; young births must then leave them for a fresh
     * page, never bump onto an old page. */
    {
        BenderFiber *who[2] = {a, s};
        for (int w = 0; w < 2; w++) {
            bender_vm.fiber = who[w];
            alloc_array0("aged-pre", w);
        }
        bender_vm.fiber = NULL;
        for (int k = 0; k < BENDER_SLAB_OLD_AGE; k++) bender_collect_minor();
        for (int w = 0; w < 2; w++) {
            /* AI-authored (nursery Step 2): a plain fiber's class-0 arrays
             * are young (young_top); a strict fiber's are listed. */
            BenderSlabPage *aged = w ? who[w]->nursery_cur_listed[0]
                                     : bender_young_top_page(who[w]->young_top[0]);
#if BENDER_NURSERY_PAGES
            /* AI-authored: ordinary arrays bump on the alternate in nursery
             * mode; the listed cursor is reserved for eligible object births. */
            BenderNurseryOwner *r = bender_np_owner(&((BenderSlabState *) bender_vm.slab_state)->nursery_pages,
                                                   who[w]->gc_owner);
            if (bender_np_routing() && r) aged = r->alternate[0];
#endif
            /* AI-authored (nursery Step 1): a plain fiber's own cursor is a young
             * page, which never ages (a minor resolves it by reset or promotion
             * and clears or empties the cursor); only the strict fiber's listed
             * cursor page is aged old by the minors above. */
            if (NULL == aged || BENDER_PAGE_YOUNG == aged->kind) assert(!w);
#if !BENDER_GC_GENERATIONAL
            /* AI-authored (G1 Step 5.5): generational minors no longer age
             * pages, so the strict cursor page stays age 0 there. */
            else assert(aged->age >= BENDER_SLAB_OLD_AGE);
#endif
            bender_vm.fiber = who[w];
            unsigned long long before = fast_hits;
            for (int i = 0; i < 200; i++) alloc_array0(w ? "aged-strict" : "aged-plain", i);
            fprintf(stderr, "phase %s: 200 allocations, %llu fast hits\n",
                    w ? "aged-strict" : "aged-plain", fast_hits - before);
        }
    }

    bender_vm.fiber = saved_fiber;
    bender_vm.gc_alloc_ctx = saved_ctx;
    printf("pages seen=%d\n", seen_count);
    fprintf(stderr, "fast hits total=%llu\n", fast_hits);
#if BENDER_GC_ALLOC_FAST
    assert(0 == host && 0 == ctx);
#if BENDER_NURSERY_PAGES
    if (!bender_np_routing())
#endif
    {
        assert(plain > 0 && procs > 0 && strict > 0);
        /* AI-authored: without arena trimming, retained freed pages supply
         * all reuse births via freelist pops, even in the default build.
         * Arena mode also exercises the inline bump route in this phase. */
        if (((BenderSlabState *) bender_vm.slab_state)->arena_on) assert(reuse > 0);
    }
#else
    assert(0 == fast_hits);
    (void) host; (void) plain; (void) procs; (void) ctx; (void) strict; (void) reuse;
#endif
    bender_collect();
    if (bender_heap_verify_on()) bender_heap_verify("alloc-fast-parity");
    bender_deinit();
    return 0;
}

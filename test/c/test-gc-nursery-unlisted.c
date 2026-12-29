/* AI-authored B5b fixtures: real fresh unlisted births, their materialization
 * seams and the walkers that must see them. Modes: (none) full run,
 * "off" switch off, "double" and "hole" verifier corruption, "mixed" mixed
 * exit, "teardown" deinit with unlisted pages left. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include "../../build/c/bender.c"

static BenderSlabState *ss;
static BenderFiber *f;
static BenderArray *keep;
static int unlisted;

/* Between collections block_count also covers sweep_pending, so use the
 * page-level verifiers (B3c extent and unlisted), which walk every list. */
static void verify(const char *where) {
    BENDER_NP_EXTENT_VERIFY(ss, NULL, where);
    bender_np_unlisted_verify(ss, where);
}
static size_t pages(void) { return ss->nursery_pages.unlisted_pages; }
static size_t objects(void) { return ss->nursery_pages.unlisted_objects; }

/* Births as fiber `on`: n rooted tuples (kept in `keep`) and g garbage
 * tuples, plus one rooted and one garbage non-interned string. */
static void births(BenderFiber *on, int n, int g, int tag) {
    bender_vm.fiber = on;
    for (int j = 0; j < n + g; j++) {
        Bender xs[2] = {bender_wrap_integer(tag), bender_wrap_integer(j)};
        const Bender *t = bender_tuple_n(xs, 2);
        if (j < n) {
            bender_vm.fiber = NULL;
            bender_array_push(keep, bender_wrap_tuple(t));
            bender_vm.fiber = on;
        }
    }
    const uint8_t *s = bender_string((const uint8_t *) "unlisted-live", 13);
    (void) bender_string((const uint8_t *) "unlisted-dead", 13);
    bender_vm.fiber = NULL;
    bender_array_push(keep, bender_wrap_string(s));
}

/* Every kept value is intact: a swept tuple would have lost its contents
 * (string heap frees immediately; quarantine drains at the major). */
static void check_kept(void) {
    for (int32_t i = 0; i < keep->count; i++) {
        Bender v = keep->data[i];
        if (bender_checktype(v, BENDER_TUPLE)) {
            const Bender *t = bender_unwrap_tuple(v);
            assert(bender_tuple_length(t) == 2);
            assert(bender_checktype(t[0], BENDER_NUMBER) &&
                   bender_checktype(t[1], BENDER_NUMBER));
        } else {
            assert(bender_checktype(v, BENDER_STRING));
            assert(!memcmp(bender_unwrap_string(v), "unlisted-live", 13));
        }
    }
}

/* Under the full run: births go unlisted exactly when the arm is on, the
 * collection lists them first, the dead are reclaimed and the kept survive. */
static void cycle(const char *kind, int round) {
    bender_collect();
    size_t base = bender_vm.block_count;
    births(f, 5, 300, round);
    /* 305 tuples + 2 strings were born; 6 survive in `keep`. Births roll
     * over onto fresh pages, which are unlisted; partial pages that a
     * collection already listed take listed births. */
    assert(bender_vm.block_count == base + 307);
    if (unlisted) {
        assert(pages() >= 1 && objects() >= 100 && objects() <= 307);
        verify("unlisted-births");
    } else {
        assert(!pages() && !objects());
    }
    if (!strcmp(kind, "major")) bender_collect();
    else if (!strcmp(kind, "minor")) bender_collect_minor();
    else if (!strcmp(kind, "scoped")) bender_collect_fiber_minor(f);
    else if (!strcmp(kind, "probe")) assert(bender_proc_minor_has_candidates(f));
    assert(!pages() && !objects());
    bender_collect();
    /* The array's own storage is malloc'd; only the 6 survivors remain. */
    assert(bender_vm.block_count == base + 6);
    check_kept();
    /* The B6 refusal stays: no major ever yields a usable ticket. */
    assert(bender_vm.nursery_decision.result == BN_TICKET_REFUSED);
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "full";
    setenv("BENDER_NURSERY", "pages", 1);
    if (strcmp(mode, "off")) setenv("BENDER_NURSERY_UNLISTED", "1", 1);
    else unsetenv("BENDER_NURSERY_UNLISTED");
    assert(!bender_init());
    ss = bender_slab_state();
    unlisted = strcmp(mode, "off") != 0;
    assert(ss->nursery_unlisted_on == unlisted);
    /* Read once: a later environment change does not flip the arm. */
    setenv("BENDER_NURSERY_UNLISTED", unlisted ? "0" : "1", 1);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender v;
    assert(!bender_dostring(env, "(fn [] nil)", "unlisted", &v));
    f = bender_fiber(bender_unwrap_function(v), 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    f->gc_total_bytes = BENDER_SLAB_PAGE_SIZE;
    keep = bender_array(16);
    bender_gcroot(bender_wrap_array(keep));

    if (!strcmp(mode, "double") || !strcmp(mode, "hole")) {
        births(f, 3, 0, 0);
        void *page = ss->nursery_pages.unlisted_head;
        assert(page);
        BenderNurseryPageEntry *e = bender_np_lookup(&ss->nursery_pages, page);
        BenderGCObject *first = BENDER_SLAB_SLOTS(page);
        if (!strcmp(mode, "double")) {
            /* Double-file one unlisted object (the listed count stays exact). */
            first->data.next = f->heap_lists[0];
            f->heap_lists[0] = first;
            ss->nursery_pages.unlisted_objects--;
        } else {
            /* Hide the last slot: count and occupancy agree, the span does not. */
            e->extent_count--; ((BenderSlabPage *) page)->live--;
            ss->nursery_pages.unlisted_objects--;
        }
        verify("unlisted-corrupt");
        return 42; /* A verifier that ignores unlisted pages must fail here. */
    }
    if (!strcmp(mode, "mixed")) {
        births(f, 3, 3, 0);
        /* Three-element tuples and these strings share one size class. */
        assert(pages() == 1 && objects() == 8);
        void *page = ss->nursery_pages.unlisted_head;
        bender_gc_pin_obj_shared(BENDER_SLAB_SLOTS(page));
        assert(!pages() && !objects() && ((BenderSlabPage *) page)->mixed);
        assert(!bender_np_lookup(&ss->nursery_pages, page));
        verify("unlisted-mixed");
        bender_collect();
        check_kept();
        bender_deinit();
        puts("unlisted mixed exit: PASS");
        return 0;
    }
    if (!strcmp(mode, "teardown")) {
        births(f, 4, 4, 0);
        assert(pages() == 1 && objects() == 10);
        bender_deinit();
        puts("unlisted teardown: PASS");
        return 0;
    }

    /* Every collection kind, repeated partial pages, and > 15 epochs so
     * the four-bit epoch wraps while unlisted births are in flight. */
    const char *kinds[] = {"major", "minor", "scoped", "probe"};
    for (int round = 0; round < 40; round++) cycle(kinds[round % 4], round);

    /* Completion retirement: listed onto the fiber, then spliced into the
     * globals, so a global minor (which walks no fiber lists) reclaims. */
    bender_collect();
    size_t base = bender_vm.block_count;
    f->gc_total_bytes = bender_gc_attach_bytes();
    births(f, 0, 300, 99);
    assert(!unlisted == !objects());
    bender_fiber_gc_retire_lists(f);
    assert(!pages() && !objects());
    bender_collect_minor();
    assert(bender_vm.block_count == base + 1);
    check_kept();

    /* Fiber death: a dead owner's pages keep sticky death debt. Its
     * objects are rooted so the pages outlive the owner record. */
    bender_collect();
    BenderFiber *g = bender_fiber(bender_unwrap_function(v), 64, 0, NULL);
    g->gc_total_bytes = BENDER_SLAB_PAGE_SIZE;
    births(g, 4, 0, 7);
    void *gpage = unlisted ? ss->nursery_pages.unlisted_head : NULL;
    assert(!unlisted || gpage);
    uint32_t gowner = g->gc_owner;
    g = NULL;
    bender_collect();
    bender_collect();
    assert(!bender_np_owner(&ss->nursery_pages, gowner));
    if (gpage) {
        BenderNurseryPageEntry *e = bender_np_lookup(&ss->nursery_pages, gpage);
        assert(e && e->state == BENDER_NP_RETIRED_LISTED);
        assert(e->lifecycle_debt & BN_LIFE_DEATH);
    }
    check_kept();
    bender_deinit();
    printf("unlisted %s: PASS\n", mode);
    return 0;
}

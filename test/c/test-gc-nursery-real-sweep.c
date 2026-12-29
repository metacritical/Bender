/* AI-authored regression adapted from the independent review's real sweep. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include "../../build/c/bender.c"
int main(int argc, char **argv) {
    int enabled = argc == 1;
    (void) argv;
    if (enabled) setenv("BENDER_NURSERY", "pages", 1);
    else unsetenv("BENDER_NURSERY");
    assert(!bender_init());
    /* The process-start choice is frozen; later environment edits do not
     * switch the allocator underneath existing pages. */
    if (enabled) unsetenv("BENDER_NURSERY");
    else setenv("BENDER_NURSERY", "pages", 1);
    assert(bender_np_routing() == enabled);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender v;
    assert(!bender_dostring(env, "(fn [] nil)", "review", &v));
    BenderFiber *f = bender_fiber(bender_unwrap_function(v), 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    f->gc_total_bytes = BENDER_SLAB_PAGE_SIZE;
    BenderSlabState *ss = bender_slab_state();
    size_t plateau = 0;
    for (int round = 0; round < 40; round++) {
        bender_vm.fiber = f;
        for (int j = 0; j < 2000; j++) {
            Bender xs[2] = {bender_wrap_integer(j), bender_wrap_nil()};
            (void) bender_tuple_n(xs, 2);
        }
        bender_vm.fiber = NULL; if (enabled) { assert(bender_np_extent_evidence(&ss->nursery_pages)); for (size_t ei = 0; ei < ss->nursery_pages.capacity; ei++) { BenderNurseryPageEntry *e = ss->nursery_pages.slots + ei; if (e->page) { BenderSlabPage *p = e->page; assert(e->extent_end == (size_t)p->bump); assert(e->extent_count == (size_t)p->live); } } }
        bender_collect();
        size_t count = ss->nursery_pages.count;
        printf("round %d tracked %zu\n", round, count);
        /* No fallback trim is requested: retain at most one batch's peak
         * demand plus its partially occupied current page. */
        if (!enabled) { assert(count == 0); continue; }
        assert(count <= 34);
        if (round == 2) plateau = count;
        if (round > 2) assert(count == plateau);
        if (ss->arena_on && bender_gc_arena_trim_mode() != BENDER_TRIM_OFF)
            assert(count == 1);
    }
    if (enabled) { BenderNurseryPageEntry *e = NULL; for (size_t i = 0; i < ss->nursery_pages.capacity; i++) if (ss->nursery_pages.slots[i].page) { e = ss->nursery_pages.slots + i; break; } assert(e); e->extent_exact = 0; assert(!bender_np_extent_evidence(&ss->nursery_pages)); e->extent_exact = 1;
#ifdef BENDER_NP_TEST_WRONG_COUNT
        e->extent_count++;
#endif
#ifdef BENDER_NP_TEST_HIDDEN_HOLE
        e->extent_end += e->extent_slot;
#endif
        bender_heap_verify("extent-test");
#if defined(BENDER_NP_TEST_WRONG_COUNT) || defined(BENDER_NP_TEST_HIDDEN_HOLE)
        return 42; /* A skipped verifier must fail the mutation harness. */
#endif
    }
    bender_deinit();
    puts("real-sweep bounded-chain: PASS");
}

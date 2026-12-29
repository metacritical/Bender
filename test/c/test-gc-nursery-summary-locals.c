/* AI-authored independent review test: live frame locals */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include "../../build/c/bender.c"

static BenderTuple local_tuple;

static Bender make_local(int32_t argc, Bender *argv) {
    (void)argc; (void)argv;
    Bender vals[20];
    for (int i = 0; i < 20; i++) vals[i] = bender_wrap_nil();
    local_tuple = bender_tuple_n(vals, 20);
    return bender_wrap_tuple(local_tuple);
}

static Bender get_local(int32_t argc, Bender *argv) {
    (void)argc; (void)argv;
    return bender_wrap_tuple(local_tuple);
}

static void live_locals(void) {
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    bender_def(env, "review-make", bender_wrap_cfunction(make_local), NULL);
    bender_def(env, "review-get", bender_wrap_cfunction(get_local), NULL);
    Bender fn, out;
    assert(!bender_dostring(env, "(fn [] (def local (review-make)) (yield nil) (length local))", "local-own", &fn));
    BenderFiber *a = bender_fiber(bender_unwrap_function(fn), 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(a));
    a->gc_total_bytes = BENDER_SLAB_PAGE_SIZE;
    assert(BENDER_SIGNAL_YIELD == bender_continue(a, bender_wrap_nil(), &out));
    assert(a->frame > 0 && a->stacktop == a->stackstart);
    BenderSlabPage *page = bender_slab_page_for(bender_tuple_head(local_tuple));
    assert(page && page->owner == a->gc_owner);
    BenderNurseryPages *pages = &((BenderSlabState *)bender_vm.slab_state)->nursery_pages;
    bender_collect();
    assert(pages->summary_valid);
    assert(bender_np_lookup(pages, page)->inbound == BENDER_NP_NONE);
    assert(!bender_dostring(env, "(fn [] (def local (review-get)) (yield nil) (length local))", "local-other", &fn));
    BenderFiber *b = bender_fiber(bender_unwrap_function(fn), 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(b));
    b->gc_total_bytes = BENDER_SLAB_PAGE_SIZE;
    assert(BENDER_SIGNAL_YIELD == bender_continue(b, bender_wrap_nil(), &out));
    assert(b->frame > 0 && b->stacktop == b->stackstart);
    bender_collect();
    assert(pages->summary_valid);
    assert(bender_np_lookup(pages, page)->inbound == BENDER_NP_FOREIGN);
    puts("live frame locals: PASS");
}

int main(void) {
    setenv("BENDER_NURSERY", "pages", 1);
    assert(!bender_init());
    live_locals();
    bender_deinit();
    return 0;
}

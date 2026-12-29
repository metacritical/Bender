/* AI-authored B2a focused edge-hook and fail-closed regression fixture. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include "../../build/c/bender.c"
#include <pthread.h>
static void *other_vm(void *foreign_page) {
    assert(!bender_init());
    bender_gcroot(bender_wrap_array(bender_array(0)));
    bender_collect();
    BenderNurseryPages *pages = &((BenderSlabState *)bender_vm.slab_state)->nursery_pages;
    assert(pages->summary_valid && !bender_np_lookup(pages, foreign_page));
    bender_deinit(); return NULL;
}
static void integration(void) {
    BenderTable *env = bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    Bender fn; assert(!bender_dostring(env, "(fn [] nil)", "summary", &fn));
    BenderFiber *a = bender_fiber(bender_unwrap_function(fn), 64, 0, NULL);
    BenderFiber *b = bender_fiber(bender_unwrap_function(fn), 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(a)); bender_gcroot(bender_wrap_fiber(b));
    a->gc_total_bytes = b->gc_total_bytes = BENDER_SLAB_PAGE_SIZE;
    bender_vm.fiber = a;
    Bender vals[20]; for (int i = 0; i < 20; i++) vals[i] = bender_wrap_nil();
    BenderTuple tuple = bender_tuple_n(vals, 20);
    BenderArray *same = bender_array(1); bender_array_push(same, bender_wrap_tuple(tuple));
    bender_vm.fiber = b;
    BenderArray *foreign = bender_array(1); bender_array_push(foreign, bender_wrap_tuple(tuple));
    bender_vm.fiber = NULL;
    bender_gcroot(bender_wrap_array(same)); bender_gcroot(bender_wrap_array(foreign));
    BenderSlabPage *page = bender_slab_page_for(bender_tuple_head(tuple));
    BenderNurseryPages *pages = &((BenderSlabState *)bender_vm.slab_state)->nursery_pages;
    assert(page->owner == a->gc_owner && a->gc_owner != b->gc_owner);
    pthread_t thread; assert(!pthread_create(&thread, NULL, other_vm, page));
    assert(!pthread_join(thread, NULL));
    bender_collect();
    assert(pages->summary_valid);
    assert(bender_np_lookup(pages, page)->inbound == BENDER_NP_FOREIGN);
    bender_array_setcount(foreign, 0); bender_collect();
    assert(bender_np_lookup(pages, page)->inbound == BENDER_NP_NONE);
    bender_gcroot(bender_wrap_tuple(tuple)); bender_collect();
    assert(bender_np_lookup(pages, page)->inbound == BENDER_NP_UNKNOWN);
    bender_gcunroot(bender_wrap_tuple(tuple));
    /* B2b real-major stack-only provenance (arguments of a new fiber). */
    bender_array_setcount(same, 0);
    a->data[a->stacktop++] = bender_wrap_tuple(tuple);
    bender_collect();
    assert(bender_np_lookup(pages, page)->inbound == BENDER_NP_NONE);
    b->data[b->stacktop++] = bender_wrap_tuple(tuple);
    bender_collect();
    assert(bender_np_lookup(pages, page)->inbound == BENDER_NP_FOREIGN);
    b->stacktop--;
    bender_gcroot(bender_wrap_tuple(tuple)); bender_collect();
    assert(bender_np_lookup(pages, page)->inbound == BENDER_NP_UNKNOWN);
    bender_gcunroot(bender_wrap_tuple(tuple));
    /* A shared cursor fiber, a strict fiber and the VM root stay unknown. */
    a->gc_total_bytes = 0; bender_collect();
    assert(bender_np_lookup(pages, page)->inbound == BENDER_NP_UNKNOWN);
    a->gc_total_bytes = BENDER_SLAB_PAGE_SIZE;
    a->heap_strict = 1; bender_collect();
    assert(bender_np_lookup(pages, page)->inbound == BENDER_NP_UNKNOWN);
    a->heap_strict = 0;
    BenderFiber *root = bender_vm.root_fiber;
    bender_vm.root_fiber = a; bender_collect();
    assert(bender_np_lookup(pages, page)->inbound == BENDER_NP_UNKNOWN);
    bender_vm.root_fiber = root;
    /* Flight values are NOT stack slots, even on the same private fiber. */
    a->stacktop--; a->last_value = bender_wrap_tuple(tuple);
    bender_collect();
    assert(bender_np_lookup(pages, page)->inbound == BENDER_NP_UNKNOWN);
    a->last_value = bender_wrap_nil();
}
int main(void) {
    setenv("BENDER_NURSERY", "pages", 1);
    assert(!bender_init());
    Bender values[20]; for (int i = 0; i < 20; i++) values[i] = bender_wrap_nil();
    BenderTuple t = bender_tuple_n(values, 20);
    BenderArray *a = bender_array(1);
    bender_array_push(a, bender_wrap_tuple(t));
    BenderSlabPage *tp = bender_slab_page_for(bender_tuple_head(t));
    BenderSlabPage *sp = bender_slab_page_for(a);
    assert(tp && sp && tp != sp);
    BenderNurseryPages *pages = &((BenderSlabState *)bender_vm.slab_state)->nursery_pages;
    uint32_t to = tp->owner, so = sp->owner;
    int tm = tp->mixed, sm = sp->mixed;
    tp->owner = 101; tp->mixed = 0; sp->owner = 202; sp->mixed = 0;
    bender_np_create(pages, tp, 101, NULL);
    BN_BEGIN();
    BNState *s = bender_vm.nursery_record;
    assert(s);
    BNWalk w = {0}; w.state = s; w.current = SIZE_MAX;
    bender_np_summary_begin(pages, s->collection);
    bn_add(&w, a, BENDER_ARRAY, 0, "C root");
    w.current = 0;
    bn_values(&w, a->data, a->count, "array element");
    BenderNurseryPageEntry *e = bender_np_lookup(pages, tp);
    assert(e->inbound == BENDER_NP_FOREIGN);
    assert(e->source_owner == 202 && e->source_page == sp && !e->source_generation);
    /* Same target already deduplicated: the second edge still counts. */
    w.current = SIZE_MAX;
    bn_add(&w, (void *)t, BENDER_TUPLE, 0, "C root");
    assert(e->inbound == BENDER_NP_UNKNOWN);
    bender_np_summary_begin(pages, s->collection);
    assert(e->inbound == BENDER_NP_NONE);
    sp->owner = 101; w.current = 0;
    bn_values(&w, a->data, a->count, "array element");
    assert(e->inbound == BENDER_NP_NONE);
    /* A bare fiber node is unknown without the explicit stack-slot hook. */
    w.nodes[0].kind = BENDER_FIBER;
    bn_add(&w, (void *)t, BENDER_TUPLE, 0, "fiber stack");
    assert(e->inbound == BENDER_NP_UNKNOWN);
    bender_np_summary_begin(pages, s->collection);
    pages->summary_valid = 1;
    assert(bender_np_summary_safe(pages));
    BenderNurseryTicket ticket = {7,7,1,1,1,1,1,1,1,1,1,1,1,1,9,9,1,1,1};
    ticket.summary = bender_np_summary_safe(pages); ticket.extent = 1;
    ticket.page_generation = bender_np_generation_evidence(pages);
    ticket.registry = bender_np_registry_evidence(pages);
    assert(ticket.page_generation && ticket.registry);
    assert(bn_ticket_check(&ticket, NULL) == BN_TICKET_MARK_COMPLETE);
    bn_fail(s);
    assert(!pages->summary_valid);
    ticket.summary = bender_np_summary_safe(pages); ticket.extent = 1; ticket.available = 1;
    assert(bn_ticket_check(&ticket, NULL) == BN_TICKET_REFUSED);
    /* A foreign VM's absent page must not create an entry. */
    BenderNurseryPages other = {0};
    bender_np_summary_begin(&other, 1);
    bender_np_summary_edge(&other, tp, 99, 202, sp, 1);
    assert(!other.count && !bender_np_lookup(&other, tp));
    bender_free(w.nodes); bender_free(w.slots);
    BN_END();
    bender_np_remove_teardown(pages, tp);
    tp->owner = to; tp->mixed = tm; sp->owner = so; sp->mixed = sm;
    integration();
    bender_deinit();
    puts("nursery summary: PASS");
    return 0;
}

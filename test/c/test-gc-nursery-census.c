/* AI-authored isolated reporting fixture: no census policy is exercised. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include "../../build/c/bender.c"
int main(void) {
    assert(!bender_init());
    BenderTuple t = bender_tuple_n(NULL, 0);
    BenderGCObject *h = (BenderGCObject *)bender_tuple_head(t);
    BenderSlabPage *p = bender_slab_page_for(h);
    assert(p);
    /* Fixture-owned page attribution, restored before normal teardown. */
    uint32_t owner = p->owner; int mixed = p->mixed;
    p->owner = 123; p->mixed = 0;
    bender_gc_epoch = 1;
    BN_BEGIN();
    BNState *s = bender_vm.nursery_record;
    BNWalk w = {0}; w.state = s; w.owner = 123;
    bender_gc_stamp(h, bender_gc_epoch);
    bn_census(&w);
    if (w.errors) { fprintf(stderr, "nursery census: page first-mark fixture\n"); abort(); }
    assert(s->census_occupied == bender_vm.block_count);
    assert(s->census_partition[2] == 1);
    BenderTuple dead = bender_tuple_n(NULL, 0); (void)dead;
    bn_census(&w); assert(!w.errors && s->census_partition[1] == 1);
    w.owner = 456; bn_census(&w);
    if (!s->census_reasons[4]) { fprintf(stderr, "nursery census: owner filter fixture\n"); abort(); }
    p->mixed = 1; bn_census(&w); assert(s->census_reasons[1]);
    p->mixed = 0;
    h->flags |= BENDER_MEM_DISABLED; bn_census(&w); assert(s->census_reasons[2]);
    h->flags &= ~BENDER_MEM_DISABLED;
    /* A retained slot on the quarantine list must still count as occupied. */
    BenderGCObject *dh = (BenderGCObject *)bender_tuple_head(dead);
    BenderGCObject **link = (BenderGCObject **)&bender_vm.blocks;
    while (*link != dh) link = &(*link)->data.next;
    *link = dh->data.next; dh->data.next = bender_vm.gc_quarantine[0];
    bender_vm.gc_quarantine[0] = dh; bender_vm.gc_quarantine_count++;
    bn_census(&w); assert(!w.errors && s->census_reasons[5]);
    BN_END();
    p->owner = owner; p->mixed = mixed;
    BenderArray *weak = bender_array_weak(0);
    assert(weak && bender_vm.nursery_weak_hazard);
    weak->gc.flags |= BENDER_MEM_DISABLED;
    bender_gc_epoch = 2;
    BN_BEGIN(); s = bender_vm.nursery_record; w = (BNWalk){0}; w.state = s;
    bn_census(&w);
    if (!s->census_reasons[6]) { fprintf(stderr, "nursery census: disabled weak fixture\n"); abort(); }
    BN_END();
    /* Isolate a guaranteed fast-path weak birth from the slow-path history. */
    bender_deinit(); assert(!bender_init());
    bender_vm.nursery_weak_hazard = 0; /* New-VM fixture, no weak births yet. */
    BenderFiber fixture_fiber; memset(&fixture_fiber, 0, sizeof(fixture_fiber));
    BenderFiber *f = &fixture_fiber; f->gc_owner = 99;
    bender_vm.fiber = f; f->heap_strict = 1;
    BenderArray *seed = bender_array(0); (void)seed;
    assert(f->nursery_cur_listed[bender_gcalloc_fast_class(sizeof(BenderArray))]);
    BenderArray *fast = bender_gcalloc_fast(BENDER_MEMORY_ARRAY_WEAK, sizeof(BenderArray));
    assert(fast); memset((char *)fast + sizeof(BenderGCObject), 0, sizeof(*fast) - sizeof(BenderGCObject));
    if (!bender_vm.nursery_weak_hazard) { fprintf(stderr, "nursery census: fast weak birth hazard\n"); abort(); }
    /* Move fixture-owned headers to globals before fixture stack teardown. */
    for (int kind = 0; kind < 3; kind++) {
        BenderGCObject **dst = kind == 0 ? (BenderGCObject **)&bender_vm.blocks :
            kind == 1 ? (BenderGCObject **)&bender_vm.string_blocks : (BenderGCObject **)&bender_vm.weak_blocks;
        BenderGCObject *cur = f->heap_lists[kind];
        while (cur) { BenderGCObject *next = cur->data.next; cur->data.next = *dst; *dst = cur; cur = next; }
        f->heap_lists[kind] = NULL;
    }
    bender_vm.fiber = NULL;
    bender_deinit();
    puts("nursery census fixture OK");
    return 0;
}

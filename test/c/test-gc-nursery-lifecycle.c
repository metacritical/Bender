/* AI-authored B4 synthetic-only lifecycle fixtures. */
#include "../../src/core/bender-features.h"
#include <assert.h>
/* B5b: the amalgamation splices the helpers in; request the fixture first. */
#define BENDER_NP_TEST_LIFECYCLE 1
#include "../../build/c/bender.c"
static BenderSlabPage *fresh(BenderSlabState *ss, size_t count) {
    void *raw = NULL;
    assert(!posix_memalign(&raw, 4096, BENDER_SLAB_PAGE_SIZE));
    memset(raw, 0, BENDER_SLAB_PAGE_SIZE);
    BenderSlabPage *p = raw;
    p->class_index = 0; p->owner = 123; p->live = (int)count;
    p->bump = (int)(count * 32);
    BenderNurseryOwner *r = bender_np_owner(&ss->nursery_pages, 123);
    bender_np_create(&ss->nursery_pages, p, 123, r ? r->head : NULL);
    for (size_t i = 0; i < count; i++) {
        BenderGCObject *h = (void *)((char *)BENDER_SLAB_SLOTS(p) + i * 32);
        h->flags = BENDER_MEMORY_TUPLE;
        bender_np_extent_alloc(&ss->nursery_pages, p, i * 32, 32);
    }
    bender_np_transition(&ss->nursery_pages, p, BENDER_NP_SEALED);
    return p;
}
static void clean(BenderSlabState *ss, BenderSlabPage *p) {
    bender_np_remove_teardown(&ss->nursery_pages, p);
    bender_free(p);
}
int main(void) {
    setenv("BENDER_NURSERY", "pages", 1);
    assert(!bender_init());
    BenderSlabState *ss = bender_slab_state();
    /* A partial page materializes every slot once, preserving the old tail. */
    BenderSlabPage *p = fresh(ss, 3);
    BNNurseryLifecycle life = bn_life_fixture(ss, p);
    BenderGCObject sentinel = {0}, *list = &sentinel;
    /* AI-authored B5a: copies share debt and listing state across rehash. */
    BNNurseryLifecycle alias = life;
    bn_life_debt(ss, &alias, BN_LIFE_PENDING);
    size_t capacity = ss->nursery_pages.capacity;
    BenderSlabPage *extra[256];
    for (size_t i = 0; i < 256; i++) extra[i] = fresh(ss, 1);
    assert(ss->nursery_pages.capacity > capacity);
    assert(bn_life_entry(ss, &life)->lifecycle_debt == BN_LIFE_PENDING);
    assert(ss->nursery_pages.unlisted_pages == 1 && ss->nursery_pages.unlisted_objects == 3);
    assert(bn_life_materialize(ss, &life, &list) == 3);
    assert(!ss->nursery_pages.unlisted_head && !ss->nursery_pages.unlisted_pages &&
           !ss->nursery_pages.unlisted_objects);
    BenderGCObject *saved_head = list;
    assert(!bn_life_materialize(ss, &alias, &list));
    assert(list == saved_head);
    for (size_t i = 0; i < 256; i++) clean(ss, extra[i]);
    for (int i = 0; i < 3; i++) {
        assert(list == (void *)((char *)BENDER_SLAB_SLOTS(p) + i * 32));
        list = list->data.next;
    }
    assert(list == &sentinel);
    assert(!bn_life_materialize(ss, &life, &list));
    assert(p->live == 3 && p->bump == 96);
    clean(ss, p);
    /* Every debt source is sticky, including a pending splice after death. */
    for (unsigned reason = 1; reason <= 4; reason <<= 1) {
        p = fresh(ss, 2); life = bn_life_fixture(ss, p); list = NULL;
        bn_life_to_debt(ss, &life, &list, reason);
        assert(bn_life_entry(ss, &life)->lifecycle_debt == reason &&
               !bn_life_entry(ss, &life)->lifecycle_unlisted && list);
        bn_life_debt(ss, &life, 7);
        assert(bn_life_entry(ss, &life)->lifecycle_debt == 7);
        if (reason == BN_LIFE_DEATH) {
            bender_np_retire_owner(&ss->nursery_pages, 123);
            assert(!bender_np_lookup(&ss->nursery_pages, p)->record);
        }
        clean(ss, p);
    }
    /* Isolate every pin family, including construction/shared and hybrid. */
    p = fresh(ss, 1); life = bn_life_fixture(ss, p);
    BenderNurseryOwner *r = bender_np_owner(&ss->nursery_pages, 123);
    assert(!bn_life_pinned(ss, &life));
    p->cursor = 1; assert(bn_life_pinned(ss, &life)); p->cursor = 0;
    for (int k = 0; k < BENDER_SLAB_NCLASSES; k++) {
        r->current[k] = p; assert(bn_life_pinned(ss, &life)); r->current[k] = NULL;
        r->alternate[k] = p; assert(bn_life_pinned(ss, &life)); r->alternate[k] = NULL;
        BenderSlabPage *saved = ss->cur[k];
        ss->cur[k] = p; assert(bn_life_pinned(ss, &life)); ss->cur[k] = saved;
        saved = ss->shy_cur[k];
        ss->shy_cur[k] = p; assert(bn_life_pinned(ss, &life)); ss->shy_cur[k] = saved;
    }
    BenderFiber fake = {0}; BenderFiber *fp = &fake;
    BenderFiber **saved_fibers = ss->fibers; size_t saved_count = ss->fibers_count;
    ss->fibers = &fp; ss->fibers_count = 1;
    for (int k = 0; k < BENDER_SLAB_NCLASSES; k++) {
        fake.nursery_cur_listed[k] = p; assert(bn_life_pinned(ss, &life)); fake.nursery_cur_listed[k] = NULL;
    }
    ss->fibers = saved_fibers; ss->fibers_count = saved_count;
    list = NULL; bn_life_mixed(ss, &life, &list);
    assert(list && p->mixed && !bender_np_lookup(&ss->nursery_pages, p));
    clean(ss, p);
    /* Remove middle, head and tail readiness entries without stale links. */
    BenderSlabPage *a = fresh(ss, 0), *b = fresh(ss, 0), *c = fresh(ss, 0);
    bender_np_empty(&ss->nursery_pages, a, 0);
    bender_np_empty(&ss->nursery_pages, b, 0);
    bender_np_empty(&ss->nursery_pages, c, 0);
    BenderSlabPage *order[] = {b, c, a};
    for (int i = 0; i < 3; i++) {
        p = order[i];
        /* Empty extents have no stride until their first birth. */
        bender_np_lookup(&ss->nursery_pages, p)->extent_slot = 32;
        life = bn_life_fixture(ss, p); list = NULL;
        p->cursor = 1;
        assert(!bn_life_remove(ss, &life, &list, 0));
        assert(bender_np_lookup(&ss->nursery_pages, p));
        p->cursor = 0;
        assert(bn_life_remove(ss, &life, &list, i == 2));
        assert(!bender_np_lookup(&ss->nursery_pages, p));
        r = bender_np_owner(&ss->nursery_pages, 123);
        assert(r->empty[0] == (i == 0 ? c : i == 1 ? a : NULL));
        bender_free(p);
    }
    /* Occupied teardown must list first even when a cursor is still pinned. */
    p = fresh(ss, 2); life = bn_life_fixture(ss, p); list = NULL;
    p->cursor = 1;
    assert(bn_life_remove(ss, &life, &list, 1));
    assert(list == BENDER_SLAB_SLOTS(p) && list->data.next &&
           !list->data.next->data.next);
    assert(!bender_np_lookup(&ss->nursery_pages, p));
    bender_free(p);
    bender_deinit();
    puts("nursery lifecycle: PASS");
    return 0;
}

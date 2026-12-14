/* AI-authored B4 lifecycle primitives; B5b calls them from production
 * (gc_nursery_unlisted.c, spliced in by the amalgamation). Include after
 * collector internals. This is deliberately not a reset API. */
#ifndef BENDER_GC_NURSERY_LIFECYCLE_H
#define BENDER_GC_NURSERY_LIFECYCLE_H
#if BENDER_NURSERY_PAGES
/* Sticky reasons: moving a list never forgives quarantine or death debt. */
enum { BN_LIFE_QUARANTINE = 1, BN_LIFE_DEATH = 2, BN_LIFE_PENDING = 4 };
_Static_assert(BN_LIFE_QUARANTINE == BN_LIFE_QUARANTINE_BIT, "debt bit");
typedef struct {
    void *page;
    uint64_t generation;
} BNNurseryLifecycle;

static inline BenderNurseryPageEntry *bn_life_entry(BenderSlabState *ss,
                                                    BNNurseryLifecycle *life) {
    BenderNurseryPageEntry *e = bender_np_lookup(&ss->nursery_pages, life->page);
    if (!e || !life->generation || e->generation != life->generation) abort();
    return e;
}
/* Never retain an entry or owner pointer across a table operation. */
static inline int bn_life_pinned(BenderSlabState *ss, BNNurseryLifecycle *life) {
    BenderNurseryPageEntry *e = bn_life_entry(ss, life);
    BenderSlabPage *p = life->page;
#ifndef BENDER_NP_TEST_LIFE_CURSOR
    if (p->cursor) return 1;
#endif
    for (size_t k = 0; k < BENDER_SLAB_NCLASSES; k++) {
#ifndef BENDER_NP_TEST_LIFE_OWNER_CURRENT
        if (e->record && e->record->current[k] == p) return 1;
#endif
#ifndef BENDER_NP_TEST_LIFE_OWNER_ALTERNATE
        if (e->record && e->record->alternate[k] == p) return 1;
#endif
#ifndef BENDER_NP_TEST_LIFE_GLOBAL
        if (ss->cur[k] == p) return 1;
#endif
#ifndef BENDER_NP_TEST_LIFE_HYBRID
        if (ss->shy_cur[k] == p) return 1;
#endif
#ifndef BENDER_NP_TEST_LIFE_FIBER
        for (size_t f = 0; f < ss->fibers_count; f++)
            if (ss->fibers[f]->nursery_cur_listed[k] == p) return 1;
#endif
    }
    return 0;
}
/* Handle-free form for production seams (quarantine, death) that resolve
 * the entry themselves. */
static inline void bn_life_page_debt(BenderNurseryPageEntry *e, unsigned debt) {
    if (!e || !debt || (debt & ~7u)) abort();
#ifdef BENDER_NP_TEST_LIFE_QUARANTINE
    debt &= ~BN_LIFE_QUARANTINE;
#endif
#ifdef BENDER_NP_TEST_LIFE_DEATH
    debt &= ~BN_LIFE_DEATH;
#endif
#ifdef BENDER_NP_TEST_LIFE_PENDING
    debt &= ~BN_LIFE_PENDING;
#endif
    e->lifecycle_debt |= debt;
}
static inline void bn_life_debt(BenderSlabState *ss, BNNurseryLifecycle *life,
                                unsigned debt) {
    bn_life_page_debt(bn_life_entry(ss, life), debt);
}
/* AI-authored B5a: tokens carry identity only; all aliases resolve the same
 * authoritative side-table state, even after rehash. Production births remain
 * list-filed unless B5b's runtime arm admits a fresh birth through
 * bender_np_unlisted_birth; this test seam is the only other constructor. */
#ifdef BENDER_NP_TEST_LIFECYCLE
static inline BNNurseryLifecycle bn_life_fixture(BenderSlabState *ss, void *page) {
    BenderNurseryPageEntry *e = bender_np_lookup(&ss->nursery_pages, page);
    if (!e || !e->generation || !e->extent_exact || !e->extent_slot ||
        e->extent_end < e->extent_start ||
        (e->extent_end - e->extent_start) / e->extent_slot != e->extent_count ||
        (e->extent_end - e->extent_start) % e->extent_slot) abort();
    if (e->lifecycle_unlisted || e->lifecycle_debt) abort();
    bender_np_unlisted_mark(&ss->nursery_pages, page);
    BNNurseryLifecycle life = {page, e->generation};
    return life;
}
#endif
/* Preflight the entire extent before touching any intrusive link. Link in
 * ascending slot order, ahead of the existing destination (B5b: strings on
 * `strings`, tuples and structs on `objects`, as listed births file them);
 * repeat is a no-op. Eligible objects have no resource finalizer; no
 * accounting changes here. Handle-free so production can list a page even
 * after generation exhaustion. */
static inline size_t bn_life_list(BenderSlabState *ss, void *page,
                                  BenderGCObject **objects, BenderGCObject **strings) {
    BenderNurseryPageEntry *e = bender_np_lookup(&ss->nursery_pages, page);
    BenderSlabPage *p = page;
    if (!e) abort();
    if (!e->lifecycle_unlisted) return 0;
    if (!objects || !strings || p->class_index < 0 || p->class_index >= BENDER_SLAB_NCLASSES ||
        !e->extent_exact || !e->extent_slot ||
        e->extent_end > BENDER_SLAB_USABLE || e->extent_end < e->extent_start ||
        e->extent_slot != bender_slab_classes[p->class_index] ||
        (e->extent_end - e->extent_start) % e->extent_slot ||
        (e->extent_end - e->extent_start) / e->extent_slot != e->extent_count ||
        e->extent_count != (size_t)p->live) abort();
    for (size_t off = e->extent_start; off < e->extent_end; off += e->extent_slot) {
        BenderGCObject *h = (void *)((char *)BENDER_SLAB_SLOTS(p) + off);
        int type = h->flags & BENDER_MEM_TYPEBITS;
        if (type != BENDER_MEMORY_TUPLE && type != BENDER_MEMORY_STRUCT &&
            type != BENDER_MEMORY_STRING) abort();
    }
    for (size_t off = e->extent_end; off > e->extent_start;) {
        off -= e->extent_slot;
        BenderGCObject *h = (void *)((char *)BENDER_SLAB_SLOTS(p) + off);
        BenderGCObject **destination =
            (h->flags & BENDER_MEM_TYPEBITS) == BENDER_MEMORY_STRING ? strings : objects;
#ifndef BENDER_NP_TEST_LIFE_LINK
        h->data.next = *destination;
#endif
        *destination = h;
    }
    size_t count = e->extent_count;
#ifndef BENDER_NP_TEST_LIFE_UNLISTED
    bender_np_unlisted_clear(&ss->nursery_pages, page);
#endif
    return count;
}
static inline size_t bn_life_materialize(BenderSlabState *ss, BNNurseryLifecycle *life,
                                         BenderGCObject **destination) {
    (void) bn_life_entry(ss, life);
    return bn_life_list(ss, life->page, destination, destination);
}
/* Death/pending/quarantine callers choose their existing destination list;
 * no helper invents a second object list or changes the pressure ledger. */
static inline void bn_life_to_debt(BenderSlabState *ss, BNNurseryLifecycle *life,
                                   BenderGCObject **destination, unsigned reason) {
    bn_life_debt(ss, life, reason);
    bn_life_materialize(ss, life, destination);
}
static inline void bn_life_mixed(BenderSlabState *ss, BNNurseryLifecycle *life,
                                 BenderGCObject **destination) {
    bn_life_materialize(ss, life, destination);
#ifndef BENDER_NP_TEST_LIFE_MIXED
    bender_np_remove_teardown(&ss->nursery_pages, life->page);
#endif
    ((BenderSlabPage *)life->page)->mixed = 1;
    life->generation = 0;
}
/* Trim refuses pins; teardown may remove pinned metadata, after listing.
 * The existing storage owner, not this helper, frees the physical page. */
static inline int bn_life_remove(BenderSlabState *ss, BNNurseryLifecycle *life,
                                 BenderGCObject **destination, int teardown) {
    if (!teardown && bn_life_pinned(ss, life)) return 0;
    bn_life_materialize(ss, life, destination);
#ifndef BENDER_NP_TEST_LIFE_UNLINK
    if (teardown) bender_np_remove_teardown(&ss->nursery_pages, life->page);
    else bender_np_remove(&ss->nursery_pages, life->page);
#endif
    life->generation = 0;
    return 1;
}
#endif
#endif

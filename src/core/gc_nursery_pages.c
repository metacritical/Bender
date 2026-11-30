/* AI-authored C3a page-state side table; raw allocation, never GC allocation. */
#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "gc_nursery_pages.h"
#endif
#if BENDER_NURSERY_PAGES
static size_t np_hash(const void *p) {
    uint64_t x = (uint64_t) (uintptr_t) p >> 12;
    x ^= x >> 33; x *= UINT64_C(0xff51afd7ed558ccd);
    x ^= x >> 33; x *= UINT64_C(0xc4ceb9fe1a85ec53);
    return (size_t) (x ^ (x >> 33));
}
static size_t np_slot(BenderNurseryPages *t, const void *p) {
    size_t i = np_hash(p) & (t->capacity - 1);
    while (t->slots[i].page && t->slots[i].page != p)
        i = (i + 1) & (t->capacity - 1);
    return i;
}
BenderNurseryPageEntry *bender_np_lookup(BenderNurseryPages *t, const void *p) {
    if (!p || !t->count) return NULL;
    size_t i = np_slot(t, p);
    return t->slots[i].page ? t->slots + i : NULL;
}
static void np_grow(BenderNurseryPages *t) {
    size_t cap = t->capacity ? t->capacity * 2 : 16;
    if (cap < t->capacity || cap > SIZE_MAX / sizeof(*t->slots)) abort();
    BenderNurseryPageEntry *slots = bender_calloc(cap, sizeof(*slots));
    if (!slots) BENDER_OUT_OF_MEMORY;
    BenderNurseryPages n = {slots, t->count, cap};
    for (size_t i = 0; i < t->capacity; i++)
        if (t->slots[i].page) n.slots[np_slot(&n, t->slots[i].page)] = t->slots[i];
    bender_free(t->slots);
    *t = n;
}
void bender_np_create(BenderNurseryPages *t, void *p, uint32_t owner,
                      void *next, void *anchor) {
    if (!p || ((uintptr_t) p & 4095) || !owner || bender_np_lookup(t, p)) abort();
    BenderNurseryPageEntry *older = bender_np_lookup(t, next);
    if ((next && (!older || older->owner != owner)) || !anchor) abort();
    if ((t->count + 1) > t->capacity / 2) np_grow(t);
    BenderNurseryPageEntry e = {p, next, anchor, owner, BENDER_NP_OPEN};
    t->slots[np_slot(t, p)] = e;
    t->count++;
}
/* OPEN can roll over (SEALED), complete (RETIRED), or be promoted
 * (RETIRED_LISTED). SEALED can complete/promote. Retirement can only
 * promote; listed pages leave the table via remove, never reopen. Whole
 * dead reset is OPEN->OPEN and intentionally is not a state transition. */
void bender_np_transition(BenderNurseryPages *t, void *p, BenderNurseryPageState s) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, p);
    if (!e || !((e->state == BENDER_NP_OPEN &&
                   (s == BENDER_NP_SEALED || s == BENDER_NP_RETIRED || s == BENDER_NP_RETIRED_LISTED)) ||
                (e->state == BENDER_NP_SEALED &&
                   (s == BENDER_NP_RETIRED || s == BENDER_NP_RETIRED_LISTED)) ||
                (e->state == BENDER_NP_RETIRED && s == BENDER_NP_RETIRED_LISTED))) abort();
    e->state = s;
}
void bender_np_remove(BenderNurseryPages *t, void *p) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, p);
    if (!e) return;
    size_t i = (size_t) (e - t->slots);
    memset(e, 0, sizeof(*e));
    t->count--;
    /* Reinsert the cluster after the hole; no tombstones accumulate. */
    for (size_t j = (i + 1) & (t->capacity - 1); t->slots[j].page;
            j = (j + 1) & (t->capacity - 1)) {
        BenderNurseryPageEntry saved = t->slots[j];
        memset(t->slots + j, 0, sizeof(saved));
        t->slots[np_slot(t, saved.page)] = saved;
    }
    if (!t->count) bender_np_clear(t);
}
void bender_np_clear(BenderNurseryPages *t) {
    bender_free(t->slots);
    memset(t, 0, sizeof(*t));
}
size_t bender_np_entry_bytes(void) { return sizeof(BenderNurseryPageEntry); }
size_t bender_np_bytes(const BenderNurseryPages *t) {
    return t->capacity * sizeof(BenderNurseryPageEntry);
}
void bender_np_chain(BenderNurseryPages *t, void *head,
                     void (*visit)(const BenderNurseryPageEntry *, void *), void *ctx) {
    BenderNurseryPageEntry *first = bender_np_lookup(t, head);
    if (!head) return;
    if (!first || !visit) abort();
    uint32_t owner = first->owner;
    void *anchor = first->anchor;
    size_t n = 0;
    while (head) {
        BenderNurseryPageEntry *e = bender_np_lookup(t, head);
        if (!e || e->owner != owner || e->anchor != anchor || ++n > t->count) abort();
        visit(e, ctx);
        head = e->next;
    }
}
#endif

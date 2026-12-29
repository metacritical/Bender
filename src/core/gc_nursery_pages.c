/* AI-authored C3a page-state side table; raw allocation, never GC allocation. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "gc_nursery_pages.h"
#endif
#if BENDER_NURSERY_PAGES
/* AI-authored B3a: zero is invalid; exhaustion is permanent, including clear. */
static uint64_t np_generation(BenderNurseryPages *t) {
    t->summary_valid = 0;
    if (t->generation_exhausted || t->generation_clock == UINT64_MAX) {
        t->generation_exhausted = 1;
        for (size_t i = 0; i < t->capacity; i++) {
            t->slots[i].generation = t->slots[i].observed_generation = 0;
        }
        return 0;
    }
#ifdef BENDER_NP_TEST_REUSE_GENERATION
    return t->generation_clock ? t->generation_clock : ++t->generation_clock;
#else
    return ++t->generation_clock;
#endif
}
void bender_np_invalidate_page(BenderNurseryPages *t, void *p) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, p);
    if (e) e->generation = np_generation(t);
}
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
    BenderNurseryPages n = *t;
    n.slots = slots;
    n.capacity = cap;
    for (size_t i = 0; i < t->capacity; i++)
        if (t->slots[i].page) n.slots[np_slot(&n, t->slots[i].page)] = t->slots[i];
    bender_free(t->slots);
    *t = n;
}
BenderNurseryOwner *bender_np_owner(BenderNurseryPages *t, uint32_t owner) {
    if (!owner || !t->owner_capacity) return NULL;
    BenderNurseryOwner *r = t->owners[owner % t->owner_capacity];
    while (r && r->owner != owner) r = r->hash_next;
    return r;
}
static BenderNurseryOwner *np_owner_create(BenderNurseryPages *t, uint32_t owner) {
    BenderNurseryOwner *r = bender_np_owner(t, owner);
    if (r) return r;
    if (t->owner_count >= t->owner_capacity) {
        size_t cap = t->owner_capacity ? t->owner_capacity * 2 : 16;
        if (cap < t->owner_capacity || cap > SIZE_MAX / sizeof(*t->owners)) abort();
        BenderNurseryOwner **buckets = bender_calloc(cap, sizeof(*buckets));
        if (!buckets) BENDER_OUT_OF_MEMORY;
        for (size_t i = 0; i < t->owner_capacity; i++) {
            r = t->owners[i];
            while (r) {
                BenderNurseryOwner *next = r->hash_next;
                size_t j = r->owner % cap;
                r->hash_next = buckets[j]; buckets[j] = r;
                r = next;
            }
        }
        bender_free(t->owners);
        t->owners = buckets; t->owner_capacity = cap;
    }
    r = bender_calloc(1, sizeof(*r));
    if (!r) BENDER_OUT_OF_MEMORY;
    r->owner = owner;
    size_t i = owner % t->owner_capacity;
    r->hash_next = t->owners[i]; t->owners[i] = r;
    t->owner_count++;
    return r;
}
void bender_np_create(BenderNurseryPages *t, void *p, uint32_t owner,
                      void *next) {
    if (!p || ((uintptr_t) p & 4095) || !owner || bender_np_lookup(t, p)) abort();
    BenderNurseryOwner *r = np_owner_create(t, owner);
    BenderNurseryPageEntry *older = bender_np_lookup(t, next);
    if (next != r->head || (next && (!older || older->record != r))) abort();
    if ((t->count + 1) > t->capacity / 2) np_grow(t);
    BenderNurseryPageEntry e = {0};
    e.page = p; e.next = next; e.owner = owner; e.record = r;
    e.state = BENDER_NP_OPEN; e.extent_exact = 1;
    e.generation = np_generation(t);
    t->slots[np_slot(t, p)] = e;
    if (next) bender_np_lookup(t, next)->prev = p;
    else r->tail = p;
    r->head = p;
    t->count++;
}
void bender_np_retire_owner(BenderNurseryPages *t, uint32_t owner) {
    BenderNurseryOwner *r = bender_np_owner(t, owner);
    if (!r) return;
    void *p = r->head;
    while (p) {
        BenderNurseryPageEntry *e = bender_np_lookup(t, p);
        if (!e || e->record != r) abort();
        /* B5b: death and teardown materialize first; never strand objects. */
        if (e->lifecycle_unlisted) {
            fprintf(stderr, "nursery pages: retiring owner with unlisted page %p\n", p);
            abort();
        }
        p = e->next;
        bender_np_invalidate_page(t, e->page);
        e->state = BENDER_NP_RETIRED_LISTED;
        e->record = NULL; e->next = NULL; e->prev = NULL;
        e->empty_class = 0; e->empty_next = e->empty_prev = NULL;
    }
    BenderNurseryOwner **link = &t->owners[owner % t->owner_capacity];
    while (*link != r) link = &(*link)->hash_next;
    *link = r->hash_next;
    bender_free(r); t->owner_count--;
}
/* OPEN can roll over (SEALED), complete (RETIRED), or be promoted
 * (RETIRED_LISTED). SEALED can complete/promote. Retirement can only
 * promote; listed pages leave the table via remove, never reopen.
 * Wholly empty SEALED pages reopen only through take_empty; OPEN pages can
 * reset in place without a state transition. */
void bender_np_transition(BenderNurseryPages *t, void *p, BenderNurseryPageState s) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, p);
    if (!e || !((e->state == BENDER_NP_OPEN &&
                   (s == BENDER_NP_SEALED || s == BENDER_NP_RETIRED || s == BENDER_NP_RETIRED_LISTED)) ||
                (e->state == BENDER_NP_SEALED &&
                   (s == BENDER_NP_RETIRED || s == BENDER_NP_RETIRED_LISTED)) ||
                (e->state == BENDER_NP_RETIRED && s == BENDER_NP_RETIRED_LISTED))) abort();
#ifndef BENDER_NP_TEST_SKIP_EXIT_BUMP
    if (s != BENDER_NP_SEALED) bender_np_invalidate_page(t, p);
#endif
    e->state = s;
}
/* AI-authored: page addresses, not unstable table-entry pointers, link the
 * owner-local ready lists. Release calls this only after live reaches zero;
 * quarantine retains occupancy until its actual drain. */
static void np_unempty(BenderNurseryPages *t, BenderNurseryPageEntry *e) {
    if (!e->empty_class) return;
    if (e->empty_prev) bender_np_lookup(t, e->empty_prev)->empty_next = e->empty_next;
    else e->record->empty[e->empty_class - 1] = e->empty_next;
    if (e->empty_next) bender_np_lookup(t, e->empty_next)->empty_prev = e->empty_prev;
    e->empty_next = e->empty_prev = NULL;
    e->empty_class = 0;
}
void bender_np_empty(BenderNurseryPages *t, void *p, int cls) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, p);
    if (!e || e->state != BENDER_NP_SEALED || !e->record || e->empty_class) return;
    e->empty_class = cls + 1;
    e->empty_next = e->record->empty[cls];
    if (e->empty_next) bender_np_lookup(t, e->empty_next)->empty_prev = p;
    e->record->empty[cls] = p;
}
void *bender_np_take_empty(BenderNurseryPages *t, BenderNurseryOwner *r, int cls) {
    if (!r || !r->empty[cls]) return NULL;
    BenderNurseryPageEntry *e = bender_np_lookup(t, r->empty[cls]);
    if (!e || e->record != r || e->state != BENDER_NP_SEALED) abort();
    np_unempty(t, e);
    bender_np_invalidate_page(t, e->page);
    e->state = BENDER_NP_OPEN;
    /* B5b: debt is sticky for a page generation. A new generation starts
     * only with live == 0, and B3c keeps quarantined slots counted in live,
     * so every quarantine debt has been discharged by an actual free. Death
     * and pending debt belong to retired pages, which never come back here. */
    if (e->lifecycle_unlisted || (e->lifecycle_debt & ~(unsigned) BN_LIFE_QUARANTINE_BIT)) abort();
    e->lifecycle_debt = 0; e->lifecycle_fresh = 0;
    return e->page;
}
static void np_remove(BenderNurseryPages *t, void *p, int teardown) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, p);
    if (!e) return;
    /* B5b: removal (trim, page free, mixed exit, teardown) needs listed
     * objects; an unlisted page must be materialized first. */
    if (e->lifecycle_unlisted) {
        fprintf(stderr, "nursery pages: removing unlisted page %p\n", p);
        abort();
    }
    BenderNurseryOwner *r = e->record;
    np_unempty(t, e);
    if (r) {
        if (!teardown) {
            for (size_t k = 0; k < BENDER_SLAB_NCLASSES; k++)
                if (r->current[k] == p) abort();
        }
        if (e->prev) bender_np_lookup(t, e->prev)->next = e->next;
        else r->head = e->next;
        if (e->next) bender_np_lookup(t, e->next)->prev = e->prev;
        else r->tail = e->prev;
        for (size_t k = 0; k < BENDER_SLAB_NCLASSES; k++) {
            if (r->current[k] == p) r->current[k] = NULL;
            if (r->alternate[k] == p) r->alternate[k] = NULL;
        }
    }
    bender_np_invalidate_page(t, p);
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
}
void bender_np_remove(BenderNurseryPages *t, void *p) { np_remove(t, p, 0); }
void bender_np_remove_teardown(BenderNurseryPages *t, void *p) { np_remove(t, p, 1); }
void bender_np_clear(BenderNurseryPages *t) {
    if (t->unlisted_head || t->unlisted_pages || t->unlisted_objects) abort();
    for (size_t i = 0; i < t->owner_capacity; i++) {
        BenderNurseryOwner *r = t->owners[i];
        while (r) {
            BenderNurseryOwner *next = r->hash_next;
            bender_free(r); r = next;
        }
    }
    uint64_t clock = np_generation(t);
    int exhausted = t->generation_exhausted;
    bender_free(t->owners);
    bender_free(t->slots);
    memset(t, 0, sizeof(*t));
    t->generation_clock = clock; t->generation_exhausted = exhausted;
}
/* AI-authored B2a: validity is committed only after a complete FULL walk. */
void bender_np_summary_begin(BenderNurseryPages *t, uint64_t collection) {
    t->summary_valid = 0;
    t->summary_collection = collection;
    t->observed_clock = t->generation_clock;
    t->observed_count = 0;
    for (size_t i = 0; i < t->capacity; i++) {
        BenderNurseryPageEntry *e = t->slots + i;
        if (!e->page) continue;
#ifndef BENDER_NP_TEST_OMIT_REGISTRY
        t->observed_count++;
#endif
        e->observed_generation = e->generation;
    }
#ifndef BENDER_NP_TEST_SKIP_SUMMARY_RESET
    for (size_t i = 0; i < t->capacity; i++) {
        BenderNurseryPageEntry *e = t->slots + i;
        e->inbound = BENDER_NP_NONE;
        e->source_vm = e->source_generation = 0;
        e->source_owner = 0; e->source_page = NULL;
    }
#endif
}
void bender_np_summary_edge(BenderNurseryPages *t, void *target,
                           uint64_t vm, uint32_t owner, void *page, int ordinary) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, target);
    if (!e) return;
    int state = !ordinary || !owner || !page ? BENDER_NP_UNKNOWN :
        owner == e->owner ? BENDER_NP_NONE : BENDER_NP_FOREIGN;
#ifdef BENDER_NP_TEST_FOREIGN_NONE
    if (state == BENDER_NP_FOREIGN) state = BENDER_NP_NONE;
#endif
#ifdef BENDER_NP_TEST_UNKNOWN_NONE
    if (state == BENDER_NP_UNKNOWN) state = BENDER_NP_NONE;
#endif
    if (state > (int)e->inbound) {
        e->inbound = state; e->source_vm = vm; e->source_owner = owner;
        BenderNurseryPageEntry *source = bender_np_lookup(t, page);
        e->source_page = page; e->source_generation = source ? source->generation : 0;
    }
}
/* AI-authored B2b stack provenance has an owner identity but no source page. */
void bender_np_summary_owner_edge(BenderNurseryPages *t, void *target,
                                 uint64_t vm, uint32_t owner) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, target);
    if (!e) return;
    int state = !owner ? BENDER_NP_UNKNOWN :
        owner == e->owner ? BENDER_NP_NONE : BENDER_NP_FOREIGN;
#ifdef BENDER_NP_TEST_STACK_SAME
    state = BENDER_NP_NONE;
#endif
    if (state > (int)e->inbound) {
        e->inbound = state; e->source_vm = vm; e->source_owner = owner;
        e->source_page = NULL; e->source_generation = 0;
    }
}
int bender_np_summary_safe(const BenderNurseryPages *t) {
    if (!t->summary_valid) return 0;
    for (size_t i = 0; i < t->capacity; i++)
        if (t->slots[i].page && t->slots[i].inbound != BENDER_NP_NONE) return 0;
    return 1;
}
uint64_t bender_np_generation_evidence(const BenderNurseryPages *t) {
    if (!t->summary_valid || t->generation_exhausted ||
            !t->generation_clock || t->observed_clock != t->generation_clock) return 0;
    for (size_t i = 0; i < t->capacity; i++) {
        const BenderNurseryPageEntry *e = t->slots + i;
#ifndef BENDER_NP_TEST_ACCEPT_STALE
        if (e->page && (!e->generation || e->generation != e->observed_generation)) return 0;
#endif
    }
    return t->generation_clock;
}
int bender_np_registry_evidence(const BenderNurseryPages *t) {
    size_t n = 0;
    if (!bender_np_generation_evidence(t)) return 0;
    for (size_t i = 0; i < t->capacity; i++) if (t->slots[i].page) n++;
    return n == t->count && n == t->observed_count;
}
size_t bender_np_entry_bytes(void) { return sizeof(BenderNurseryPageEntry); }
size_t bender_np_bytes(const BenderNurseryPages *t) {
    return t->capacity * sizeof(BenderNurseryPageEntry) +
        t->owner_capacity * sizeof(*t->owners) +
        t->owner_count * sizeof(BenderNurseryOwner);
}
void bender_np_chain(BenderNurseryPages *t, void *head,
                     void (*visit)(const BenderNurseryPageEntry *, void *), void *ctx) {
    BenderNurseryPageEntry *first = bender_np_lookup(t, head);
    if (!head) return;
    if (!first || !visit) abort();
    uint32_t owner = first->owner;
    BenderNurseryOwner *record = first->record;
    void *prev = first->prev;
    size_t n = 0, limit = t->count;
    while (head) {
        BenderNurseryPageEntry *e = bender_np_lookup(t, head);
        if (!e || e->owner != owner || e->record != record ||
                e->prev != prev || ++n > limit) abort();
        void *next = e->next;
        visit(e, ctx);
        if (bender_np_lookup(t, head)) prev = head;
        head = next;
    }
}
#endif
#if BENDER_NURSERY_PAGES
/* AI-authored B3c: slot-storage-relative extents are independent of lists. */
void bender_np_extent_reset(BenderNurseryPages *t, void *p) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, p);
    if (!e) return;
    e->extent_start = e->extent_end = e->extent_count = e->extent_slot = 0;
    e->extent_exact = 1; t->summary_valid = 0;
}
void bender_np_extent_alloc(BenderNurseryPages *t, void *p, size_t off, size_t slot) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, p);
    if (!e) return;
    t->summary_valid = 0;
    if (!slot || off != e->extent_end || (e->extent_slot && e->extent_slot != slot) || off > SIZE_MAX - slot) { e->extent_exact = 0; return; }
    e->extent_slot = slot; e->extent_end = off + slot; e->extent_count++;
}
void bender_np_extent_release(BenderNurseryPages *t, void *p, size_t off) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, p);
    if (!e) return;
    t->summary_valid = 0;
    if (!e->extent_slot || off < e->extent_start || off >= e->extent_end || (off - e->extent_start) % e->extent_slot || !e->extent_count) e->extent_exact = 0;
    else e->extent_count--;
}
int bender_np_extent_evidence(const BenderNurseryPages *t) {
    for (size_t i = 0; i < t->capacity; i++) {
        const BenderNurseryPageEntry *e = t->slots + i;
        if (e->page && (!e->extent_exact || e->extent_start > e->extent_end ||
                (e->extent_end && (!e->extent_slot || (e->extent_end - e->extent_start) % e->extent_slot || e->extent_count > (e->extent_end - e->extent_start) / e->extent_slot)))) return 0;
    }
    return 1;
}
/* AI-authored B5b: the unlisted list mirrors the empty lists, linking page
 * addresses so table rehashing never invalidates it. */
void bender_np_unlisted_mark(BenderNurseryPages *t, void *p) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, p);
    if (!e || e->lifecycle_unlisted || e->unlisted_next || e->unlisted_prev) abort();
    e->lifecycle_unlisted = 1; e->lifecycle_fresh = 1;
    e->unlisted_next = t->unlisted_head;
    if (e->unlisted_next) bender_np_lookup(t, e->unlisted_next)->unlisted_prev = p;
    t->unlisted_head = p;
    t->unlisted_pages++;
    t->unlisted_objects += e->extent_count;
}
void bender_np_unlisted_clear(BenderNurseryPages *t, void *p) {
    BenderNurseryPageEntry *e = bender_np_lookup(t, p);
    if (!e || !e->lifecycle_unlisted || !t->unlisted_pages ||
            t->unlisted_objects < e->extent_count) abort();
    if (e->unlisted_prev) bender_np_lookup(t, e->unlisted_prev)->unlisted_next = e->unlisted_next;
    else if (t->unlisted_head == p) t->unlisted_head = e->unlisted_next;
    else abort();
    if (e->unlisted_next) bender_np_lookup(t, e->unlisted_next)->unlisted_prev = e->unlisted_prev;
    e->unlisted_next = e->unlisted_prev = NULL;
    e->lifecycle_unlisted = 0;
    t->unlisted_pages--;
    t->unlisted_objects -= e->extent_count;
}
#endif

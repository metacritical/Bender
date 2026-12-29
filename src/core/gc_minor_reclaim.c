/* AI-authored: memory reclamation at minor collections.
 *
 * Diagnosis (docs/internals/gc-promotion-policy.md): a minor collection used
 * to unlink its dead young blocks into the sweep quarantine, and only the
 * next major drained it (the cap drain, bender_quarantine_maybe_drain, never
 * had a caller; it is removed). Minors therefore freed no memory at all: binarytrees peaked at 438
 * MiB for about 30 MB of live data, all of it dead blocks waiting for a major
 * whose trigger scales with the live set.
 *
 * The quarantine exists for weak references and threaded abstracts: a weak
 * entry must be judged against the referent's intact header before its slot
 * can be reused, and the major's threaded-abstract pass reads quarantined
 * abstract headers. So a minor now
 *
 *   1. clears, before its sweep, every weak entry whose referent the sweep
 *      will free (the sweep's own predicate: unmarked, on a young page that
 *      passes the owner filter), in every weak container of this VM, found
 *      through a registry rather than the fiber census;
 *   2. lets the sweep release dead blocks at once (deinit and slot release,
 *      as the string heap always did), except abstracts, which stay
 *      quarantined until the next major exactly as before;
 *   3. returns the slab pages the sweep emptied to the arena, so the bump
 *      allocator reuses them (no OS trim here; majors keep doing that).
 *
 * Weak entries to unreachable objects are therefore cleared at minors rather
 * than at the next major, which is allowed collection-timing behavior. If the
 * registry cannot grow (out of memory) minors fall back to the old behavior:
 * quarantine everything until the next major. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "gc_internal.h"
#include "gc_minor_reclaim.h"
#include "util.h"
#endif

#define BENDER_WEAK_TOMB ((void *) (uintptr_t) 1)

static size_t bender_weak_slot(void *mem, size_t cap) {
    uintptr_t k = (uintptr_t) mem;
    k ^= k >> 17;
    k *= (uintptr_t) 0xed5ad4bbU;
    k ^= k >> 11;
    return (size_t) k & (cap - 1);
}

/* Rebuild at twice the live count (at least 64), dropping tombstones. */
static int bender_weak_rehash(size_t want) {
    size_t cap = 64;
    while (cap < want * 2) cap *= 2;
    void **nset = (void **) calloc(cap, sizeof(void *));
    if (NULL == nset) return 0;
    for (size_t i = 0; i < bender_vm.gc_weak_cap; i++) {
        void *m = bender_vm.gc_weak_set[i];
        if (NULL == m || BENDER_WEAK_TOMB == m) continue;
        size_t j = bender_weak_slot(m, cap);
        while (NULL != nset[j]) j = (j + 1) & (cap - 1);
        nset[j] = m;
    }
    free(bender_vm.gc_weak_set);
    bender_vm.gc_weak_set = nset;
    bender_vm.gc_weak_cap = cap;
    bender_vm.gc_weak_used = bender_vm.gc_weak_count;
    return 1;
}

void bender_gc_weak_born(void *mem) {
    if (bender_vm.gc_weak_lost) return;
    if ((bender_vm.gc_weak_used + 1) * 2 > bender_vm.gc_weak_cap &&
            !bender_weak_rehash(bender_vm.gc_weak_count + 1)) {
        /* Unregistered weak container: minors can no longer clear every
         * weak entry, so they stop releasing (see the file comment). */
        bender_vm.gc_weak_lost = 1;
        return;
    }
    size_t cap = bender_vm.gc_weak_cap;
    size_t j = bender_weak_slot(mem, cap);
    while (NULL != bender_vm.gc_weak_set[j]) j = (j + 1) & (cap - 1);
    bender_vm.gc_weak_set[j] = mem;
    bender_vm.gc_weak_count++;
    bender_vm.gc_weak_used++;
}

void bender_gc_weak_dead(void *mem) {
    size_t cap = bender_vm.gc_weak_cap;
    if (0 == cap) return;
    size_t j = bender_weak_slot(mem, cap);
    for (size_t n = 0; n < cap && NULL != bender_vm.gc_weak_set[j]; n++) {
        if (bender_vm.gc_weak_set[j] == mem) {
            bender_vm.gc_weak_set[j] = BENDER_WEAK_TOMB;
            bender_vm.gc_weak_count--;
            return;
        }
        j = (j + 1) & (cap - 1);
    }
}

void bender_gc_weak_registry_free(void) {
    free(bender_vm.gc_weak_set);
    bender_vm.gc_weak_set = NULL;
    bender_vm.gc_weak_cap = 0;
    bender_vm.gc_weak_count = 0;
    bender_vm.gc_weak_used = 0;
    bender_vm.gc_weak_lost = 0;
}

/* The GC header behind a value, or NULL for immediates (the same mapping as
 * bender_check_liveref). */
static BenderGCObject *bender_weak_referent(Bender x) {
    switch (bender_type(x)) {
        default:
            return NULL;
        case BENDER_ARRAY:
        case BENDER_TABLE:
        case BENDER_FUNCTION:
        case BENDER_BUFFER:
        case BENDER_FIBER:
            return (BenderGCObject *) bender_unwrap_pointer(x);
        case BENDER_STRING:
        case BENDER_SYMBOL:
        case BENDER_KEYWORD:
            return (BenderGCObject *) bender_string_head(bender_unwrap_string(x));
        case BENDER_ABSTRACT:
            return bender_abstract_gcobject(bender_unwrap_abstract(x));
        case BENDER_TUPLE:
            return (BenderGCObject *) bender_tuple_head(bender_unwrap_tuple(x));
        case BENDER_STRUCT:
            return (BenderGCObject *) bender_struct_head(bender_unwrap_struct(x));
    }
}

/* Will the coming minor sweep release this referent? Exactly the free test
 * of bender_sweep_list for a minor (plus the abstract exception), so every
 * block the sweep releases has had its weak entries cleared first. Clearing
 * an entry whose referent is not on a swept list is still correct: an
 * unmarked young block is unreachable after a minor's mark. */
static int bender_weak_doomed(Bender x, uint32_t only_owner) {
    BenderGCObject *h = bender_weak_referent(x);
    if (NULL == h) return 0;
    int32_t flags = h->flags;
    if (flags & BENDER_MEM_DISABLED) return 0;
#ifndef BENDER_GEN_TEST_WEAK_OLD
    /* AI-authored (G1 Step 5.4, design 3.5): a generational minor never
     * stamps an old referent and never frees it, so it is judged only at
     * majors. Tested before the stamp, which an old object never carries. */
    if (flags & BENDER_MEM_OLD) return 0;
#endif
    if (bender_gc_reachable(h)) return 0;
    int type = flags & BENDER_MEM_TYPEBITS;
    if (BENDER_MEMORY_FIBER == type || BENDER_MEMORY_ABSTRACT == type ||
            BENDER_MEMORY_THREADED_ABSTRACT == type) return 0;
    return bender_slab_page_sweepable(bender_slab_page_for(h), 1, only_owner);
}

static void bender_weak_drop_minor(BenderGCObject *c, uint32_t only_owner) {
    int type = c->flags & BENDER_MEM_TYPEBITS;
    if (BENDER_MEMORY_ARRAY_WEAK == type) {
        BenderArray *array = (BenderArray *) c;
        for (int32_t i = 0; i < array->count; i++) {
            if (bender_weak_doomed(array->data[i], only_owner))
                array->data[i] = bender_wrap_nil();
        }
        return;
    }
    BenderTable *table = (BenderTable *) c;
    int check_values = (type == BENDER_MEMORY_TABLE_WEAKV) || (type == BENDER_MEMORY_TABLE_WEAKKV);
    int check_keys = (type == BENDER_MEMORY_TABLE_WEAKK) || (type == BENDER_MEMORY_TABLE_WEAKKV);
    BenderKV *end = table->data + table->capacity;
    for (BenderKV *kvs = table->data; kvs < end; kvs++) {
        if (bender_checktype(kvs->key, BENDER_NIL)) continue;
        if ((check_keys && bender_weak_doomed(kvs->key, only_owner)) ||
                (check_values && bender_weak_doomed(kvs->value, only_owner))) {
            /* The major weak-drop's removal, without the search. */
            table->count--;
            table->deleted++;
            kvs->key = bender_wrap_nil();
            kvs->value = bender_wrap_false();
        }
    }
}

void bender_gc_minor_sweep_begin(uint32_t only_owner) {
    bender_vm.gc_minor_release = 0;
    if (bender_vm.gc_weak_lost) return;
    for (size_t i = 0; i < bender_vm.gc_weak_cap && bender_vm.gc_weak_count > 0; i++) {
        void *m = bender_vm.gc_weak_set[i];
        if (NULL == m || BENDER_WEAK_TOMB == m) continue;
        bender_weak_drop_minor((BenderGCObject *) m, only_owner);
    }
    bender_vm.gc_minor_release = 1;
}

/* Hand the emptied pages back once enough of them have accumulated:
 * max(64, listed/8) since the last pass. The pass is O(listed pages + free
 * list slots), so this keeps it proportional to the memory reclaimed, and a
 * scoped minor that empties a page or two (one actor among a million) never
 * walks the whole page list. */
void bender_gc_minor_sweep_end(void) {
    bender_vm.gc_minor_release = 0;
    size_t want = bender_vm.gc_pages_listed / 8;
    if (want < 64) want = 64;
    if (bender_vm.gc_pages_emptied < want) return;
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    bender_vm.gc_pages_listed = bender_slab_trim_pages_ex(ss, 0);
    bender_vm.gc_pages_emptied = 0;
    if (bender_heap_verify_on()) bender_slab_trim_verify(ss);
}

/* Promotion pacing. Garbage on old pages is only freed by a major, and the
 * major trigger counts all allocation against the live block count, which a
 * workload whose minors reclaim nearly everything never reaches. So the old
 * generation is paced by itself too: once a global minor has promoted more
 * bytes than were live after the last major (at least gc_interval), the
 * next global minor runs as a major instead. A minor's promotion is bounded
 * by the bytes it kept, so this caps old-page garbage at about the post-major
 * live size without an extra test in the allocation path. */
void bender_gc_promoted(size_t bytes) {
    bender_vm.gc_promoted += bytes;
}

int bender_gc_promotion_due(void) {
    size_t limit = bender_vm.gc_live_bytes;
    if (limit < bender_vm.gc_interval) limit = bender_vm.gc_interval;
    return bender_vm.gc_promoted > 0 && bender_vm.gc_promoted >= limit;
}

void bender_gc_major_done(void) {
    size_t live = 0;
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL != ss) {
        for (int i = 0; i < BENDER_SLAB_NCLASSES; i++)
            for (BenderSlabPage *p = ss->pages[i]; NULL != p; p = p->next)
                live += (size_t) p->live * bender_slab_classes[i];
    }
    bender_vm.gc_live_bytes = live;
    bender_vm.gc_promoted = 0;
}

void bender_gc_minor_pages_reset(size_t listed) {
    bender_vm.gc_pages_listed = listed;
    bender_vm.gc_pages_emptied = 0;
}

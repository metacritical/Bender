/* AI-authored test-only bounded requested-byte accounting. */
#include "compact_footprint_ledger_table.h"

_Static_assert(sizeof(uintptr_t) <= sizeof(uint64_t), "key hash needs <=64-bit integers");
_Static_assert((CLT_BUCKETS & (CLT_BUCKETS - 1)) == 0, "power-of-two bucket count");

uint32_t clt_bucket(uintptr_t key) {
    uint64_t x = (uint64_t) key;
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return (uint32_t) ((x ^ (x >> 31)) & (CLT_BUCKETS - 1u));
}

typedef struct {
    uint32_t bucket, index, prev;
    unsigned depth;
} Match;

static Match find(const CLT *t, uintptr_t key) {
    Match m = {.bucket = clt_bucket(key)};
    m.index = t->heads[m.bucket];
    while (m.index && m.depth < CLT_PROBES) {
        if (t->slots[m.index - 1].key == key) return m;
        m.prev = m.index;
        m.index = t->slots[m.index - 1].next;
        ++m.depth;
    }
    return m;
}

static bool refuse(CLT *t, CLTFault fault) {
    t->fault = fault; /* Mutating entry points check the latch first. */
    return false;
}

static void unlink_key(CLT *t, Match m) {
    uint32_t next = t->slots[m.index - 1].next;
    if (m.prev) t->slots[m.prev - 1].next = next;
    else t->heads[m.bucket] = next;
}

static void link_key(CLT *t, uint32_t bucket, uint32_t i, uintptr_t key, size_t bytes) {
    t->slots[i - 1] = (CLTSlot){key, bytes, t->heads[bucket]};
    t->heads[bucket] = i;
}

static void account(CLT *t, size_t current) {
    t->current = current;
    if (current > t->peak) t->peak = current;
    if (current > t->phase_peak[t->phase]) t->phase_peak[t->phase] = current;
}

bool clt_alloc(CLT *t, uintptr_t key, size_t bytes) {
    if (t->fault) return false;
    if (!key) return true;
    Match m = find(t, key);
    if (m.depth == CLT_PROBES) return refuse(t, CLT_PROBE_CAP);
    if (m.index) return refuse(t, CLT_DUPLICATE);
    if (!t->free_head && t->used == CLT_SLOTS) return refuse(t, CLT_SLOT_CAP);
    if (bytes > SIZE_MAX - t->current) return refuse(t, CLT_BYTES);
    if (t->allocations == SIZE_MAX) return refuse(t, CLT_COUNTER);

    uint32_t i = t->free_head;
    if (i) t->free_head = t->slots[i - 1].next;
    else i = ++t->used;
    link_key(t, m.bucket, i, key, bytes);
    ++t->live;
    ++t->allocations;
    account(t, t->current + bytes);
    return true;
}

bool clt_calloc(CLT *t, uintptr_t key, size_t count, size_t unit) {
    if (t->fault) return false;
    /* Unrepresentable requests refuse even on a NULL result. */
    if (unit && count > SIZE_MAX / unit) return refuse(t, CLT_BYTES);
    return clt_alloc(t, key, count * unit);
}

bool clt_free(CLT *t, uintptr_t key) {
    if (t->fault) return false;
    if (!key) return true;
    Match m = find(t, key);
    if (m.index && m.depth == CLT_PROBES) return refuse(t, CLT_PROBE_CAP);
    if (!m.index) return refuse(t, CLT_MISSING);
    size_t bytes = t->slots[m.index - 1].bytes;
    if (bytes > t->current) return refuse(t, CLT_BYTES);
    if (!t->live || t->retires == SIZE_MAX) return refuse(t, CLT_COUNTER);

    unlink_key(t, m);
    t->slots[m.index - 1] = (CLTSlot){0, 0, t->free_head};
    t->free_head = m.index;
    --t->live;
    ++t->retires;
    t->current -= bytes;
    return true;
}

bool clt_realloc(CLT *t, uintptr_t old_key, uintptr_t new_key, size_t bytes) {
    if (t->fault) return false;
    if (!old_key) return clt_alloc(t, new_key, bytes);
    Match old = find(t, old_key);
    if (old.index && old.depth == CLT_PROBES) return refuse(t, CLT_PROBE_CAP);
    if (!old.index) return refuse(t, CLT_MISSING);
    if (!new_key) return true; /* Qualified allocator failure retains old. */

    bool moved = new_key != old_key;
    Match dest = {0};
    if (moved) {
        dest = find(t, new_key);
        if (dest.index)
            return refuse(t, dest.depth == CLT_PROBES ? CLT_PROBE_CAP : CLT_DUPLICATE);
        /* If in the same bucket, removing old leaves room for the new key. */
        if (dest.depth == CLT_PROBES && dest.bucket != old.bucket)
            return refuse(t, CLT_PROBE_CAP);
    }
    size_t old_bytes = t->slots[old.index - 1].bytes;
    if (old_bytes > t->current) return refuse(t, CLT_BYTES);
    size_t remaining = t->current - old_bytes;
    if (bytes > SIZE_MAX - remaining) return refuse(t, CLT_BYTES);
    if (t->resizes == SIZE_MAX) return refuse(t, CLT_COUNTER);

    /* No fallible steps remain. After unlink, link reads the updated head
     * even when moving a head/middle/tail within its current bucket. */
    if (moved) {
        unlink_key(t, old);
        link_key(t, dest.bucket, old.index, new_key, bytes);
    } else {
        t->slots[old.index - 1].bytes = bytes;
    }
    ++t->resizes;
    account(t, remaining + bytes);
    return true;
}

bool clt_next_phase(CLT *t) {
    if (t->fault) return false;
    if (t->phase == CLT_PHASES - 1u) return refuse(t, CLT_PHASE_CAP);
    t->phase_peak[++t->phase] = t->current;
    return true;
}

bool clt_lookup(const CLT *t, uintptr_t key, size_t *bytes) {
    if (!key) return false;
    Match m = find(t, key);
    if (!m.index || m.depth == CLT_PROBES) return false;
    if (bytes) *bytes = t->slots[m.index - 1].bytes;
    return true;
}

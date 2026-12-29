/* AI-authored callback record/replay and independent completeness oracle.
 * Peak accounting is logical requested bytes, not an RSS bound.
 * No object is dereferenced during replay. Collection exclusion prevents
 * switching VMs; state lives in BenderVM, not a process/thread singleton.
 * Failure is sticky and replay returns indeterminate, never a partial PASS. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "gc_nursery.h"
#include "gc_internal.h"
#include "compile.h"
#include "vector.h"
#include "proc.h"
#include "fiber.h"
#include "ev.h"
#include "record.h"
#endif
#if BENDER_NURSERY_COUNT
typedef struct { void *holder; int kind; size_t parent, next, first, last; } BNDispatch;
typedef struct { BenderNurseryEdge edge; size_t next; } BNRecord;
typedef struct { void *head; uint64_t collection; size_t count; int seen; } BNMark;
typedef struct {
    BenderNurseryStats stats;
    BNMark *marks;
    size_t mc, mn;
    uint64_t collection;
    size_t census_partition[4], census_reasons[12], census_occupied;
    BNDispatch *dispatch;
    BNRecord *edge;
    size_t dc, ec, current, root_count;
    size_t *index, ic;
} BNState;
static void bn_fail(BNState *s) {
    if (!s->stats.incomplete) bender_gc_diag_printf("nursery scaffolding: indeterminate (cap or OOM)\n");
    s->stats.incomplete = 1;
#if BENDER_NURSERY_PAGES
    if (bender_vm.slab_state) ((BenderSlabState *)bender_vm.slab_state)->nursery_pages.summary_valid = 0;
#endif
#line 36
}
static int bn_grow(BNState *s, void **p, size_t *cap, size_t item) {
    size_t n = *cap ? *cap * 2 : 16;
    if (n < *cap || n > SIZE_MAX / item ||
        (n - *cap) * item > s->stats.cap - s->stats.bytes) {
        bn_fail(s); return 0;
    }
    void *q = bender_realloc(*p, n * item);
    if (!q) { bn_fail(s); return 0; }
    s->stats.bytes += (n - *cap) * item;
    if (s->stats.bytes > s->stats.peak) s->stats.peak = s->stats.bytes;
    *p = q; *cap = n; return 1;
}
/* AI-authored first-stamp ledger. The nonwrapping per-VM serial is unrelated
 * to the compact production epoch. Entries are never carried across sessions. */
static size_t bn_mark_hash(void *p) { return ((uintptr_t)p >> 3) * (uintptr_t)2654435761U; }
static BNMark *bn_mark_find(BNState *s, void *p) {
    if (!s->mc) return NULL;
    size_t h = bn_mark_hash(p) & (s->mc - 1);
    while (s->marks[h].head) {
        if (s->marks[h].head == p) return &s->marks[h];
        h = (h + 1) & (s->mc - 1);
    }
    return NULL;
}
void bender_nursery_stamp(void *head) {
    BNState *s = bender_vm.nursery_record;
    if (!s || s->stats.incomplete) return;
#ifdef BENDER_NURSERY_TEST_DROP_STAMP
    if (!s->mn) { s->mn++; return; }
#endif
    if (!s->mc || (s->mn + 1) > s->mc / 2) {
        size_t oldcap = s->mc;
        BNMark *old = s->marks;
        s->marks = NULL;
        size_t cap = 0;
        /* Charge the full replacement while the old hash table is live. */
        cap = 0;
        if (oldcap) cap = oldcap;
        if (oldcap * sizeof(BNMark) > s->stats.cap - s->stats.bytes) {
            s->marks = old; bn_fail(s); return;
        }
        s->stats.bytes += oldcap * sizeof(BNMark);
        if (!bn_grow(s, (void **)&s->marks, &cap, sizeof(BNMark))) {
            s->marks = old; return;
        }
        memset(s->marks, 0, cap * sizeof(BNMark));
        s->mc = cap;
        for (size_t i = 0; i < oldcap; i++) if (old[i].head) {
            size_t h = bn_mark_hash(old[i].head) & (cap - 1);
            while (s->marks[h].head) h = (h + 1) & (cap - 1);
            s->marks[h] = old[i];
        }
        bender_free(old);
        s->stats.bytes -= oldcap * sizeof(BNMark);
    }
    size_t h = bn_mark_hash(head) & (s->mc - 1);
    while (s->marks[h].head && s->marks[h].head != head) h = (h + 1) & (s->mc - 1);
    BNMark *m = &s->marks[h];
    if (!m->head) { *m = (BNMark){head, s->collection, 0, 0}; s->mn++; }
    m->count++;
#ifdef BENDER_NURSERY_TEST_DUP_STAMP
    if (s->mn == 2) m->count++;
#endif
#ifdef BENDER_NURSERY_TEST_STALE_STAMP
    if (s->collection >= 17) m->collection = s->collection - 16;
#endif
}
void bender_nursery_begin(void) {
    const char *on = getenv("BENDER_NURSERY_COUNT");
    if (!on || strcmp(on, "1")) return;
    if (bender_vm.nursery_record) abort();
    BNState *s = bender_malloc(sizeof(*s));
    if (!s) { bender_gc_diag_printf("nursery scaffolding: state OOM\n"); abort(); }
    memset(s, 0, sizeof(*s));
    s->stats.cap = 256u * 1024u * 1024u;
    const char *limit = getenv("BENDER_NURSERY_CAP");
    if (limit) {
        char *end; unsigned long long n = strtoull(limit, &end, 10);
        if (!*limit || *end || *limit == '-' || n > SIZE_MAX) abort();
        s->stats.cap = (size_t)n;
    }
    s->stats.bytes = s->stats.peak = sizeof(*s);
    s->stats.dispatch_size = sizeof(BNDispatch);
    s->stats.edge_size = sizeof(BNRecord);
    if (bender_vm.nursery_collection == UINT64_MAX) abort();
    s->collection = ++bender_vm.nursery_collection;
    s->current = SIZE_MAX;
    s->root_count = bender_vm.root_count;
    bender_vm.nursery_record = s;
    if (s->stats.bytes > s->stats.cap) {
        bender_gc_diag_printf("nursery scaffolding: cap below control storage\n"); abort();
    }
}
void bender_nursery_end(void) {
    BNState *s = bender_vm.nursery_record;
    if (!s) return;
    bender_free(s->marks);
    bender_free(s->index); bender_free(s->dispatch); bender_free(s->edge); bender_free(s);
    bender_vm.nursery_record = NULL;
}
void bender_nursery_push(void *holder, int kind) {
    BNState *s = bender_vm.nursery_record;
    if (!s || s->stats.incomplete) return;
    if (s->stats.dispatches == s->dc &&
        !bn_grow(s, (void **)&s->dispatch, &s->dc, sizeof(BNDispatch))) return;
    size_t i = s->stats.dispatches++;
    s->dispatch[i] = (BNDispatch){holder, kind, s->current, SIZE_MAX, SIZE_MAX, SIZE_MAX};
    if (!s->ic || s->stats.dispatches > s->ic / 2) {
        if (!bn_grow(s, (void **)&s->index, &s->ic, sizeof(size_t))) return;
        for (size_t j = 0; j < s->ic; j++) s->index[j] = SIZE_MAX;
        for (size_t j = 0; j <= i; j++) {
            size_t h = (((uintptr_t)s->dispatch[j].holder >> 3) ^ (unsigned)s->dispatch[j].kind) & (s->ic - 1);
            s->dispatch[j].next = s->index[h]; s->index[h] = j;
        }
    } else {
        size_t h = (((uintptr_t)holder >> 3) ^ (unsigned)kind) & (s->ic - 1);
        s->dispatch[i].next = s->index[h]; s->index[h] = i;
    }
    s->current = i;
}
void bender_nursery_pop(void) {
    BNState *s = bender_vm.nursery_record;
    if (!s || s->stats.incomplete) return;
    if (s->current == SIZE_MAX) abort();
    s->current = s->dispatch[s->current].parent;
}
void bender_nursery_edge(BenderNurseryEdgeKind kind, Bender value, void *raw) {
    BNState *s = bender_vm.nursery_record;
#ifdef BENDER_NURSERY_TEST_DROP_SHALLOW
    if (kind == BN_SHALLOW) return;
#endif
    if (!s || s->stats.incomplete || s->current == SIZE_MAX) return;
    if (s->stats.edges == s->ec &&
        !bn_grow(s, (void **)&s->edge, &s->ec, sizeof(BNRecord))) return;
    size_t i = s->stats.edges++;
    s->edge[i] = (BNRecord){{kind, value, raw}, SIZE_MAX};
    BNDispatch *d = &s->dispatch[s->current];
    if (d->last != SIZE_MAX) s->edge[d->last].next = i;
    else d->first = i;
    d->last = i;
}
int bender_nursery_replay(void *holder, int kind, BenderNurseryEmit emit, void *ctx) {
    BNState *s = bender_vm.nursery_record;
    if (!s || s->stats.incomplete) return -1;
    int found = 0;
    if (!s->ic) return 0;
    size_t h = (((uintptr_t)holder >> 3) ^ (unsigned)kind) & (s->ic - 1);
    for (size_t i = s->index[h]; i != SIZE_MAX; i = s->dispatch[i].next) {
        if (s->dispatch[i].holder != holder || s->dispatch[i].kind != kind) continue;
        found = 1;
        for (size_t j = s->dispatch[i].first; j != SIZE_MAX; j = s->edge[j].next)
            emit(&s->edge[j].edge, ctx);
    }
    return found;
}
#ifndef BENDER_AMALG
#include "gc_nursery_walk.c"
#endif
BenderNurseryStats bender_nursery_stats(void) {
    BNState *s = bender_vm.nursery_record;
    BenderNurseryStats empty = {0};
    if (s) { s->stats.dispatch_capacity = s->dc; s->stats.edge_capacity = s->ec; }
    return s ? s->stats : empty;
}
#endif

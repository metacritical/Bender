/* AI-authored callback record/replay scaffolding. Not a completeness oracle.
 * No object is dereferenced during replay. Collection exclusion prevents
 * switching VMs; state lives in BenderVM, not a process/thread singleton.
 * Failure is sticky and replay returns indeterminate, never a partial PASS. */
#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "state.h"
#include "gc_nursery.h"
#endif
#if BENDER_NURSERY_COUNT
typedef struct { void *holder; int kind; size_t parent; } BNDispatch;
typedef struct { BenderNurseryEdge edge; size_t dispatch; } BNRecord;
typedef struct {
    BenderNurseryStats stats;
    BNDispatch *dispatch;
    BNRecord *edge;
    size_t dc, ec, current;
} BNState;
static void bn_fail(BNState *s) {
    if (!s->stats.incomplete) fprintf(stderr, "nursery scaffolding: indeterminate (cap or OOM)\n");
    s->stats.incomplete = 1;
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
    s->stats.peak = s->stats.bytes;
    *p = q; *cap = n; return 1;
}
void bender_nursery_begin(void) {
    const char *on = getenv("BENDER_NURSERY_COUNT");
    if (!on || strcmp(on, "1")) return;
    if (bender_vm.nursery_record) abort();
    BNState *s = bender_malloc(sizeof(*s));
    if (!s) { fprintf(stderr, "nursery scaffolding: state OOM\n"); abort(); }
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
    s->current = SIZE_MAX;
    bender_vm.nursery_record = s;
    if (s->stats.bytes > s->stats.cap) {
        fprintf(stderr, "nursery scaffolding: cap below control storage\n"); abort();
    }
}
void bender_nursery_end(void) {
    BNState *s = bender_vm.nursery_record;
    if (!s) return;
    bender_free(s->dispatch); bender_free(s->edge); bender_free(s);
    bender_vm.nursery_record = NULL;
}
void bender_nursery_push(void *holder, int kind) {
    BNState *s = bender_vm.nursery_record;
    if (!s || s->stats.incomplete) return;
    if (s->stats.dispatches == s->dc &&
        !bn_grow(s, (void **)&s->dispatch, &s->dc, sizeof(BNDispatch))) return;
    size_t i = s->stats.dispatches++;
    s->dispatch[i] = (BNDispatch){holder, kind, s->current};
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
    s->edge[s->stats.edges++] = (BNRecord){{kind, value, raw}, s->current};
}
int bender_nursery_replay(void *holder, int kind, BenderNurseryEmit emit, void *ctx) {
    BNState *s = bender_vm.nursery_record;
    if (!s || s->stats.incomplete) return -1;
    int found = 0;
    for (size_t i = 0; i < s->stats.dispatches; i++) {
        if (s->dispatch[i].holder != holder || s->dispatch[i].kind != kind) continue;
        found = 1;
        for (size_t j = 0; j < s->stats.edges; j++)
            if (s->edge[j].dispatch == i) emit(&s->edge[j].edge, ctx);
    }
    return found;
}
BenderNurseryStats bender_nursery_stats(void) {
    BNState *s = bender_vm.nursery_record;
    BenderNurseryStats empty = {0};
    if (s) { s->stats.dispatch_capacity = s->dc; s->stats.edge_capacity = s->ec; }
    return s ? s->stats : empty;
}
#endif

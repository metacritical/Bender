/* AI-authored R1 lifecycle model. Not a native admission boundary. */
#ifndef BENDER_NATIVE_PROVENANCE_MODEL_H
#define BENDER_NATIVE_PROVENANCE_MODEL_H
#ifndef BENDER_PROVENANCE_MODEL_TEST
#error "The provenance model is test-only, not a runtime feature"
#endif
#include <stdint.h>
#include <stdlib.h>

/* Weak keys are compared, never dereferenced. Exclusive heap ownership is a
 * caller contract; retired or stale snapshot aliases must not be used. */
typedef struct BenderProvRecord {
    const void *key, *descriptor;
    uint64_t incarnation, epoch;
    unsigned origin;
    struct BenderProvRecord *next;
} BenderProvRecord;
typedef struct BenderProvHeap {
    BenderProvRecord *records;
    uint64_t incarnation, epoch, limit;
    int disabled;
    void *(*allocate)(size_t);
    void (*release)(void *);
} BenderProvHeap;
enum { BENDER_PROV_EXPLICIT = 1, BENDER_PROV_DERIVED = 2 };

static BenderProvHeap *bender_prov_create(void *(*allocate)(size_t),
                                           void (*release)(void *), uint64_t limit) {
    BenderProvHeap *h = allocate(sizeof(*h));
    if (!h) return NULL;
    *h = (BenderProvHeap){0};
    h->allocate = allocate; h->release = release; h->limit = limit;
    if (!limit) h->disabled = 1;
    return h;
}
static void bender_prov_destroy(BenderProvHeap *h) {
    if (!h) return;
    BenderProvRecord *r = h->records;
    while (r) { BenderProvRecord *next = r->next; h->release(r); r = next; }
    h->release(h);
}
static BenderProvRecord *bender_prov_find(BenderProvHeap *h, const void *key) {
    BenderProvRecord *r;
    if (!h || !key) return NULL;
    for (r = h->records; r; r = r->next) if (r->key == key) return r;
    return NULL;
}
static void bender_prov_forget(BenderProvHeap *h, const void *key) {
    BenderProvRecord **p;
    if (!h) return;
    for (p = &h->records; *p; p = &(*p)->next) {
        if ((*p)->key == key) {
            BenderProvRecord *r = *p; *p = r->next; h->release(r); return;
        }
    }
}
static int bender_prov_allocate_def(BenderProvHeap *h, const void *key) {
    BenderProvRecord *r;
    if (!h || !key || h->disabled) return 0;
    /* Forget first, including on OOM: reused addresses never inherit trust. */
    bender_prov_forget(h, key);
    if (h->incarnation == h->limit) { h->disabled = 1; return 0; }
    r = h->allocate(sizeof(*r));
    if (!r) return 0;
    *r = (BenderProvRecord){0};
    r->key = key; r->incarnation = ++h->incarnation;
    r->next = h->records; h->records = r;
    return 1;
}
static void bender_prov_invalidate(BenderProvHeap *h) {
    if (!h || h->disabled) return;
    if (h->epoch == h->limit) h->disabled = 1;
    else ++h->epoch;
}
static int bender_prov_register(BenderProvHeap *h, const void *key,
                                 const void *descriptor, unsigned origin) {
    BenderProvRecord *r = bender_prov_find(h, key);
    if (!r || h->disabled) return 0;
    /* A failed replacement leaves no authority. Matching is outside this model. */
    r->descriptor = NULL; r->origin = 0;
    if (!descriptor || (origin != BENDER_PROV_EXPLICIT && origin != BENDER_PROV_DERIVED)) return 0;
    r->descriptor = descriptor; r->origin = origin; r->epoch = h->epoch;
    return 1;
}
static int bender_prov_authorized(BenderProvHeap *h, const void *key,
                                   const void *descriptor, unsigned origin) {
    BenderProvRecord *r = bender_prov_find(h, key);
    return h && !h->disabled && r && descriptor && r->descriptor == descriptor &&
           r->origin == origin && r->epoch == h->epoch;
}
#endif

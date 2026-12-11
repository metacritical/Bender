/* AI-authored C3a side metadata. No object or fiber layout changes. */
#ifndef BENDER_GC_NURSERY_PAGES_H
#define BENDER_GC_NURSERY_PAGES_H
#ifndef BENDER_NURSERY_PAGES
#define BENDER_NURSERY_PAGES 0
#endif
#if BENDER_NURSERY_PAGES
#include <stddef.h>
#include <stdint.h>
#ifndef BENDER_AMALG
#include "gc_slab_classes.h"
#endif
int bender_np_routing(void);
/* Opaque output pointer keeps this metadata header independently usable. */
void *bender_slab_alloc_typed(int, void *, int);
typedef enum {
    BENDER_NP_OPEN, BENDER_NP_SEALED, BENDER_NP_RETIRED,
    BENDER_NP_RETIRED_LISTED
} BenderNurseryPageState;
typedef struct BenderNurseryOwner {
    struct BenderNurseryOwner *hash_next;
    uint32_t owner;
    void *head, *tail;
    void *current[BENDER_SLAB_NCLASSES], *alternate[BENDER_SLAB_NCLASSES];
    void *empty[BENDER_SLAB_NCLASSES]; /* Empty SEALED pages, segregated by slot class. */
    /* AI-authored B5b: the census fiber whose heap lists receive this owner's
     * materialized objects. Set by the first unlisted birth; retirement
     * refuses while any of the owner's pages is still unlisted. */
    void *fiber;
} BenderNurseryOwner;
typedef struct {
    void *page, *next, *prev;
    uint32_t owner;
    BenderNurseryOwner *record;
    BenderNurseryPageState state;
    void *empty_next, *empty_prev;
    int empty_class; /* class + 1 while on the empty list */
    enum { BENDER_NP_NONE, BENDER_NP_FOREIGN, BENDER_NP_UNKNOWN } inbound;
    uint64_t generation, observed_generation;
    uint64_t source_vm, source_generation;
    uint32_t source_owner;
    void *source_page; size_t extent_start, extent_end, extent_count, extent_slot; int extent_exact; unsigned lifecycle_debt; int lifecycle_unlisted; /* AI-authored B5a: authoritative, rehash-stable state. */
    /* AI-authored B5b: lifecycle_fresh marks a generation whose first birth was
     * unlisted; unlisted pages are linked by address (rehash-stable). */
    int lifecycle_fresh;
    void *unlisted_next, *unlisted_prev;
} BenderNurseryPageEntry;
typedef struct {
    BenderNurseryPageEntry *slots;
    size_t count, capacity;
    BenderNurseryOwner **owners;
    size_t owner_count, owner_capacity;
    uint64_t summary_collection;
    int summary_valid;
    uint64_t generation_clock, observed_clock;
    size_t observed_count;
    int generation_exhausted;
    void *unlisted_head; /* B5b: pages whose objects are all unlisted. */
    size_t unlisted_pages, unlisted_objects;
} BenderNurseryPages;
/* Entry pointers are invalidated by insertion, removal, or clear.
 * Owner pointers stay stable until retirement or clear. */
BenderNurseryOwner *bender_np_owner(BenderNurseryPages *, uint32_t);
void bender_np_retire_owner(BenderNurseryPages *, uint32_t);
BenderNurseryPageEntry *bender_np_lookup(BenderNurseryPages *, const void *);
/* next must be the owner's current head. Set per-class cursors through
 * the stable owner record. */
void bender_np_create(BenderNurseryPages *, void *, uint32_t, void *);
void bender_np_transition(BenderNurseryPages *, void *, BenderNurseryPageState);
void bender_np_empty(BenderNurseryPages *, void *, int);
void *bender_np_take_empty(BenderNurseryPages *, BenderNurseryOwner *, int);
/* Ordinary removal rejects current cursors; teardown may remove them. */
void bender_np_remove(BenderNurseryPages *, void *);
void bender_np_remove_teardown(BenderNurseryPages *, void *);
void bender_np_clear(BenderNurseryPages *);
void bender_np_summary_begin(BenderNurseryPages *, uint64_t);
void bender_np_summary_edge(BenderNurseryPages *, void *, uint64_t, uint32_t, void *, int);
void bender_np_summary_owner_edge(BenderNurseryPages *, void *, uint64_t, uint32_t);
int bender_np_summary_safe(const BenderNurseryPages *);
void bender_np_invalidate_page(BenderNurseryPages *, void *);
uint64_t bender_np_generation_evidence(const BenderNurseryPages *);
int bender_np_registry_evidence(const BenderNurseryPages *);
void bender_np_extent_verify(void *, BenderNurseryPageEntry *, const char *); size_t bender_np_entry_bytes(void); void bender_np_extent_alloc(BenderNurseryPages *, void *, size_t, size_t); void bender_np_extent_release(BenderNurseryPages *, void *, size_t); void bender_np_extent_reset(BenderNurseryPages *, void *); int bender_np_extent_evidence(const BenderNurseryPages *);
size_t bender_np_bytes(const BenderNurseryPages *);
/* AI-authored B5b: unlisted-list membership, keyed by page address. Only the
 * birth seam (or the test fixture) marks; only materialization clears. */
#define BN_LIFE_QUARANTINE_BIT 1u /* BN_LIFE_QUARANTINE in gc_nursery_lifecycle.h */
void bender_np_unlisted_mark(BenderNurseryPages *, void *);
void bender_np_unlisted_clear(BenderNurseryPages *, void *);
/* Visits newest to oldest; malformed, cross-owner or cyclic chains abort.
 * Callback may remove only the current entry; no other table mutation is
 * permitted. Its entry pointer becomes invalid on removal. */
void bender_np_chain(BenderNurseryPages *, void *,
                     void (*)(const BenderNurseryPageEntry *, void *), void *);
#define BENDER_NP_REMOVE(ss, page) bender_np_remove(&(ss)->nursery_pages, page)
#define BENDER_NP_REMOVE_TEARDOWN(ss, page) bender_np_remove_teardown(&(ss)->nursery_pages, page)
#define BENDER_NP_CLEAR(ss) bender_np_clear(&(ss)->nursery_pages)
#else
#define BENDER_NP_REMOVE(ss, page) ((void) 0)
#define BENDER_NP_REMOVE_TEARDOWN(ss, page) ((void) 0)
#define BENDER_NP_CLEAR(ss) ((void) 0)
#endif
#endif
#if BENDER_NURSERY_PAGES
#ifdef BENDER_NP_TEST_SKIP_EXTENT_VERIFY
#define BENDER_NP_EXTENT_VERIFY(ss,e,w) ((void)0)
#else
#define BENDER_NP_EXTENT_VERIFY(ss,e,w) bender_np_extent_verify(ss,e,w)
#endif
#define BENDER_NP_EXTENT_ALLOC(ss,p,off,slot) bender_np_extent_alloc(&(ss)->nursery_pages,p,off,slot)
#define BENDER_NP_EXTENT_RELEASE(ss,p,m) bender_np_extent_release(&(ss)->nursery_pages,p,(size_t)((char *)(m)-(char *)BENDER_SLAB_SLOTS(p)))
#else
#define BENDER_NP_EXTENT_ALLOC(ss,p,off,slot) ((void)0)
#define BENDER_NP_EXTENT_RELEASE(ss,p,m) ((void)0)
#endif

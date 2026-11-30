/* AI-authored C3a side metadata. No object or fiber layout changes. */
#ifndef BENDER_GC_NURSERY_PAGES_H
#define BENDER_GC_NURSERY_PAGES_H
#ifndef BENDER_NURSERY_PAGES
#define BENDER_NURSERY_PAGES 0
#endif
#if BENDER_NURSERY_PAGES
#include <stddef.h>
#include <stdint.h>
typedef enum {
    BENDER_NP_OPEN, BENDER_NP_SEALED, BENDER_NP_RETIRED,
    BENDER_NP_RETIRED_LISTED
} BenderNurseryPageState;
typedef struct BenderNurseryOwner {
    struct BenderNurseryOwner *hash_next;
    uint32_t owner;
    void *head, *tail;
    void *current[8], *alternate[8];
} BenderNurseryOwner;
typedef struct {
    void *page, *next, *prev;
    uint32_t owner;
    BenderNurseryOwner *record;
    BenderNurseryPageState state;
} BenderNurseryPageEntry;
typedef struct {
    BenderNurseryPageEntry *slots;
    size_t count, capacity;
    BenderNurseryOwner **owners;
    size_t owner_count, owner_capacity;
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
/* Ordinary removal rejects current cursors; teardown may remove them. */
void bender_np_remove(BenderNurseryPages *, void *);
void bender_np_remove_teardown(BenderNurseryPages *, void *);
void bender_np_clear(BenderNurseryPages *);
size_t bender_np_entry_bytes(void);
size_t bender_np_bytes(const BenderNurseryPages *);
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

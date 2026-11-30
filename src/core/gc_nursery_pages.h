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
typedef struct {
    void *page, *next, *anchor;
    uint32_t owner;
    BenderNurseryPageState state;
} BenderNurseryPageEntry;
typedef struct {
    BenderNurseryPageEntry *slots;
    size_t count, capacity;
} BenderNurseryPages;
/* Returned entry pointers are invalidated by insertion, removal, or clear. */
BenderNurseryPageEntry *bender_np_lookup(BenderNurseryPages *, const void *);
void bender_np_create(BenderNurseryPages *, void *, uint32_t, void *, void *);
void bender_np_transition(BenderNurseryPages *, void *, BenderNurseryPageState);
void bender_np_remove(BenderNurseryPages *, void *);
void bender_np_clear(BenderNurseryPages *);
size_t bender_np_entry_bytes(void);
size_t bender_np_bytes(const BenderNurseryPages *);
/* Visits newest to oldest; malformed, cross-owner or cyclic chains abort.
 * Callback must not mutate the table. */
void bender_np_chain(BenderNurseryPages *, void *,
                     void (*)(const BenderNurseryPageEntry *, void *), void *);
#define BENDER_NP_REMOVE(ss, page) bender_np_remove(&(ss)->nursery_pages, page)
#define BENDER_NP_CLEAR(ss) bender_np_clear(&(ss)->nursery_pages)
#else
#define BENDER_NP_REMOVE(ss, page) ((void) 0)
#define BENDER_NP_CLEAR(ss) ((void) 0)
#endif
#endif

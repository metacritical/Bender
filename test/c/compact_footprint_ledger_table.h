/* AI-authored test-only allocation outcome model; not a runtime API. */
#ifndef COMPACT_FOOTPRINT_LEDGER_TABLE_H
#define COMPACT_FOOTPRINT_LEDGER_TABLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { CLT_SLOTS = 65536, CLT_BUCKETS = 131072, CLT_PROBES = 64, CLT_PHASES = 32 };

typedef enum {
    CLT_VALID, CLT_DUPLICATE, CLT_MISSING, CLT_SLOT_CAP, CLT_PROBE_CAP,
    CLT_BYTES, CLT_COUNTER, CLT_PHASE_CAP
} CLTFault;

typedef struct {
    uintptr_t key;
    size_t bytes;
    uint32_t next;
} CLTSlot;

typedef struct {
    /* Index 0 is a null link; slot i is stored at slots[i-1]. */
    CLTSlot slots[CLT_SLOTS];
    uint32_t heads[CLT_BUCKETS], used, free_head;
    size_t live, current, peak, phase_peak[CLT_PHASES];
    size_t allocations, retires, resizes;
    unsigned phase;
    CLTFault fault;
} CLT;

/* Single-owner zero-initialized state. True means a valid transition or no-op,
 * not necessarily allocator success. A fault freezes all mutations. NULL
 * result means unsuccessful allocation/resize; a failed non-NULL-input resize
 * still requires a known old key. The caller must qualify these outcomes before
 * use (e.g. no realloc variant that frees old storage on a NULL result).
 * Allocations count new identities (including realloc with NULL input), retires
 * count free of non-NULL identities; successful non-NULL-input resize counts
 * only as a resize, whether moved or in place. Phase 0 begins at zero bytes. */
bool clt_alloc(CLT *t, uintptr_t key, size_t bytes);
bool clt_calloc(CLT *t, uintptr_t key, size_t count, size_t unit);
bool clt_free(CLT *t, uintptr_t key);
bool clt_realloc(CLT *t, uintptr_t old_key, uintptr_t new_key, size_t bytes);
bool clt_next_phase(CLT *t);

/* Read-only query. False leaves *bytes untouched; NULL accepts presence only. */
bool clt_lookup(const CLT *t, uintptr_t key, size_t *bytes);
/* Deterministic mapping, exposed privately for adversarial collision tests. */
uint32_t clt_bucket(uintptr_t key);

#endif

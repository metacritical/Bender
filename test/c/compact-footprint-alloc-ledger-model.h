/* AI-authored pure CRA admission policy, shared with the synthetic unit. */
#ifndef COMPACT_FOOTPRINT_ALLOC_LEDGER_MODEL_H
#define COMPACT_FOOTPRINT_ALLOC_LEDGER_MODEL_H
#include "compact-footprint-alloc-ledger.h"
#include "compact_footprint_ledger_table.h"

typedef enum {
    CFA_malloc, CFA_calloc, CFA_realloc, CFA_free, CFA_posix_memalign, CFA_aligned_alloc
} CFASymbol;

static inline unsigned cfa_admit_owner(bool owner, bool forwarding) {
    return !owner ? CFA_FOREIGN : forwarding ? CFA_NESTED : 0;
}

static inline unsigned cfa_admit_call(const CLT *table, bool target,
                                      CFASymbol symbol, uintptr_t old_key) {
    if (target) return symbol == CFA_calloc || symbol == CFA_free ? 0 : CFA_UNSUPPORTED;
    if ((symbol == CFA_free || symbol == CFA_realloc) && clt_lookup(table, old_key, NULL))
        return CFA_EXCLUDED_KEY;
    return 0;
}

static inline unsigned cfa_observe_calloc(CLT *table, uintptr_t key, size_t count, size_t unit) {
    if (unit && count > SIZE_MAX / unit) return CFA_OVERFLOW;
    if (!key) return CFA_OOM;
    return clt_calloc(table, key, count, unit) ? 0 : CFA_TABLE;
}

static inline unsigned cfa_observe_free(CLT *table, size_t *null_frees, uintptr_t key) {
    if (key) return clt_free(table, key) ? 0 : CFA_TABLE;
    if (*null_frees == SIZE_MAX) return CFA_OVERFLOW;
    ++*null_frees;
    return 0;
}
#endif

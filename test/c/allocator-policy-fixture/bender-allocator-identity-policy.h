/* AI-authored test-only policy and typed fake-original seams. */
#ifndef BENDER_ALLOCATOR_IDENTITY_POLICY_H
#define BENDER_ALLOCATOR_IDENTITY_POLICY_H

#include "bender-allocator-identity-v3.h"
#include "compact_footprint_ledger_table.h"

enum { BAI_SITE_CAP = 64 };
typedef enum {
    BAI_MALLOC, BAI_CALLOC, BAI_FREE, BAI_REALLOC, BAI_POSIX_MEMALIGN,
    BAI_ALIGNED_ALLOC, BAI_SYMBOL_COUNT
} BAISymbol;

typedef struct { unsigned phase; BAISymbol symbol; } BAISite;
typedef struct { bool owner, target; unsigned site; } BAICall;

typedef struct {
    CLT table;
    BAISite sites[BAI_SITE_CAP];
    size_t calls[BAI_SITE_CAP];
    size_t site_count;
    BAIFault fault;
    bool used, active, forwarding, darwin_realloc_zero;
} BAIPolicy;

/* Zero-initialized, one-shot, single-owner BSS model. Only policy functions
 * mutate legal metadata. Owner/image/site facts are supplied by the test,
 * not detected here. No concurrent calls, signals, or general memory safety
 * validation. Callbacks may reenter to model nesting but must not change
 * policy storage themselves. Each allowlist row is indexed by its site ID;
 * the same site ID may be used only in its declared phase and symbol.
 * darwin_realloc_zero qualifies the source contract: realloc(p,0) returning
 * non-NULL owns a request of size zero; NULL retains p. The real wrapper
 * must validate that contract against its pinned allocator before use. */
bool bai_policy_arm(BAIPolicy *p, bool owner, const BAISite *sites, size_t count,
                    bool darwin_realloc_zero);
BAIFault bai_policy_phase(BAIPolicy *p, bool owner);
/* Controls require quiescent owner access. Outputs must be valid separate
 * writable scratch; range checking rejects overlap, not arbitrary bad
 * pointers. MISS and FAULT never publish. For a valid stop control, disarm
 * even if the epoch has faulted; invalid controls do not disarm. */
BAILookup bai_policy_lookup(const BAIPolicy *p, bool owner, uintptr_t key, size_t *out);
BAIFault bai_policy_sample(BAIPolicy *p, bool owner, BAISample *out, bool stop);

/* Each original is a valid typed fake callback, called once even on policy
 * refusal. POSIX success must define *out; a failure need not supply any
 * readable output. The policy never owns the callback's result/storage. */
void *bai_policy_malloc(BAIPolicy *p, BAICall call, void *(*original)(size_t), size_t size);
void *bai_policy_calloc(BAIPolicy *p, BAICall call, void *(*original)(size_t, size_t),
                        size_t count, size_t unit);
void bai_policy_free(BAIPolicy *p, BAICall call, void (*original)(void *), void *ptr);
void *bai_policy_realloc(BAIPolicy *p, BAICall call, void *(*original)(void *, size_t),
                         void *ptr, size_t size);
int bai_policy_posix_memalign(BAIPolicy *p, BAICall call,
                              int (*original)(void **, size_t, size_t),
                              void **out, size_t alignment, size_t size);
void *bai_policy_aligned_alloc(BAIPolicy *p, BAICall call, void *(*original)(size_t, size_t),
                               size_t alignment, size_t size);

#endif

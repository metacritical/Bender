/* AI-authored standalone fixture; not a Bender runtime or installed API. */
#ifndef COMPACT_RECORD_ARENA_H
#define COMPACT_RECORD_ARENA_H
#include <stddef.h>
#include <stdint.h>

typedef struct CRA CRA;
typedef uint64_t CRARef;
typedef enum { CRA_PAIR, CRA_MIX } CRASchema;
typedef enum { CRA_STRONG, CRA_WEAK } CRARoot;
typedef enum { CRA_OK, CRA_INVALID, CRA_LIMIT, CRA_OOM } CRAResult;
typedef struct {
    size_t pages, roots, pending; /* each field is an explicit positive cap */
    uint32_t generation;         /* 1..CRA_GENERATION_MAX; small for saturation tests */
} CRALimits;
#define CRA_GENERATION_MAX UINT32_C(0xfffffff)

typedef struct {
    size_t state, descriptors, shared_state, directory, roots, weak, work;
    size_t work_peak, total_peak, total, pages, page_bytes, tombstones;
    size_t live, capacity, slot_bytes, page_metadata, page_tail;
    size_t exhausted, allocations; /* all successful backing allocations, monotonic */
} CRAStats;

CRA *cra_open(uint32_t owner, CRALimits limits);
void cra_close(CRA *a);
/* A new allocation overwrites strong[root] only on success. */
CRAResult cra_new(CRA *a, uint32_t owner, CRASchema schema, size_t root, CRARef *out);
CRAResult cra_set_root(CRA *a, uint32_t owner, CRARoot kind, size_t root, CRARef ref);
CRARef cra_get_root(const CRA *a, uint32_t owner, CRARoot kind, size_t root);
CRAResult cra_set_edge(CRA *a, uint32_t owner, CRARef holder, size_t edge, CRARef ref);
CRAResult cra_get_edge(const CRA *a, uint32_t owner, CRARef holder, size_t edge, CRARef *out);
CRAResult cra_set_scalar(CRA *a, uint32_t owner, CRARef holder, size_t scalar, uint64_t bits);
CRAResult cra_get_scalar(const CRA *a, uint32_t owner, CRARef holder, size_t scalar, uint64_t *out);
int cra_live(const CRA *a, uint32_t owner, CRARef ref);
CRAResult cra_collect(CRA *a, uint32_t owner);
CRAStats cra_stats(const CRA *a);
/* Inject one failure after n further successful backing allocations. */
void cra_fault_after(CRA *a, size_t n);
#ifdef CRA_TESTING
/* Invalid-ref injection solely for the collector's failure test. */
CRAResult cra_test_corrupt_edge(CRA *a, uint32_t owner, CRARef holder, size_t edge, CRARef bits);
#endif
#endif

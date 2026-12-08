/* AI-authored semantic comparator; not an installed or production API. */
#ifndef COMPACT_FOOTPRINT_CONTROL_H
#define COMPACT_FOOTPRINT_CONTROL_H

#include "compact_record_arena.h"
#include <stdint.h>

#if defined(NDEBUG)
#error "The semantic comparator requires assertions."
#endif

enum { CF_SLOTS = 16, CF_DEEP = 20000, CF_NODES = CF_DEEP + 2, CF_SUPPORT = 64 };
typedef enum { CF_CRA, CF_TUPLE, CF_ARRAY } CFKind;
/* Integer pointer identities are non-owning, and dead Bender refs must never
 * be reconstructed/dereferenced. CRA references are checked by the arena. */
typedef uint64_t CFRef;

typedef struct {
    CFKind kind;
    CRA *arena;
    CFRef roots[CF_SLOTS];
    CFRef weak_holder;
    unsigned weak_count;
    uintptr_t support[CF_SUPPORT], init_root[CF_SUPPORT];
    size_t support_count, init_count;
    unsigned major_count;
    uint32_t cycle;
} CFBackend;

void cf_open(CFBackend *b, CFKind kind, unsigned weak_count);
void cf_close(CFBackend *b);
CFRef cf_birth(CFBackend *b, unsigned temp, CFRef left, CFRef right, double n);
void cf_edge(CFBackend *b, CFRef from, unsigned edge, CFRef to);
void cf_root(CFBackend *b, unsigned slot, CFRef value);
CFRef cf_strong(const CFBackend *b, unsigned slot);
void cf_weak(CFBackend *b, unsigned slot, CFRef value);
CFRef cf_getweak(const CFBackend *b, unsigned slot);
CFRef cf_child(const CFBackend *b, CFRef value, unsigned edge);
double cf_scalar(const CFBackend *b, CFRef value);
void cf_collect(CFBackend *b);
void cf_census(const CFBackend *b, unsigned born, const CFRef *refs,
               const unsigned char *expected, size_t live);
const char *cf_name(CFKind kind);

#endif

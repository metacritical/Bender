/* AI-authored private Stage 2B.2 pure-policy ABI; not a runtime API. */
#ifndef BENDER_ALLOCATOR_IDENTITY_V3_H
#define BENDER_ALLOCATOR_IDENTITY_V3_H

#include <stddef.h>

typedef enum {
    BAI_VALID, BAI_CONTROL, BAI_FOREIGN, BAI_NESTED, BAI_SITE,
    BAI_EXCLUDED_KEY, BAI_MISSING, BAI_REALLOC_UNQUALIFIED,
    BAI_ALLOC_FAILURE, BAI_OVERFLOW, BAI_CALL_CAP, BAI_TABLE
} BAIFault;

typedef enum { BAI_HIT, BAI_MISS, BAI_FAULT } BAILookup;

typedef struct {
    size_t current, peak, phase_peak, live, allocations, retires, resizes;
    unsigned phase;
} BAISample;

#endif

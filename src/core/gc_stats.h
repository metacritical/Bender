/* AI-authored: garbage-collection statistics (see gc_stats.c).
 *
 * Collection counts and times per kind, a pause histogram, promoted bytes
 * and a heap census, read through the `gcstats` core function. Recording
 * costs a few counter updates per collection and nothing per allocation. */
#ifndef BENDER_GC_STATS_H
#define BENDER_GC_STATS_H

#include <stddef.h>
#include <stdint.h>

enum {
    BENDER_GCS_MAJOR = 0,      /* bender_collect */
    BENDER_GCS_MINOR = 1,      /* bender_collect_minor (global) */
    BENDER_GCS_FIBER_MINOR = 2, /* maybe_collect's scoped fiber minor */
    BENDER_GCS_PROC = 3,       /* strict per-process collection */
    BENDER_GCS_KINDS = 4
};

/* Pause histogram bucket i counts pauses shorter than 2^i microseconds
 * (and at least 2^(i-1)); the last bucket takes everything longer. */
#define BENDER_GCS_BUCKETS 24

/* Start timing a collection; returns the start time. Nested collections
 * (a scoped minor that falls back to a global minor) count once in the
 * histogram, as one pause of the outermost kind. */
uint64_t bender_gc_stats_begin(void);
void bender_gc_stats_end(int kind, uint64_t t0);
/* Bytes on slab pages that turned old in this minor. */
void bender_gc_stats_promoted(size_t bytes);

#endif

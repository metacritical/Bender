/* AI-authored Stage 2A test-only Darwin allocation interception controls. */
#ifndef COMPACT_FOOTPRINT_INTERPOSE_H
#define COMPACT_FOOTPRINT_INTERPOSE_H

#include <stdint.h>

#define CFP_SYMBOLS(X) \
    X(malloc) X(calloc) X(realloc) X(free) X(posix_memalign) X(aligned_alloc) \
    X(mmap) X(mprotect) X(madvise) X(munmap)

enum CfpSymbol {
#define CFP_ENUM(name) CFP_##name,
    CFP_SYMBOLS(CFP_ENUM)
#undef CFP_ENUM
    CFP_SYMBOL_COUNT
};

typedef struct {
    uint64_t calls[CFP_SYMBOL_COUNT];
    uint64_t nested;
    uint64_t foreign;
} CfpSnapshot;

/* Controls are owner-only. The caller must quiesce workers before an epoch
 * transition or snapshot. Stop is optional; a later arm clears all counts.
 * Nonzero nested or foreign disqualifies the snapshot. */
#ifdef CFP_WEAK_CONTROLS
#define CFP_CONTROL __attribute__((weak_import))
#else
#define CFP_CONTROL __attribute__((visibility("default")))
#endif
CFP_CONTROL int cfp_arm(void);
CFP_CONTROL int cfp_snapshot(CfpSnapshot *out, int stop);
/* Test-only: hold/release the owner guard from outside a hook to simulate
 * arrival while forwarding, without callbacks in wrappers or libc patches. */
CFP_CONTROL int cfp_simulate_reentry(int held);
#undef CFP_CONTROL

#endif

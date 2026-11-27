/* AI-authored experimental count-only scaffold. INTERNAL: not an ABI.
 * Owner-thread only. Open requires an initialized VM; no active-invocation or
 * exclusive-ownership check is provided. Generations are never reused within
 * a process; a fork child continues the inherited counter. Open fails closed
 * on exhaustion or targets without lock-free 64-bit compare-exchange. */
#ifndef BENDER_NATIVE_POLL_V2_H
#define BENDER_NATIVE_POLL_V2_H
#ifndef BENDER_AMALG
#include <stdint.h>
#include <bender.h>
#endif
#define BENDER_POLL_V2_ABI 2u

typedef struct {
    uint32_t version, size;
    uint64_t generation;
} BenderPollV2Handle;

typedef enum {
    BENDER_POLL_V2_CONTINUE, BENDER_POLL_V2_EXIT,
    BENDER_POLL_V2_STALE, BENDER_POLL_V2_ERROR
} BenderPollV2Status;
/* v1 does not capture a cause. This tag means only the v1 poll fired;
 * it is NOT an authenticated quantum/external token. */
typedef enum {
    BENDER_POLL_V2_CAUSE_NONE, BENDER_POLL_V2_CAUSE_LEGACY_INTERRUPT,
    BENDER_POLL_V2_CAUSE_QUANTUM, BENDER_POLL_V2_CAUSE_EXTERNAL
} BenderPollV2Cause;
typedef struct {
    uint32_t version, size;
    BenderPollV2Cause cause;
    uint64_t generation;
    uint64_t sequence; /* reserved; not issued or verified in this scaffold */
} BenderPollV2CauseToken;
typedef struct {
    uint32_t version, size;
    BenderPollV2Cause cause;
    uint32_t pc;
    uint64_t generation;
    BenderPollV2CauseToken token;
} BenderPollV2Result;

/* Not yet linked to a trampoline: fiber, descriptor and pc are supplied but
 * NOT validated against an active native invocation. Tokens are data only,
 * unauthenticated and not transported or consumed by the v1 trampoline. Do not use in executors.
 * A false condition does not charge; errors and stale handles do not write out.
 * Non-NULL out is required even for a false condition. */
int bender_poll_v2_open(uint32_t version, uint32_t size, BenderPollV2Handle *out);
BenderPollV2Status bender_poll_v2_check(BenderPollV2Handle handle, int condition,
    BenderFiber *fiber, const BenderNativeCode *descriptor, uint32_t pc,
    BenderPollV2Result *out);
#endif

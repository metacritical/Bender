/* AI-authored, user-directed private offline backend ABI (not production API).
 * The caller initializes EVERY byte/payload before calling a region. Entry
 * guards validate finite numbers and establish raw validity at verified header.
 * Only verified modified slots with dirty != 0 are boxed/flushed on ALL returns.
 * No GC pointers, descriptor pointers or callback pointers may inhabit state.
 * Instrumentation is a generator flag; it NEVER changes this layout.
 * Instrumented counters are defined only for bounded experiments where every
 * observation remains below UINT64_MAX; test glue must enforce that budget.
 */
#ifndef BENDER_TEST_NATIVE_BACKEND_STATE_H
#define BENDER_TEST_NATIVE_BACKEND_STATE_H
#include <float.h>
#include <stddef.h>
#include <stdint.h>

/* Tag 0 is initialized/unset, never a live selected scalar read. Status EXIT
 * resumes at the outgoing original target (including an unconsumed return).
 * NONFINITE resumes before arithmetic write/tick/retirement; INTERRUPT resumes
 * at the attempted, polled but unretired original jump. Prior dirty writes stay.
 */
enum {
    BENDER_NATIVE_BACKEND_SLOTS = 64,
    BENDER_NATIVE_BACKEND_NUMBER = 1,
    BENDER_NATIVE_BACKEND_BOOL = 2,
    BENDER_NATIVE_BACKEND_NIL = 3,
    BENDER_NATIVE_BACKEND_EXIT = 0,
    BENDER_NATIVE_BACKEND_NONFINITE = 1,
    BENDER_NATIVE_BACKEND_INTERRUPT = 2
};

typedef struct BenderNativeBackendState {
    double n[64];
    uint32_t b[64];
    uint32_t tag[64];
    uint32_t dirty[64];
    uint32_t resume;
    uint32_t status;
    uint64_t ticks;
    uint64_t edges;
    uint64_t retired[64];
} BenderNativeBackendState;

_Static_assert(sizeof(double) == 8, "backend requires binary64 storage");
_Static_assert(DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024 && DBL_MIN_EXP == -1021,
               "backend requires IEEE binary64 precision/range");
_Static_assert(sizeof(uint32_t) == 4, "backend requires uint32_t");
_Static_assert(sizeof(uint64_t) == 8, "backend requires uint64_t");
_Static_assert(_Alignof(BenderNativeBackendState) == 8, "backend state alignment");
_Static_assert(sizeof(BenderNativeBackendState) == 1816, "backend state size");
_Static_assert(offsetof(BenderNativeBackendState, n) == 0, "backend n offset");
_Static_assert(offsetof(BenderNativeBackendState, b) == 512, "backend b offset");
_Static_assert(offsetof(BenderNativeBackendState, tag) == 768, "backend tag offset");
_Static_assert(offsetof(BenderNativeBackendState, dirty) == 1024, "backend dirty offset");
_Static_assert(offsetof(BenderNativeBackendState, resume) == 1280, "backend resume offset");
_Static_assert(offsetof(BenderNativeBackendState, status) == 1284, "backend status offset");
_Static_assert(offsetof(BenderNativeBackendState, ticks) == 1288, "backend ticks offset");
_Static_assert(offsetof(BenderNativeBackendState, edges) == 1296, "backend edges offset");
_Static_assert(offsetof(BenderNativeBackendState, retired) == 1304, "backend retired offset");

/* Existing VM service: nonallocating; never detach or move this poll. */
extern int bender_native_poll(int condition);
typedef void (*BenderNativeBackendRegion)(BenderNativeBackendState *state);
#endif

/* AI-authored: experimental call-profiler admission scaffold. */
#ifndef BENDER_CALLPROF_H
#define BENDER_CALLPROF_H

#include <stdint.h>

#ifdef BENDER_CALLPROF
typedef enum {
    CALLPROF_SECOND_VM = UINT32_C(1) << 0,
    CALLPROF_THREADED_CALL = UINT32_C(1) << 1,
    CALLPROF_THREAD_WORKER = UINT32_C(1) << 2,
    CALLPROF_THREAD_POOL = UINT32_C(1) << 3,
    CALLPROF_TIMEOUT_THREAD = UINT32_C(1) << 4,
    CALLPROF_LANE_START = UINT32_C(1) << 5,
    CALLPROF_VM_LOAD = UINT32_C(1) << 6,
    CALLPROF_FORK_CHILD = UINT32_C(1) << 7,
    CALLPROF_UNKNOWN = UINT32_C(1) << 8,
    CALLPROF_SCOPE_UNSEALED = UINT32_C(1) << 9,
    CALLPROF_ACTIVE_C_ENTRY = UINT32_C(1) << 10,
    CALLPROF_ACTIVE_FIBER_ENTRY = UINT32_C(1) << 11,
    CALLPROF_ACTIVE_DYNAMIC_COMPILE = UINT32_C(1) << 12,
    CALLPROF_KEYWORD_RESOLUTION = UINT32_C(1) << 13,
    CALLPROF_GC_BOUNDARY = UINT32_C(1) << 14,
    CALLPROF_FINALIZER_CALLBACK = UINT32_C(1) << 15,
    CALLPROF_FIBER_MARSHAL = UINT32_C(1) << 16,
    CALLPROF_FRAMED_UNMARSHAL = UINT32_C(1) << 17,
    CALLPROF_ABSTRACT_MARSHAL = UINT32_C(1) << 18,
    CALLPROF_NATIVE_EXECUTOR = UINT32_C(1) << 19,
    CALLPROF_NATIVE_CONTINUATION = UINT32_C(1) << 20,
    CALLPROF_ALIAS_FAST_PATH = UINT32_C(1) << 21,
    CALLPROF_EPOCH_EXHAUSTED = UINT32_C(1) << 22,
    CALLPROF_MUTATION_BOUNDARY = UINT32_C(1) << 23,
    CALLPROF_UNSAFE_FRAME_PREFLIGHT = UINT32_C(1) << 24,
    CALLPROF_INVALID_PC = UINT32_C(1) << 25,
    CALLPROF_IDENTITY_LOSS = UINT32_C(1) << 26,
    CALLPROF_EDGE_LOSS = UINT32_C(1) << 27
} CallprofReason;

#define CALLPROF_KNOWN_MASK (\
    CALLPROF_SECOND_VM | \
    CALLPROF_THREADED_CALL | \
    CALLPROF_THREAD_WORKER | \
    CALLPROF_THREAD_POOL | \
    CALLPROF_TIMEOUT_THREAD | \
    CALLPROF_LANE_START | \
    CALLPROF_VM_LOAD | \
    CALLPROF_FORK_CHILD | \
    CALLPROF_UNKNOWN | \
    CALLPROF_SCOPE_UNSEALED | \
    CALLPROF_ACTIVE_C_ENTRY | \
    CALLPROF_ACTIVE_FIBER_ENTRY | \
    CALLPROF_ACTIVE_DYNAMIC_COMPILE | \
    CALLPROF_KEYWORD_RESOLUTION | \
    CALLPROF_GC_BOUNDARY | \
    CALLPROF_FINALIZER_CALLBACK | \
    CALLPROF_FIBER_MARSHAL | \
    CALLPROF_FRAMED_UNMARSHAL | \
    CALLPROF_ABSTRACT_MARSHAL | \
    CALLPROF_NATIVE_EXECUTOR | \
    CALLPROF_NATIVE_CONTINUATION | \
    CALLPROF_ALIAS_FAST_PATH | \
    CALLPROF_EPOCH_EXHAUSTED | \
    CALLPROF_MUTATION_BOUNDARY | \
    CALLPROF_UNSAFE_FRAME_PREFLIGHT | \
    CALLPROF_INVALID_PC | \
    CALLPROF_IDENTITY_LOSS | \
    CALLPROF_EDGE_LOSS)

void callprof_note_unsupported(uint32_t reason);
void callprof_admit_vm(void);
uint32_t callprof_reasons(void);
uint32_t callprof_vm_count(void);
/* This experimental gate cannot be overridden by a caller or configuration. */
int callprof_complete(void);
const char *callprof_incomplete_reason(void);
#ifdef BENDER_CALLPROF_TEST
/* Test state only: the token asserts scope, not owner or VM liveness.
 * No event recording is enabled; production admission remains unimplemented. */
typedef enum { CALLPROF_PRE_ADMISSION, CALLPROF_ACTIVE, CALLPROF_STOPPED } CallprofPhase;
#define CALLPROF_SEALED_TOKEN_V1 UINT32_C(0x43504601)
int callprof_begin_sealed(uint32_t token);
CallprofPhase callprof_test_phase(void);
/* Configure before starting threads; do not change until they join. */
void callprof_test_set_begin_hook(void (*hook)(void));
void callprof_test_set_reentry_hook(void (*hook)(void));
void callprof_test_reset_count(uint32_t count);
void callprof_test_fail_create(uint32_t reason);
int callprof_test_before_create(uint32_t reason);
uint32_t callprof_test_order_failures(void);
uint32_t callprof_test_creates(void);
#define BENDER_CALLPROF_CREATE(reason, expression, failure) \
    (callprof_test_before_create(reason) ? (failure) : (expression))
#else
#define BENDER_CALLPROF_CREATE(reason, expression, failure) (expression)
#endif
#define BENDER_CALLPROF_INIT() callprof_admit_vm()
#define BENDER_CALLPROF_NOTE(reason) callprof_note_unsupported(reason)
#else
#define BENDER_CALLPROF_CREATE(reason, expression, failure) (expression)
#define BENDER_CALLPROF_INIT()
#define BENDER_CALLPROF_NOTE(reason)
#endif
#endif

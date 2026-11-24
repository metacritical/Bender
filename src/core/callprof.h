/* AI-authored: experimental call-profiler admission scaffold. */
#ifndef BENDER_CALLPROF_H
#define BENDER_CALLPROF_H

#include <stdint.h>

#ifdef BENDER_CALLPROF
typedef enum {
    CALLPROF_SECOND_VM = 1u << 0,
    CALLPROF_THREADED_CALL = 1u << 1,
    CALLPROF_THREAD_WORKER = 1u << 2,
    CALLPROF_THREAD_POOL = 1u << 3,
    CALLPROF_TIMEOUT_THREAD = 1u << 4,
    CALLPROF_LANE_START = 1u << 5,
    CALLPROF_VM_LOAD = 1u << 6,
    CALLPROF_FORK_CHILD = 1u << 7,
    CALLPROF_UNKNOWN = 1u << 8
} CallprofReason;

void callprof_note_unsupported(uint32_t reason);
void callprof_admit_vm(void);
uint32_t callprof_reasons(void);
uint32_t callprof_vm_count(void);
/* This experimental gate cannot be overridden by a caller or configuration. */
int callprof_complete(void);
const char *callprof_incomplete_reason(void);
#ifdef BENDER_CALLPROF_TEST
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

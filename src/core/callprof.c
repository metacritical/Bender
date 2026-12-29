/* AI-authored: experimental call-profiler admission scaffold. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include "callprof.h"
#endif
#ifdef BENDER_CALLPROF
#if defined(BENDER_PLAN9) || defined(__plan9__)
#error "BENDER_CALLPROF requires proven lock-free 32-bit atomics"
#elif defined(_MSC_VER) && defined(_WIN32) && (defined(_M_IX86) || defined(_M_X64) || defined(_M_ARM64))
#include <intrin.h>
typedef char callprof_long_must_be_32_bits[(sizeof(long) == 4) ? 1 : -1];
typedef volatile long callprof_atomic_word;
static volatile long callprof_count_state;
static volatile long callprof_reason_state;
static uint32_t callprof_load(volatile long *p) { return (uint32_t)_InterlockedOr(p, 0); }
static int callprof_cas(volatile long *p, uint32_t *old, uint32_t desired) {
    long got = _InterlockedCompareExchange(p, (long)desired, (long)*old);
    if ((uint32_t)got == *old) return 1;
    *old = (uint32_t)got;
    return 0;
}
static void callprof_or(uint32_t bits) { (void)_InterlockedOr(&callprof_reason_state, (long)bits); }
#elif defined(__GNUC__) || defined(__clang__)
#if defined(__has_builtin)
#if !__has_builtin(__atomic_always_lock_free) || !__has_builtin(__atomic_compare_exchange_n) || !__has_builtin(__atomic_fetch_or) || !__has_builtin(__atomic_load_n)
#error "BENDER_CALLPROF requires GCC/Clang lock-free atomic builtins"
#endif
#elif !defined(__GNUC__) || (__GNUC__ * 100 + __GNUC_MINOR__ < 407)
#error "BENDER_CALLPROF requires GCC 4.7 or later"
#endif
typedef char callprof_atomic_must_be_lock_free[__atomic_always_lock_free(sizeof(uint32_t), 0) ? 1 : -1];
typedef uint32_t callprof_atomic_word;
static uint32_t callprof_count_state;
static uint32_t callprof_reason_state;
static uint32_t callprof_load(uint32_t *p) { return __atomic_load_n(p, __ATOMIC_RELAXED); }
static int callprof_cas(uint32_t *p, uint32_t *old, uint32_t desired) {
    return __atomic_compare_exchange_n(p, old, desired, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
}
static void callprof_or(uint32_t bits) { (void)__atomic_fetch_or(&callprof_reason_state, bits, __ATOMIC_RELAXED); }
#else
#error "BENDER_CALLPROF requires proven lock-free 32-bit atomics"
#endif

#ifdef BENDER_CALLPROF_TEST
/* Test-only: configure and invoke on one thread, never from a signal. */
static callprof_atomic_word callprof_phase_state;
static void callprof_stop(void) {
    uint32_t old = callprof_load(&callprof_phase_state);
    while (old != CALLPROF_STOPPED && !callprof_cas(&callprof_phase_state, &old, CALLPROF_STOPPED)) {}
}
static void (*callprof_test_begin_hook)(void);
void callprof_test_set_begin_hook(void (*hook)(void)) { callprof_test_begin_hook = hook; }
static void (*callprof_test_reentry_hook)(void);
static int callprof_test_in_hook;
void callprof_test_set_reentry_hook(void (*hook)(void)) { callprof_test_reentry_hook = hook; }
#endif
void callprof_note_unsupported(uint32_t reason) {
    const uint32_t known = CALLPROF_KNOWN_MASK;
    if (!reason || (reason & ~known)) reason = (reason & known) | CALLPROF_UNKNOWN;
#ifdef BENDER_CALLPROF_TEST
    if (callprof_test_reentry_hook && !callprof_test_in_hook) {
        callprof_test_in_hook = 1;
        callprof_test_reentry_hook();
        callprof_test_in_hook = 0;
    }
#endif
    callprof_or(reason);
#ifdef BENDER_CALLPROF_TEST
    callprof_stop();
#endif
}
void callprof_admit_vm(void) {
    uint32_t old = callprof_load(&callprof_count_state);
    while (old < 2 && !callprof_cas(&callprof_count_state, &old, old + 1)) {}
    if (old >= 1) callprof_note_unsupported(CALLPROF_SECOND_VM);
}
uint32_t callprof_reasons(void) { return callprof_load(&callprof_reason_state); }
uint32_t callprof_vm_count(void) { return callprof_load(&callprof_count_state); }
int callprof_complete(void) { return 0; }
const char *callprof_incomplete_reason(void) { return "implementation_not_validated"; }
#ifdef BENDER_CALLPROF_TEST
/* Test-only state, not an ownership/liveness check or recording admission.
 * The caller must simulate the owner and satisfy the closed-world contract. */
int callprof_begin_sealed(uint32_t token) {
    uint32_t old = CALLPROF_PRE_ADMISSION;
    if (token != CALLPROF_SEALED_TOKEN_V1 || callprof_vm_count() != 1 ||
        callprof_reasons() || !callprof_cas(&callprof_phase_state, &old, CALLPROF_ACTIVE)) {
        callprof_note_unsupported(CALLPROF_SCOPE_UNSEALED);
        return 0;
    }
    if (callprof_test_begin_hook) callprof_test_begin_hook();
    if (callprof_reasons()) {
        callprof_note_unsupported(CALLPROF_SCOPE_UNSEALED);
        return 0;
    }
    return 1;
}
CallprofPhase callprof_test_phase(void) {
    if (callprof_reasons()) return CALLPROF_STOPPED;
    return (CallprofPhase)callprof_load(&callprof_phase_state);
}
/* Test-only configuration and observations use the same lock-free primitives. */
static callprof_atomic_word callprof_test_fail;
static callprof_atomic_word callprof_test_bad_order;
static callprof_atomic_word callprof_test_seen;
static void callprof_test_or(callprof_atomic_word *p, uint32_t bits) {
    uint32_t old = callprof_load(p);
    while (!callprof_cas(p, &old, old | bits)) {}
}
void callprof_test_reset_count(uint32_t count) {
    uint32_t old = callprof_load(&callprof_count_state);
    while (!callprof_cas(&callprof_count_state, &old, count)) {}
}
void callprof_test_fail_create(uint32_t reason) {
    uint32_t old = callprof_load(&callprof_test_fail);
    while (!callprof_cas(&callprof_test_fail, &old, reason)) {}
}
int callprof_test_before_create(uint32_t reason) {
    callprof_test_or(&callprof_test_seen, reason);
    if (!(callprof_reasons() & reason)) callprof_test_or(&callprof_test_bad_order, reason);
    return (callprof_load(&callprof_test_fail) & reason) != 0;
}
uint32_t callprof_test_order_failures(void) { return callprof_load(&callprof_test_bad_order); }
uint32_t callprof_test_creates(void) { return callprof_load(&callprof_test_seen); }
#endif
#endif

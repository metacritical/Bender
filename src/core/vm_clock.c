/* AI-authored monotonic clock. Fail closed; never substitute wall time. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include "vm_clock.h"
#endif
#include <stdint.h>
#include <limits.h>
#if defined(BENDER_PLAN9) || defined(__plan9__)
#define VM_CLOCK_NONE 1
#elif defined(_WIN32) || defined(WIN32)
#include <windows.h>
#define VM_CLOCK_WINDOWS 1
#elif defined(__APPLE__) && !(defined(BENDER_CLOCK_TEST_POSIX) && defined(BENDER_CLOCK_TEST))
#include <mach/mach_time.h>
#define VM_CLOCK_MACH 1
#elif defined(__unix__) || defined(__unix) || defined(__linux__) || (defined(BENDER_CLOCK_TEST_POSIX) && defined(BENDER_CLOCK_TEST))
#include <time.h>
#include <errno.h>
#define VM_CLOCK_POSIX 1
#else
#define VM_CLOCK_NONE 1
#endif

/* Cache immutable parameters only where 64-bit atomics are lock-free. */
#if (defined(VM_CLOCK_MACH) || defined(VM_CLOCK_WINDOWS)) && defined(_MSC_VER) && defined(_WIN64)
#include <intrin.h>
static volatile __int64 vm_clock_cache;
static uint64_t vm_clock_cache_load(void) { return (uint64_t)_InterlockedCompareExchange64(&vm_clock_cache, 0, 0); }
static void vm_clock_cache_store(uint64_t v) { (void)_InterlockedExchange64(&vm_clock_cache, (__int64)v); }
#define VM_CLOCK_CACHE 1
#elif (defined(VM_CLOCK_MACH) || defined(VM_CLOCK_WINDOWS)) && defined(__GCC_ATOMIC_LLONG_LOCK_FREE) && __GCC_ATOMIC_LLONG_LOCK_FREE == 2
static uint64_t vm_clock_cache;
static uint64_t vm_clock_cache_load(void) { return __atomic_load_n(&vm_clock_cache, __ATOMIC_ACQUIRE); }
static void vm_clock_cache_store(uint64_t v) { __atomic_store_n(&vm_clock_cache, v, __ATOMIC_RELEASE); }
#define VM_CLOCK_CACHE 1
#endif
#if defined(VM_CLOCK_POSIX) && (defined(__GNUC__) || defined(__clang__)) && defined(__GCC_ATOMIC_INT_LOCK_FREE) && __GCC_ATOMIC_INT_LOCK_FREE == 2
/* Source choice is immutable after the first successful read. A racing loser
 * must discard its sample and read the winner's clock instead. */
#define VM_CLOCK_POSIX_ATOMIC 1
static int vm_clock_source;
#endif
#ifdef BENDER_CLOCK_TEST
#if defined(VM_CLOCK_CACHE) && (defined(__GNUC__) || defined(__clang__))
static unsigned vm_clock_queries;
#define VM_CLOCK_NOTE_QUERY() ((void)__atomic_fetch_add(&vm_clock_queries, 1, __ATOMIC_RELAXED))
unsigned bender_clock_test_queries(void) { return __atomic_load_n(&vm_clock_queries, __ATOMIC_RELAXED); }
#else
#define VM_CLOCK_NOTE_QUERY() ((void)0)
unsigned bender_clock_test_queries(void) { return 0; }
#endif
#else
#define VM_CLOCK_NOTE_QUERY() ((void)0)
#endif

#if defined(VM_CLOCK_MACH) || defined(VM_CLOCK_WINDOWS) || defined(BENDER_CLOCK_TEST)
/* floor(ticks*numer/denom), without a wider integer or overflow. The
 * recurrence stores the quotient and remainder of each product prefix. */
static int vm_clock_scale(uint64_t ticks, uint64_t numer, uint64_t denom, uint64_t *out) {
    uint64_t q = 0, r = 0, nq, nr;
    int i;
    if (!denom || !out) return 0;
    nq = numer / denom; nr = numer % denom;
    for (i = 63; i >= 0; --i) {
        unsigned carry = r >= denom - r;
        r = carry ? r - (denom - r) : r + r;
        if (q > (UINT64_MAX - carry) / 2) return 0;
        q = q * 2 + carry;
        if ((ticks >> i) & 1) {
            carry = r >= denom - nr;
            r = carry ? r - (denom - nr) : r + nr;
            if (q > UINT64_MAX - nq) return 0;
            q += nq;
            if (carry && q == UINT64_MAX) return 0;
            q += carry;
        }
    }
    *out = q;
    return 1;
}
#endif
#ifdef BENDER_CLOCK_TEST
int bender_clock_test_cache_available(void) {
#if defined(VM_CLOCK_CACHE) && (defined(__GNUC__) || defined(__clang__))
    return 1;
#else
    return 0;
#endif
}
static int vm_clock_fake, vm_clock_failure;
static uint64_t vm_clock_value;
void bender_clock_test_set(uint64_t value) { vm_clock_fake = 1; vm_clock_failure = 0; vm_clock_value = value; }
void bender_clock_test_advance(uint64_t delta) { vm_clock_value += delta; }
void bender_clock_test_fail(int fail) { vm_clock_fake = 1; vm_clock_failure = fail; }
void bender_clock_test_real(void) { vm_clock_fake = 0; vm_clock_failure = 0; }
int bender_clock_test_convert(uint64_t t, uint64_t n, uint64_t d, uint64_t *out) { return vm_clock_scale(t, n, d, out); }
#endif
#if defined(VM_CLOCK_POSIX_ATOMIC) && defined(CLOCK_MONOTONIC)
#if defined(BENDER_CLOCK_TEST_POSIX) && defined(BENDER_CLOCK_TEST)
/* Synthetic backend exercises source policy independently of the ns fake. */
static int vm_clock_raw_error, vm_clock_mono_error;
static unsigned vm_clock_raw_reads, vm_clock_mono_reads;
void bender_clock_test_posix_reset(int raw_error, int mono_error) {
    vm_clock_raw_error = raw_error; vm_clock_mono_error = mono_error;
    vm_clock_raw_reads = vm_clock_mono_reads = 0;
    __atomic_store_n(&vm_clock_source, 0, __ATOMIC_RELEASE);
}
void bender_clock_test_posix_errors(int raw_error, int mono_error) { vm_clock_raw_error = raw_error; vm_clock_mono_error = mono_error; }
unsigned bender_clock_test_posix_reads(int raw) { return raw ? vm_clock_raw_reads : vm_clock_mono_reads; }
static int vm_clock_posix_read(int source, struct timespec *ts) {
    int err;
    if (source == 1) { ++vm_clock_raw_reads; err = vm_clock_raw_error; }
    else { ++vm_clock_mono_reads; err = vm_clock_mono_error; }
    if (err) { errno = err; return -1; }
    ts->tv_sec = source; ts->tv_nsec = 0; return 0;
}
#define VM_CLOCK_HAS_RAW 1
#else
static int vm_clock_posix_read(int source, struct timespec *ts) {
#ifdef CLOCK_MONOTONIC_RAW
    if (source == 1) return clock_gettime(CLOCK_MONOTONIC_RAW, ts);
#else
    (void)source;
#endif
    return clock_gettime(CLOCK_MONOTONIC, ts);
}
#ifdef CLOCK_MONOTONIC_RAW
#define VM_CLOCK_HAS_RAW 1
#endif
#endif
static int vm_clock_posix_now(struct timespec *ts) {
    int source = __atomic_load_n(&vm_clock_source, __ATOMIC_ACQUIRE);
    int expected = 0;
    if (source) return vm_clock_posix_read(source, ts) == 0;
#ifdef VM_CLOCK_HAS_RAW
    source = 1;
    if (vm_clock_posix_read(source, ts)) {
        if (errno != EINVAL) return 0;
        source = 2;
        if (vm_clock_posix_read(source, ts)) return 0;
    }
#else
    source = 2;
    if (vm_clock_posix_read(source, ts)) return 0;
#endif
    if (!__atomic_compare_exchange_n(&vm_clock_source, &expected, source, 0,
                                     __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) && expected != source)
        return vm_clock_posix_read(expected, ts) == 0;
    return 1;
}
#endif
int bender_clock_now_ns(uint64_t *out) {
    if (!out) return 0;
#ifdef BENDER_CLOCK_TEST
    if (vm_clock_fake) { if (vm_clock_failure) return 0; *out = vm_clock_value; return 1; }
#endif
#if defined(VM_CLOCK_MACH)
    mach_timebase_info_data_t info;
    uint64_t scale = 0;
#ifdef VM_CLOCK_CACHE
    scale = vm_clock_cache_load();
#endif
    if (!scale) {
        VM_CLOCK_NOTE_QUERY();
        if (mach_timebase_info(&info) != KERN_SUCCESS || !info.numer || !info.denom) return 0;
        scale = ((uint64_t)info.numer << 32) | info.denom;
#ifdef VM_CLOCK_CACHE
        vm_clock_cache_store(scale);
#endif
    }
    return vm_clock_scale(mach_absolute_time(), scale >> 32, (uint32_t)scale, out);
#elif defined(VM_CLOCK_WINDOWS)
    LARGE_INTEGER count, frequency;
    uint64_t scale = 0;
#ifdef VM_CLOCK_CACHE
    scale = vm_clock_cache_load();
#endif
    if (!scale) {
        VM_CLOCK_NOTE_QUERY();
        if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0) return 0;
        scale = (uint64_t)frequency.QuadPart;
#ifdef VM_CLOCK_CACHE
        vm_clock_cache_store(scale);
#endif
    }
    if (!QueryPerformanceCounter(&count) || count.QuadPart < 0) return 0;
    return vm_clock_scale((uint64_t)count.QuadPart, UINT64_C(1000000000), scale, out);
#elif defined(VM_CLOCK_POSIX_ATOMIC) && defined(CLOCK_MONOTONIC)
    struct timespec ts;
    if (!vm_clock_posix_now(&ts) || ts.tv_sec < 0 || ts.tv_nsec < 0 || ts.tv_nsec >= 1000000000L ||
        (uint64_t)ts.tv_sec > (UINT64_MAX - (uint64_t)ts.tv_nsec) / UINT64_C(1000000000)) return 0;
    *out = (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
    return 1;
#else
    return 0;
#endif
}
int bender_clock_available(void) { uint64_t value; return bender_clock_now_ns(&value); }

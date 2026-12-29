/* AI-authored atomics for event flags, counters and pointer publication. */
#ifndef BENDER_PLATFORM_ATOMIC_H
#define BENDER_PLATFORM_ATOMIC_H

#if defined(_MSC_VER)
#include <stdint.h>
#include <stddef.h>
#elif !defined(BENDER_AMALG)
#include <bender.h>
#endif

#ifdef _MSC_VER
#include <intrin.h>

/* Unsuffixed Interlocked operations are full barriers. They also cover the
 * weaker orders requested below, as in the public BenderAtomicInt API.
 * 64-bit operands must be 8-byte aligned, including on 32-bit Windows. */
#define BENDER_ATOMIC_U64_ALIGN __declspec(align(8))

#define bender_atomic_int_load_sc(p) _InterlockedOr((p), 0)
#define bender_atomic_int_exchange_sc(p, v) _InterlockedExchange((p), (v))
#define bender_atomic_int_store_sc(p, v) ((void)_InterlockedExchange((p), (v)))

/* BenderAtomicInt is long on Windows. Keep this layer usable without
 * pulling in the Win64-only public fiber context in an x86 test. */
static inline int bender_atomic_int_cas_acq_rel(volatile long *p, long expected, long desired) {
    return _InterlockedCompareExchange(p, desired, expected) == expected;
}

#ifdef _WIN64
#define bender_atomic_ptr_load_acquire(p) _InterlockedCompareExchangePointer((p), NULL, NULL)
#define bender_atomic_ptr_store_release(p, v) ((void)_InterlockedExchangePointer((p), (v)))
#else
#define bender_atomic_ptr_load_acquire(p) \
    ((void *)(intptr_t)_InterlockedCompareExchange((volatile long *)(p), 0, 0))
#define bender_atomic_ptr_store_release(p, v) \
    ((void)_InterlockedExchange((volatile long *)(p), (long)(intptr_t)(v)))
#endif

#define bender_atomic_u64_load(p, order) \
    ((uint64_t)_InterlockedCompareExchange64((volatile __int64 *)(p), 0, 0))

/* MSVC has a 64-bit CAS intrinsic on x86, but no 64-bit exchange or add. */
#ifdef _M_IX86
static inline void bender_msvc_u64_store(volatile __int64 *p, uint64_t value) {
    __int64 prev, seen = _InterlockedCompareExchange64(p, 0, 0);
    do {
        prev = seen;
        seen = _InterlockedCompareExchange64(p, (__int64)value, prev);
    } while (seen != prev);
}

static inline uint64_t bender_msvc_u64_fetch_add(volatile __int64 *p, uint64_t delta) {
    __int64 prev, seen = _InterlockedCompareExchange64(p, 0, 0);
    do {
        prev = seen;
        seen = _InterlockedCompareExchange64(p, (__int64)((uint64_t)prev + delta), prev);
    } while (seen != prev);
    return (uint64_t)prev;
}
#else
static inline void bender_msvc_u64_store(volatile __int64 *p, uint64_t value) {
    (void)_InterlockedExchange64(p, (__int64)value);
}

static inline uint64_t bender_msvc_u64_fetch_add(volatile __int64 *p, uint64_t delta) {
    return (uint64_t)_InterlockedExchangeAdd64(p, (__int64)delta);
}
#endif

#define bender_atomic_u64_store(p, v, order) bender_msvc_u64_store((volatile __int64 *)(p), (v))
#define bender_atomic_u64_fetch_add(p, v, order) bender_msvc_u64_fetch_add((volatile __int64 *)(p), (v))

#ifdef _WIN64
#define bender_atomic_size_load(p, order) bender_atomic_u64_load((p), order)
#define bender_atomic_size_store(p, v, order) bender_atomic_u64_store((p), (v), order)
#define bender_atomic_size_fetch_add(p, v, order) bender_atomic_u64_fetch_add((p), (v), order)
#else
#define bender_atomic_size_load(p, order) ((size_t)_InterlockedOr((volatile long *)(p), 0))
#define bender_atomic_size_store(p, v, order) ((void)_InterlockedExchange((volatile long *)(p), (long)(v)))
#define bender_atomic_size_fetch_add(p, v, order) \
    ((size_t)_InterlockedExchangeAdd((volatile long *)(p), (long)(v)))
#endif

#else

#define BENDER_ATOMIC_U64_ALIGN

#define bender_atomic_int_load_sc(p) __atomic_load_n((p), __ATOMIC_SEQ_CST)
#define bender_atomic_int_exchange_sc(p, v) __atomic_exchange_n((p), (v), __ATOMIC_SEQ_CST)
#define bender_atomic_int_store_sc(p, v) __atomic_store_n((p), (v), __ATOMIC_SEQ_CST)

static inline int bender_atomic_int_cas_acq_rel(volatile BenderAtomicInt *p,
        BenderAtomicInt expected, BenderAtomicInt desired) {
    return __atomic_compare_exchange_n(p, &expected, desired, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

#define bender_atomic_ptr_load_acquire(p) __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define bender_atomic_ptr_store_release(p, v) __atomic_store_n((p), (v), __ATOMIC_RELEASE)

#define bender_atomic_u64_load(p, order) __atomic_load_n((p), __ATOMIC_##order)
#define bender_atomic_u64_store(p, v, order) __atomic_store_n((p), (v), __ATOMIC_##order)
#define bender_atomic_u64_fetch_add(p, v, order) __atomic_fetch_add((p), (v), __ATOMIC_##order)

#define bender_atomic_size_load(p, order) __atomic_load_n((p), __ATOMIC_##order)
#define bender_atomic_size_store(p, v, order) __atomic_store_n((p), (v), __ATOMIC_##order)
#define bender_atomic_size_fetch_add(p, v, order) __atomic_fetch_add((p), (v), __ATOMIC_##order)

#endif
#endif

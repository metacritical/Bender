/* AI-authored relaxed count gates; these do not publish sidecar contents. */
#ifndef BENDER_NATIVE_ATOMIC_V2_H
#define BENDER_NATIVE_ATOMIC_V2_H
#ifdef BENDER_NATIVE_EXECUTORS
#if defined(_MSC_VER)
#include <windows.h>
static size_t nv2_count_load(size_t *p) { return *(volatile size_t *)p; }
static void nv2_count_add(size_t *p) {
#ifdef _WIN64
    InterlockedIncrement64((volatile LONG64 *)p);
#else
    InterlockedIncrement((volatile LONG *)p);
#endif
}
static void nv2_count_sub(size_t *p) {
#ifdef _WIN64
    InterlockedDecrement64((volatile LONG64 *)p);
#else
    InterlockedDecrement((volatile LONG *)p);
#endif
}
#else
static size_t nv2_count_load(size_t *p) { return __atomic_load_n(p, __ATOMIC_RELAXED); }
static void nv2_count_add(size_t *p) { (void)__atomic_fetch_add(p, 1, __ATOMIC_RELAXED); }
static void nv2_count_sub(size_t *p) { (void)__atomic_fetch_sub(p, 1, __ATOMIC_RELAXED); }
#endif
#endif
#endif

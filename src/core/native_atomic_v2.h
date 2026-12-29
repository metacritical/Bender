/* AI-authored relaxed count gates; these do not publish sidecar contents. */
#ifndef BENDER_NATIVE_ATOMIC_V2_H
#define BENDER_NATIVE_ATOMIC_V2_H
#ifdef BENDER_NATIVE_EXECUTORS
#ifndef BENDER_AMALG
#include "platform_atomic.h"
#endif
static size_t nv2_count_load(size_t *p) {
    return bender_atomic_size_load(p, RELAXED);
}
static void nv2_count_add(size_t *p) {
    (void)bender_atomic_size_fetch_add(p, 1, RELAXED);
}
static void nv2_count_sub(size_t *p) {
    (void)bender_atomic_size_fetch_add(p, (size_t)-1, RELAXED);
}
#endif
#endif

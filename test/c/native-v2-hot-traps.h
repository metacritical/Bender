/* AI-authored test-only libc allocation boundary instrumentation. */
#ifndef BENDER_NATIVE_V2_HOT_TRAPS_H
#define BENDER_NATIVE_V2_HOT_TRAPS_H
#include <stdlib.h>
extern void bender_native_v2_test_effect(void);
static inline void *nv2_trap_malloc(size_t n) {
    bender_native_v2_test_effect(); return malloc(n);
}
static inline void *nv2_trap_calloc(size_t n, size_t s) {
    bender_native_v2_test_effect(); return calloc(n, s);
}
static inline void *nv2_trap_realloc(void *p, size_t n) {
    bender_native_v2_test_effect(); return realloc(p, n);
}
#define malloc nv2_trap_malloc
#define calloc nv2_trap_calloc
#define realloc nv2_trap_realloc
#endif

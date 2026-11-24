/* AI-authored internal prospective snapshot. Not an execution lease. */
#ifndef BENDER_NATIVE_REGISTRY_INTERNAL_H
#define BENDER_NATIVE_REGISTRY_INTERNAL_H
#ifndef BENDER_AMALG
#include <bender.h>
#endif
typedef struct {
    uint32_t generation;
    const BenderNativeCode *unique;
    int poisoned;
    int ambiguous;
} BenderNativeRegistrySnapshot;
uint32_t bender_native_registry_generation_hint(void);
BenderNativeRegistrySnapshot bender_native_registry_snapshot(BenderFuncDef *d);
#if defined(BENDER_NATIVE_REGISTRY_TESTING) && defined(BENDER_NATIVE_EXECUTORS)
void bender_native_registry_test_near_wrap(void);
#endif
#endif

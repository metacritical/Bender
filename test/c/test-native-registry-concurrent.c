/* AI-authored stress test: independent thread-local VMs, shared registry. */
#include <bender.h>
#include "native_registry_internal.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static BenderNativeStep never_run(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    (void)f; (void)d; (void)pc; return BENDER_NATIVE_VM;
}
static const BenderNativeCode descriptor = { .execute = never_run };
static void *worker(void *arg) {
    (void)arg;
    for (int i = 0; i < 1800; ++i) {
        bender_native_registry_add(&descriptor);
        int count = bender_native_registry_count();
        uint32_t generation = bender_native_registry_generation();
        BenderNativeRegistrySnapshot s = bender_native_registry_snapshot(NULL);
        assert(count >= 0 && count <= 4096);
        assert(generation <= s.generation);
        assert(!s.unique);
        (void)bender_native_stat(BENDER_NATIVE_STAT_REGISTRY_OVERFLOWS);
    }
    return NULL;
}
int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "boundary")) {
    /* Precisely exercise the last accepted slot before the concurrent overflow. */
    for (int i = 0; i < 4095; ++i) bender_native_registry_add(&descriptor);
    BenderNativeRegistrySnapshot before = bender_native_registry_snapshot(NULL);
    assert(!before.poisoned && bender_native_registry_count() == 4095);
    bender_native_registry_add(&descriptor);
    BenderNativeRegistrySnapshot full = bender_native_registry_snapshot(NULL);
    assert(!full.poisoned && bender_native_registry_count() == 4096);
    assert(!bender_native_stat(BENDER_NATIVE_STAT_REGISTRY_OVERFLOWS));
    bender_native_registry_add(&descriptor);
    BenderNativeRegistrySnapshot overflow = bender_native_registry_snapshot(NULL);
    assert(overflow.poisoned && bender_native_stat(BENDER_NATIVE_STAT_REGISTRY_OVERFLOWS) == 1);
    return 0;
    }
    pthread_t threads[4];
    for (int i = 0; i < 4; ++i) assert(!pthread_create(&threads[i], NULL, worker, NULL));
    for (int i = 0; i < 4; ++i) assert(!pthread_join(threads[i], NULL));
    BenderNativeRegistrySnapshot s = bender_native_registry_snapshot(NULL);
    assert(s.poisoned && s.generation == 7200 && !s.unique);
    assert(bender_native_registry_count() == 4096);
    assert(bender_native_stat(BENDER_NATIVE_STAT_REGISTRY_OVERFLOWS) == 7200 - 4096);
    puts("concurrent registry stress passed");
    return 0;
}

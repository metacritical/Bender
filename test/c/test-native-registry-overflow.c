/* AI-authored: the native descriptor registry is a fixed-size process-wide
 * table. Publishing past its capacity must be counted in
 * BENDER_NATIVE_STAT_REGISTRY_OVERFLOWS, not only warned about once on stderr.
 * Uses synthetic zero-length descriptors through the public API, so it needs
 * no emitted native code and does not depend on the capacity constant. The
 * descriptors are never attached or run. Requires a BENDER_NATIVE_EXECUTORS
 * build of libbender.a. */
#include <bender.h>
#include <assert.h>
#include <stdio.h>

static BenderNativeStep never_run(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    (void)f; (void)d; (void)pc;
    return BENDER_NATIVE_VM;
}

static const BenderNativeCode synthetic = {
    .execute = never_run,
};

int main(void) {
    bender_init();
    assert(bender_native_stat(BENDER_NATIVE_STAT_REGISTRY_OVERFLOWS) == 0);
    /* Fill to capacity, discovering it from the public count. */
    int added = 0;
    int before = bender_native_registry_count();
    while (added < 1000000) {
        bender_native_registry_add(&synthetic);
        added++;
        if (bender_native_registry_count() == before + added - 1) break; /* full */
    }
    assert(added < 1000000 && "registry never reported full");
    int capacity = bender_native_registry_count();
    assert(capacity > 0);
    assert(bender_native_stat(BENDER_NATIVE_STAT_REGISTRY_OVERFLOWS) == 1);
    for (int i = 0; i < 6; i++) bender_native_registry_add(&synthetic);
    assert(bender_native_registry_count() == capacity && "refused adds must not grow the registry");
    assert(bender_native_stat(BENDER_NATIVE_STAT_REGISTRY_OVERFLOWS) == 7);
    /* Counters outside the registry are untouched. */
    assert(bender_native_stat(BENDER_NATIVE_STAT_ATTACH_ATTACHED) == 0);
    printf("native registry overflow counted: capacity %d, overflows 7\n", capacity);
    bender_deinit();
    return 0;
}

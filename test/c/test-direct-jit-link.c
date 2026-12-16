/* AI-authored launcher fixture. Link against separately compiled execmem.c
 * variants so the runtime actually computes its own direct-JIT policy. */
#include "../../src/core/state.h"
#include "../../src/core/util.h"
#include <assert.h>

#ifdef TEST_EXPLICIT_DIRECT
#if defined(BENDER_DIRECT_ARM64)
#define BENDER_JIT_REQUIRE_ARM64 1
#elif defined(BENDER_DIRECT_X64)
#define BENDER_JIT_REQUIRE_X64 1
#elif defined(BENDER_DIRECT_X86)
#define BENDER_JIT_REQUIRE_X86 1
#else
#error The linked-policy test requires a direct-capable compiler target
#endif
#endif
#include <bender-auto-jit.h>

BENDER_THREAD_LOCAL BenderVM bender_vm;

/* Supply the capi.c dependencies without linking the rest of the runtime. */
BenderAtomicInt bender_atomic_load(BenderAtomicInt volatile *value) {
    return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}

void bender_atomic_store_release(BenderAtomicInt volatile *value, BenderAtomicInt next) {
    __atomic_store_n(value, next, __ATOMIC_RELEASE);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    if (!strcmp(argv[1], "forbid")) bender_execmem_forbid();
    bender_auto_jit_start();
    assert((bender_vm.auto_jit_entry != NULL) == !strcmp(argv[1], "bound"));
    return 0;
}

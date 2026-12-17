/* AI-authored mixed-compilation-unit guard witness.
 * This launcher is always built without the shared-divide flag. execmem.c
 * is compiled separately with/without it and linked to this same object. */
#include "../../src/core/state.h"
#include <bender-native-helper.h>
#include <assert.h>
#include <stdio.h>

#if !defined(__APPLE__) || !defined(BENDER_DIRECT_ARM64) || !defined(__clang__)
#error "indexed divide policy witness needs macOS ARM64 Clang"
#endif
#if BENDER_NATIVE_DIVIDE_AVAILABLE
#error "the launcher must not be compiled with the shared divide mode"
#endif
#if defined(TEST_EXPECT_NATIVE) && !defined(BENDER_NATIVE_EXECUTORS)
#error "native-executor fixture unexpectedly disabled"
#endif
#if !defined(TEST_EXPECT_NATIVE) && defined(BENDER_NATIVE_EXECUTORS)
#error "native-executor fixture unexpectedly enabled"
#endif

BENDER_API int bender_auto_jit_callee_ok(BenderFiber *, BenderFunction *);
BENDER_THREAD_LOCAL BenderVM bender_vm;
int bender_native_work_counting;
static int strip_calls, gc_calls;

uint32_t bender_native_registry_generation_hint(void) { return 0; }
int bender_native_strip_call_ok(BenderFiber *f, int32_t headroom, int fns) {
    (void)f; (void)headroom; (void)fns;
    ++strip_calls;
    return 1;
}
int bender_native_gc_due(void) { ++gc_calls; return 0; }

int main(int argc, char **argv) {
    assert(argc == 2);
    BenderFuncDef d = {0};
    BenderFunction f = {0};
    BenderFiber fiber = {0};
    f.def = &d;
    fiber.capacity = 100;
    int allowed = bender_auto_jit_callee_ok(&fiber, &f);
    if (argv[1][0] == 'y') {
        assert(allowed == 1 && strip_calls == 1 && gc_calls == 1);
    } else {
        assert(allowed == 0 && strip_calls == 0 && gc_calls == 0);
    }
    puts("indexed runtime divide admission: ok");
    return 0;
}

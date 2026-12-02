/* AI-authored isolated startup-registration probe. The compiler is already
 * gone when this process starts. No running/parked frame is modified. */
#include "leaf-bundle.h"
#include "fixture.h"
#include <assert.h>
#include <dlfcn.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t now_ns(void) {
    struct timespec time;
    assert(!clock_gettime(CLOCK_MONOTONIC, &time));
    return (uint64_t)time.tv_sec * UINT64_C(1000000000) + (uint64_t)time.tv_nsec;
}

static uint64_t exits(void) {
    return bender_native_exit_stat(JOP_RETURN);
}

static double run(BenderFunction *fn, BenderFiber **fiber, double x, double y) {
    const Bender args[2] = {bender_wrap_number(x), bender_wrap_number(y)};
    Bender result;
    assert(BENDER_SIGNAL_OK == bender_pcall(fn, 2, args, &result, fiber));
    assert(bender_checktype(result, BENDER_NUMBER));
    return bender_unwrap_number(result);
}

static void preregister(BenderFunction *fn, DesktopLeafUnit unit) {
    assert(unit.version == DESKTOP_LEAF_UNIT_VERSION && unit.size == sizeof(unit) &&
           unit.code_size == sizeof(BenderNativeCode) && unit.fixture == DESKTOP_LEAF_FIXTURE);
    const BenderNativeCode *code = unit.code;
    /* Fixture-specific obligations, beyond the existing verifier. */
    assert(code && code->length == 5 && code->slotcount == 6 && code->arity == 2 &&
           code->constants_length == 0 && code->shift_boundary_contract == 0 &&
           code->known_capture_mask == NULL && code->region_mask_words == 1 &&
           code->region_mask && code->region_mask[0] == UINT64_C(0x1f));
    BenderFuncDef *d = fn->def;
    /* No other runtime, no publication path, no live or parked invocation. */
    assert(!bender_native_registry_count() && !bender_native_registry_generation());
    assert(!d->native_code && !d->native_verified);
    assert(bender_native_matches(d, code));
    bender_debug_break(d, 0);
    assert(!bender_native_matches(d, code)); /* Never speculatively register. */
    bender_debug_unbreak(d, 0);
    uint32_t word = d->bytecode[0];
    d->bytecode[0] = (word & ~UINT32_C(0xFF)) | JOP_SUBTRACT;
    assert(word != d->bytecode[0]);
    bender_native_invalidate();
    assert(!bender_native_matches(d, code));
    d->bytecode[0] = word;
    bender_native_invalidate();
    assert(!d->native_code && !d->native_verified);
    assert(bender_native_matches(d, code) && bender_native_register(fn, code));
    assert(d->native_code == code && !bender_native_registry_count());
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *mode = argv[1];
    uint64_t load_ns = 0, verify_ns = 0;
    int native = 0;
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender value;
    assert(!bender_dostring(env, fixture_source, FIXTURE_NAME, &value));
    assert(bender_checktype(value, BENDER_FUNCTION));
    bender_gcroot(value);
    BenderFunction *fn = bender_unwrap_function(value);
    assert(!fn->def->native_code && !fn->def->environments_length);
#ifdef DESKTOP_LINKED
    assert(!strcmp(mode, "linked"));
    preregister(fn, desktop_leaf_bundle_v1());
    native = 1;
#else
    const int missing = !strcmp(mode, "missing");
    if (missing || !strcmp(mode, "bundle")) {
        const char *opt = getenv("BENDER_JIT");
        if (!opt || strcmp(opt, "clang")) {
            fputs("bundle mode requires BENDER_JIT=clang\n", stderr);
            return 2;
        }
        uint64_t start = now_ns();
        /* RTLD_FIRST: lookup must come from this bundle, not its dependencies.
         * Trusted, constructor-free bundle, inspected by the parent script.
         * Intentionally retained through process exit. */
        void *handle = dlopen(missing ? DESKTOP_MISSING_BUNDLE : DESKTOP_BUNDLE,
                              RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
        DesktopLeafGetter getter = handle ? (DesktopLeafGetter)dlsym(handle, "desktop_leaf_bundle_v1") : NULL;
        load_ns = now_ns() - start;
        if (getter) {
            assert(!missing);
            start = now_ns();
            preregister(fn, getter());
            verify_ns = now_ns() - start;
            native = 1;
        } else {
            const char *why = dlerror();
            fprintf(stderr, "bundle load refused; interpreting: %s\n", why ? why : "no getter");
        }
    } else {
        assert(!strcmp(mode, "interp"));
    }
#endif
    assert(!bender_native_registry_count());
    const uint64_t start_exits = exits();
    uint64_t start = now_ns();
    double result = run(fn, NULL, 2, 5);
    uint64_t first_ns = now_ns() - start;
    const uint64_t first_exits = exits() - start_exits;
    assert(result == 47.0 && first_exits == (uint64_t)native);
    /* Numeric inputs reach the VM return boundary only after executing all
     * four arithmetic opcodes. No extra per-op counters in the timed TU. */
    BenderFiber *fiber = bender_fiber(fn, 64, 2, (Bender[]){bender_wrap_integer(2), bender_wrap_integer(5)});
    assert(fiber);
    BenderFiber *rooted_fiber = fiber;
    bender_gcroot(bender_wrap_fiber(fiber));
    assert(run(fn, &fiber, 2, 5) == result);
    enum { CALLS = 100000 };
    const uint64_t warm_exits = exits();
    start = now_ns();
    for (int i = 0; i < CALLS; ++i) assert(run(fn, &fiber, 2, 5) == result);
    uint64_t warm_ns = now_ns() - start;
    assert(fiber == rooted_fiber);
    assert(exits() - warm_exits == (uint64_t)native * CALLS);
    printf("{\"result\":%.17g,\"native_return_boundaries_first\":%" PRIu64
           ",\"native_return_boundaries_warm\":%" PRIu64 ",\"warm_calls\":%d"
           ",\"dlopen_dlsym_ns\":%" PRIu64 ",\"verify_preregister_ns\":%" PRIu64
           ",\"first_call_ns\":%" PRIu64 ",\"warm_calls_ns\":%" PRIu64 "}\n",
           result, first_exits, exits() - warm_exits, CALLS, load_ns, verify_ns, first_ns, warm_ns);
    bender_gcunroot(bender_wrap_fiber(fiber));
    bender_gcunroot(value);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}

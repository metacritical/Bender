/* AI-authored differential for the speculative numeric-prefix scan.
 * Slot zero may hold a signaling NaN. Only slots 1..3 are ever accessed. */
#include "state.h"
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#include "native.c"

static void test(BenderFunction *fn, uint64_t first, int fast) {
    int flags[2];
    unsigned long before = PREFIX_PROBE[3];
    for (int side = 0; side < 2; side++) {
        fn->def->native_code = NULL;
        if (side) assert(bender_native_register(fn, &PREFIX_CODE));
        BenderArray *a = bender_array(4);
        for (int i = 0; i < 4; i++) bender_array_push(a, bender_wrap_integer(i));
        a->data[0] = bender_nanbox_from_bits(first);
        Bender args[] = {bender_wrap_array(a), bender_wrap_array(a)};
        BenderFiber *fiber = bender_fiber(fn, 64, 2, args);
        assert(fiber);
        Bender out;
        assert(!feclearexcept(FE_ALL_EXCEPT));
        assert(!feraiseexcept(FE_DIVBYZERO));
        BenderSignal sig = bender_continue(fiber, bender_wrap_nil(), &out);
        flags[side] = fetestexcept(FE_ALL_EXCEPT);
        assert(sig == BENDER_SIGNAL_OK);
        assert(bender_u64(out) == bender_u64(bender_wrap_integer(33)));
        assert(bender_u64(a->data[0]) == first);
        for (int i = 1; i < 4; i++)
            assert(bender_u64(a->data[i]) == bender_u64(bender_wrap_integer(i + 3)));
        if (!side) assert(PREFIX_PROBE[3] == before);
    }
    if (flags[0] != flags[1])
        fprintf(stderr, "unread prefix: VM flags=%x native flags=%x\n", flags[0], flags[1]);
    assert((flags[0] & FE_DIVBYZERO) && !(flags[0] & FE_INVALID) && flags[0] == flags[1]);
    assert(PREFIX_PROBE[3] - before == (fast ? 12 : 0));
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    assert(!bender_dostring(env, argv[1], "fixture", NULL));
    Bender fn;
    assert(bender_resolve(env, bender_csymbol("skip-first"), &fn));
    BenderFunction *skip = bender_unwrap_function(fn);
    test(skip, UINT64_C(0x8000000000000000), 1);
    test(skip, UINT64_C(0x7ff0000000000001), 0);
    test(skip, UINT64_C(0xfff0000000000001), 0);
    test(skip, UINT64_C(0x7ff8000000000001), 0);
    test(skip, bender_u64(bender_wrap_nil()), 0);
    test(skip, UINT64_C(0xfff0000000000000), 1);
    bender_deinit();
    return 0;
}

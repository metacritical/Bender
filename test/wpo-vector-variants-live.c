/* AI-authored: force the selected machine loop to publish at a real poll.
 * Compare with a separate VM fiber, collect, then resume the parked frame. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#include "native.c"

static BenderSignal turn(BenderFiber *f, Bender *result) {
    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = 7;
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_DIVBYZERO));
    return bender_continue(f, bender_wrap_nil(), result);
}

static void replay(BenderTable *env, BenderFunction *fn, const char *init, unsigned long *probe) {
    Bender values[2];
    BenderFiber *fiber[2];
    bender_vm.quantum = 0;
    for (int i = 0; i < 2; i++) {
        assert(!bender_dostring(env, init, "receiver", values + i));
        bender_gcroot(values[i]);
        Bender args[] = {values[i], bender_wrap_integer(1), bender_wrap_integer(41)};
        fiber[i] = bender_fiber(fn, 64, 3, args);
        bender_gcroot(bender_wrap_fiber(fiber[i]));
    }
    unsigned turns = 0;
    unsigned long interrupts = probe[2];
    for (;;) {
        Bender x, y;
        fn->def->native_code = NULL;
        BenderSignal a = turn(fiber[0], &x);
        int flags = fetestexcept(FE_ALL_EXCEPT);
        int budget = bender_vm.quantum_remaining;
        assert(bender_native_register(fn, &CODE));
        BenderSignal b = turn(fiber[1], &y);
        assert(a == b && flags == fetestexcept(FE_ALL_EXCEPT));
        assert(budget == bender_vm.quantum_remaining);
        for (int j = 0; j < 2; j++)
            assert(bender_u64(bender_getindex(values[0], j)) == bender_u64(bender_getindex(values[1], j)));
        if (a == BENDER_SIGNAL_OK) {
            assert(bender_u64(x) == bender_u64(y));
            assert(bender_unwrap_number(bender_getindex(values[1], 1)) == 41.25);
            break;
        }
        assert(a == BENDER_SIGNAL_INTERRUPT && ++turns < 12);
        assert(bender_fiber_frame(fiber[0])->pc == bender_fiber_frame(fiber[1])->pc);
        assert(bender_unwrap_number(bender_getindex(values[1], 0)) > 0);
        bender_collect();
        for (int j = 0; j < fn->def->slotcount; j++) {
            Bender lhs = fiber[0]->data[fiber[0]->frame + j];
            Bender rhs = fiber[1]->data[fiber[1]->frame + j];
            if (bender_u64(lhs) == bender_u64(values[0])) lhs = values[1];
            assert(bender_u64(lhs) == bender_u64(rhs));
        }
    }
    assert(turns && probe[2] > interrupts);
    printf("%s: %u interrupted turns\n", init, turns);
    for (int i = 0; i < 2; i++) {
        bender_gcunroot(bender_wrap_fiber(fiber[i]));
        bender_gcunroot(values[i]);
    }
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender value;
    assert(!bender_dostring(env, argv[1], "fixture", NULL));
    assert(bender_resolve(env, bender_csymbol("bump!"), &value));
    BenderFunction *fn = bender_unwrap_function(value);
    replay(env, fn, "(float-array 2)", FLOAT);
    replay(env, fn, "(double-array 2)", DOUBLE);
    replay(env, fn, "@[0 0]", ARRAY);
    bender_deinit();
    return 0;
}

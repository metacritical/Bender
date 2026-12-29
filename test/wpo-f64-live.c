/* AI-authored: run the original function with and without its linked strip
 * one scheduler turn at a time. The runner supplies the fixture definition. */
#include "state.h"
#include "fiber.h"
#include "tvec.h"
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#include <string.h>
#include "native.c"

static unsigned turns;

static BenderSignal resume(BenderFiber *fiber, Bender *out, int budget) {
    bender_vm.quantum = budget != 0;
    bender_vm.quantum_inherit = budget;
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_DIVBYZERO));
    return bender_continue(fiber, bender_wrap_nil(), out);
}

static void replay(BenderTable *env, BenderFunction *fn, int borrowed, int dirty,
                   double key, int count, int budget) {
    double data[2][4] = {{0}};
    Bender arg[2][3];
    BenderFiber *fibers[2];
    BenderTVec *vec[2];
    bender_vm.quantum = 0;
    for (int i = 0; i < 2; i++) {
        if (borrowed) {
            arg[i][0] = bender_tvec_borrow(data[i], 4, 1, 0);
        } else {
            assert(!bender_dostring(env, "(tvec/new :f64 4)", "vector", &arg[i][0]));
        }
        bender_gcroot(arg[i][0]);
        vec[i] = bender_unwrap_abstract(arg[i][0]);
        if (dirty) {
            uint64_t bits = UINT64_C(0x7ff4000000000001);
            memcpy(vec[i]->data, &bits, sizeof bits);
            vec[i]->foreign_nan = 1;
        }
        arg[i][1] = bender_wrap_number(key);
        arg[i][2] = bender_wrap_number(count);
        fibers[i] = bender_fiber(fn, 64, 3, arg[i]);
        bender_gcroot(bender_wrap_fiber(fibers[i]));
    }
    unsigned long spec = COUNTERS[0], generic = COUNTERS[2], refused = COUNTERS[1];
    for (;;) {
        Bender x, y;
        fn->def->native_code = NULL;
        BenderSignal a = resume(fibers[0], &x, budget);
        int flags = fetestexcept(FE_ALL_EXCEPT);
        int remaining = bender_vm.quantum_remaining;
        assert(bender_native_register(fn, &CODE));
        BenderSignal b = resume(fibers[1], &y, budget);
        assert(flags == fetestexcept(FE_ALL_EXCEPT));
        assert(a == b && remaining == bender_vm.quantum_remaining);
        assert(!memcmp(vec[0]->data, vec[1]->data, sizeof data[0]));
        if (a == BENDER_SIGNAL_OK) {
            assert(bender_equals(x, y) && bender_unwrap_number(y) == count);
            break;
        }
        assert(a == BENDER_SIGNAL_INTERRUPT && ++turns < 100);
        BenderStackFrame *left = bender_fiber_frame(fibers[0]);
        BenderStackFrame *right = bender_fiber_frame(fibers[1]);
        assert(left->pc == right->pc && left->func == right->func);
        for (int i = 1; i < fn->def->slotcount; i++) {
            assert(bender_u64(fibers[0]->data[fibers[0]->frame + i]) ==
                   bender_u64(fibers[1]->data[fibers[1]->frame + i]));
        }
    }
    if (!count) {
        assert(COUNTERS[1] > refused);
    } else if (FAST && (dirty || borrowed)) {
        assert(COUNTERS[0] == spec && COUNTERS[2] > generic);
    } else {
        assert(COUNTERS[0] > spec);
    }
    for (int i = 0; i < 2; i++) {
        if (borrowed) bender_tvec_unborrow(arg[i][0]);
        bender_gcunroot(bender_wrap_fiber(fibers[i]));
        bender_gcunroot(arg[i][0]);
    }
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender value;
    assert(!bender_dostring(env, argv[1], "fixture", NULL));
    assert(bender_resolve(env, bender_csymbol("touch!"), &value));
    BenderFunction *fn = bender_unwrap_function(value);
    replay(env, fn, 0, 1, 0.5, 0, 0);
    replay(env, fn, 0, 1, 0, 7, 0);
    replay(env, fn, 1, 0, 1, 7, 0);
    replay(env, fn, 0, 0, 1, 41, 7);
    assert(turns && STRIP[2]);
    printf("FP, ownership, interrupted frame and resume: %u turns\n", turns);
    bender_deinit();
    return 0;
}

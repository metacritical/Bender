/* AI-authored: compare linked execution with the VM at every scheduler
 * return. The runner supplies the source for the exact linked function. */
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

static void replay(BenderFunction *fn, double key, int count, int budget,
                   int alias, int64_t right_length, int expected_signal) {
    double data[2][2][4] = {{{0}}};
    BenderFiber *fibers[2];
    Bender args[2][4];
    bender_vm.quantum = 0;
    for (int i = 0; i < 2; i++) {
        args[i][0] = bender_tvec_borrow(data[i][0], 4, 1, 0);
        bender_gcroot(args[i][0]);
        args[i][1] = alias ? args[i][0] : bender_tvec_borrow(data[i][1], right_length, 1, 0);
        if (!alias) bender_gcroot(args[i][1]);
        args[i][2] = bender_wrap_number(key);
        args[i][3] = bender_wrap_integer(count);
        fibers[i] = bender_fiber(fn, 64, 4, args[i]);
        bender_gcroot(bender_wrap_fiber(fibers[i]));
    }
    for (;;) {
        Bender x, y;
        fn->def->native_code = NULL;
        BenderSignal vm = resume(fibers[0], &x, budget);
        int flags = fetestexcept(FE_ALL_EXCEPT);
        int remaining = bender_vm.quantum_remaining;
        assert(bender_native_register(fn, &CODE));
        BenderSignal native = resume(fibers[1], &y, budget);
        assert(vm == native && flags == fetestexcept(FE_ALL_EXCEPT));
        assert(remaining == bender_vm.quantum_remaining);
        assert(!memcmp(data[0], data[1], sizeof data[0]));
        if (vm != BENDER_SIGNAL_INTERRUPT) {
            assert(vm == expected_signal);
            if (vm == BENDER_SIGNAL_OK) {
                assert(bender_u64(x) == bender_u64(y));
                assert(bender_u64(y) == bender_u64(args[1][2]));
            } else {
                assert(bender_equals(x, y));
            }
            break;
        }
        assert(++turns < 100);
        BenderStackFrame *left = bender_fiber_frame(fibers[0]);
        BenderStackFrame *right = bender_fiber_frame(fibers[1]);
        assert(left->pc == right->pc && left->func == right->func);
        for (int i = 0; i < fn->def->slotcount; i++) {
            uint64_t expected = bender_u64(fibers[0]->data[fibers[0]->frame + i]);
            for (int arg = 0; arg < 2; arg++) {
                if (expected == bender_u64(args[0][arg])) {
                    expected = bender_u64(args[1][arg]);
                    break;
                }
            }
            assert(expected == bender_u64(fibers[1]->data[fibers[1]->frame + i]));
        }
    }
    for (int i = 0; i < 2; i++) {
        if (!alias) {
            bender_tvec_unborrow(args[i][1]);
            bender_gcunroot(args[i][1]);
        }
        bender_tvec_unborrow(args[i][0]);
        bender_gcunroot(args[i][0]);
        bender_gcunroot(bender_wrap_fiber(fibers[i]));
    }
}

static double from_bits(uint64_t bits) {
    double number;
    memcpy(&number, &bits, sizeof number);
    return number;
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender value;
    assert(!bender_dostring(env, argv[1], "fixture", NULL));
    assert(bender_resolve(env, bender_csymbol("touch64!"), &value));
    BenderFunction *fn = bender_unwrap_function(value);
    unsigned long exits = STRIP[1];
    replay(fn, -0.0, 7, 0, 1, 4, BENDER_SIGNAL_OK);
    assert(STRIP[1] > exits);
    /* Two array calls and the latch each charge one poll. A budget of 7
     * always expires in boxed code at the first call (6 fresh polls after
     * re-executing it). Also force expiry at the second call and the latch. */
    for (int budget = 6; budget <= 8; ++budget) {
        unsigned before = turns;
        unsigned long interrupted = STRIP[2];
        replay(fn, 1, 41, budget, 0, 4, BENDER_SIGNAL_OK);
        assert(turns > before);
        if (budget == 6) assert(STRIP[2] > interrupted);
    }
    exits = STRIP[1];
    replay(fn, 2, 7, 0, 0, 1, BENDER_SIGNAL_ERROR);
    assert(STRIP[1] > exits);
    replay(fn, 0.5, 7, 0, 1, 4, BENDER_SIGNAL_ERROR);
    replay(fn, 0.5, 0, 0, 1, 4, BENDER_SIGNAL_OK);
    replay(fn, 4.5, 7, 0, 1, 4, BENDER_SIGNAL_ERROR);
    replay(fn, from_bits(UINT64_C(0x7ff8000000000001)), 7, 0, 1, 4, BENDER_SIGNAL_ERROR);
    replay(fn, from_bits(UINT64_C(0x7ff0000000000001)), 7, 0, 1, 4, BENDER_SIGNAL_ERROR);
    /* Exercise inexact metadata with a valid index into the real storage. */
    unsigned long refused = STRIP[0];
    replay(fn, 0, 1, 0, 0, INT64_C(9007199254740993), BENDER_SIGNAL_OK);
    if (FAST) assert(STRIP[0] > refused);
    printf("FP flags, poll charges and frame recovery: %u interrupt turns\n", turns);
    bender_deinit();
    return 0;
}

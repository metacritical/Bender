/* AI-authored: exercise the exact emitted executor and compare its effects
 * with the VM after each scheduler return. */
#include "state.h"
#include "fiber.h"
#include "tvec.h"
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#include <string.h>

static unsigned reuse_hits, turns;
#define NXLS_VECTOR_REUSE_TEST_HIT() ((void)++reuse_hits)
#include "native.c"

enum Storage { DISJOINT, SAME_OWNER, BORROWED_SOURCE, BORROWED_WRITE, BOTH_BORROWED };

static BenderSignal resume(BenderFiber *fiber, Bender *out, int budget) {
    bender_vm.quantum = budget != 0;
    bender_vm.quantum_inherit = budget;
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_DIVBYZERO));
    return bender_continue(fiber, bender_wrap_nil(), out);
}

static void replay(BenderTable *env, BenderFunction *fn, enum Storage storage,
                   double key, int count, int budget, int short_right,
                   uint64_t source_bits, BenderSignal expected, int hits) {
    Bender args[2][5], owners[2][3];
    double *data[2][3];
    BenderFiber *fibers[2];
    bender_vm.quantum = 0;
    for (int side = 0; side < 2; side++) {
        for (int slot = 0; slot < 3; slot++) {
            const char *make = short_right && slot == 2 ? "(tvec/new :f64 1)" : "(tvec/new :f64 4)";
            assert(!bender_dostring(env, make, "vector", &owners[side][slot]));
            bender_gcroot(owners[side][slot]);
            args[side][slot] = owners[side][slot];
            BenderTVec *v = bender_unwrap_abstract(owners[side][slot]);
            data[side][slot] = v->data;
            if (slot == 0) {
                memcpy(data[side][slot], &source_bits, sizeof source_bits);
                data[side][slot][1] = 3.5;
                data[side][slot][2] = 7.0;
                v->foreign_nan = source_bits == UINT64_C(0x7ff4000000000001);
            }
        }
        if (storage == SAME_OWNER) args[side][1] = owners[side][0];
        if (storage == BORROWED_SOURCE || storage == BOTH_BORROWED) {
            args[side][0] = bender_tvec_borrow(data[side][0], 4, 1, 0);
            bender_gcroot(args[side][0]);
        }
        if (storage == BORROWED_SOURCE) args[side][1] = owners[side][0];
        if (storage == BORROWED_WRITE || storage == BOTH_BORROWED) {
            /* The second store must also be guarded, even though the first
             * reuse cannot yet see it. Both borrowed wrappers can alias. */
            args[side][2] = bender_tvec_borrow(data[side][0], 4, 1, 0);
            bender_gcroot(args[side][2]);
        }
        args[side][3] = bender_wrap_number(key);
        args[side][4] = bender_wrap_integer(count);
        fibers[side] = bender_fiber(fn, 64, 5, args[side]);
        bender_gcroot(bender_wrap_fiber(fibers[side]));
    }

    unsigned before = reuse_hits;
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
        for (int slot = 0; slot < 3; slot++)
            assert(!memcmp(data[0][slot], data[1][slot],
                           (short_right && slot == 2 ? 1 : 4) * sizeof(double)));
        if (vm != BENDER_SIGNAL_INTERRUPT) {
            assert(vm == expected);
            if (vm == BENDER_SIGNAL_OK) assert(bender_u64(x) == bender_u64(y));
            else assert(bender_equals(x, y));
            break;
        }
        assert(++turns < 256);
        BenderStackFrame *left = bender_fiber_frame(fibers[0]);
        BenderStackFrame *right = bender_fiber_frame(fibers[1]);
        assert(left->pc == right->pc && left->func == right->func);
        for (int slot = 0; slot < fn->def->slotcount; slot++) {
            uint64_t word = bender_u64(fibers[0]->data[fibers[0]->frame + slot]);
            for (int arg = 0; arg < 3; arg++) {
                if (word == bender_u64(args[0][arg])) {
                    word = bender_u64(args[1][arg]);
                    break;
                }
            }
            assert(word == bender_u64(fibers[1]->data[fibers[1]->frame + slot]));
        }
    }
    if (FAST && hits < 0) assert(reuse_hits > before);
    else assert(reuse_hits - before == (unsigned)(FAST ? hits : 0));

    for (int side = 0; side < 2; side++) {
        bender_gcunroot(bender_wrap_fiber(fibers[side]));
        for (int slot = 0; slot < 3; slot++) {
            BenderTVec *arg = bender_unwrap_abstract(args[side][slot]);
            if (!arg->block) {
                bender_tvec_unborrow(args[side][slot]);
                bender_gcunroot(args[side][slot]);
            }
            bender_gcunroot(owners[side][slot]);
        }
    }
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender value;
    assert(!bender_dostring(env, argv[1], "fixture", NULL));
    assert(bender_resolve(env, bender_csymbol("reuse64!"), &value));
    BenderFunction *fn = bender_unwrap_function(value);
    uint64_t minus_zero = UINT64_C(0x8000000000000000);
    unsigned long exits = STRIP[1];
    replay(env, fn, DISJOINT, -0.0, 7, 0, 0, minus_zero, BENDER_SIGNAL_OK, 14);
    assert(STRIP[1] > exits);
    replay(env, fn, DISJOINT, 1, 41, 6, 0, minus_zero, BENDER_SIGNAL_OK, -1);
    assert(turns && STRIP[2]);
    replay(env, fn, DISJOINT, 1, 41, 7, 0, minus_zero, BENDER_SIGNAL_OK, -1);
    replay(env, fn, SAME_OWNER, 1, 7, 0, 0, minus_zero, BENDER_SIGNAL_OK, 0);
    replay(env, fn, BORROWED_SOURCE, 1, 7, 0, 0, minus_zero, BENDER_SIGNAL_OK, 0);
    replay(env, fn, BORROWED_WRITE, 1, 7, 0, 0, minus_zero, BENDER_SIGNAL_OK, 0);
    replay(env, fn, BOTH_BORROWED, 1, 7, 0, 0, minus_zero, BENDER_SIGNAL_OK, 0);
    replay(env, fn, DISJOINT, 0, 7, 0, 0, UINT64_C(0x7ff4000000000001), BENDER_SIGNAL_OK, 14);
    replay(env, fn, DISJOINT, 2, 1, 0, 1, minus_zero, BENDER_SIGNAL_ERROR, 1);
    replay(env, fn, DISJOINT, 0.5, 1, 0, 0, minus_zero, BENDER_SIGNAL_ERROR, 0);
    replay(env, fn, DISJOINT, 0.5, 0, 0, 0, minus_zero, BENDER_SIGNAL_OK, 0);
    printf("reuse hits: %u; matching FP, poll state, bytes and frames: %u interrupt turns\n",
           reuse_hits, turns);
    bender_deinit();
    return 0;
}

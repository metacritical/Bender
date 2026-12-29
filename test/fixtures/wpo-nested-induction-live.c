/* AI-authored linked/interpreter comparison at each scheduler return. */
#include "state.h"
#include "fiber.h"
#include "tvec.h"
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#include <string.h>
#include "native.c"

enum { CAPACITY = 96 };
static unsigned turns;
static BenderFunction *prefix;

static unsigned long hits(void) {
#if NESTED
    return nxls_nested_inducted_;
#else
    return 0;
#endif
}

static BenderSignal resume(BenderFiber *fiber, Bender *result, int budget) {
    bender_vm.quantum = budget != 0;
    bender_vm.quantum_inherit = budget;
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_DIVBYZERO));
    return bender_continue(fiber, bender_wrap_nil(), result);
}

static void replay(BenderFunction *fn, double low, double high, int rounds,
                   double bias, int64_t length, int budget, BenderSignal expected,
                   int expected_hits) {
    int32_t data[2][CAPACITY];
    BenderFiber *fibers[2];
    Bender vec[2];
    unsigned long start = hits();
    unsigned start_turn = turns;
#if SHADOW
    unsigned long shadow_start = nxls_nested_shadows_;
#endif
    bender_vm.quantum = 0;
    for (int side = 0; side < 2; side++) {
        for (int i = 0; i < CAPACITY; i++) data[side][i] = i - CAPACITY / 2;
        if (fn == prefix) data[side][0] = (int32_t)high;
        /* The borrow API exposes float layouts; install the matching S32
         * tag on this fixture's int32_t backing store. */
        vec[side] = bender_tvec_borrow(data[side], length, 0, 0);
        ((BenderTVec *)bender_unwrap_abstract(vec[side]))->kind = TV_S32;
        bender_gcroot(vec[side]);
        Bender args[] = {vec[side], bender_wrap_number(low), bender_wrap_number(high),
                         bender_wrap_integer(rounds), bender_wrap_number(bias)};
        if (fn == prefix) args[1] = bender_wrap_integer(rounds);
        fibers[side] = bender_fiber(fn, 64, fn == prefix ? 2 : 5, args);
        bender_gcroot(bender_wrap_fiber(fibers[side]));
    }
    for (;;) {
        Bender x, y;
        fn->def->native_code = NULL;
        BenderSignal vm = resume(fibers[0], &x, budget);
        int flags = fetestexcept(FE_ALL_EXCEPT);
        int remaining = bender_vm.quantum_remaining;
        if (vm == BENDER_SIGNAL_ERROR) bender_gcroot(x);
        assert(bender_native_register(fn, fn == prefix ? &PREFIX_CODE : &SHIFT_CODE));
        BenderSignal native = resume(fibers[1], &y, budget);
        assert(vm == native && flags == fetestexcept(FE_ALL_EXCEPT));
        assert(remaining == bender_vm.quantum_remaining);
        assert(!memcmp(data[0], data[1], sizeof(data[0])));
        if (vm != BENDER_SIGNAL_INTERRUPT) {
            assert(vm == expected);
            assert(vm == BENDER_SIGNAL_OK ? bender_u64(x) == bender_u64(y) : bender_equals(x, y));
            if (vm == BENDER_SIGNAL_ERROR) bender_gcunroot(x);
            break;
        }
        assert(++turns < 500);
        BenderStackFrame *left = bender_fiber_frame(fibers[0]);
        BenderStackFrame *right = bender_fiber_frame(fibers[1]);
        assert(left->pc == right->pc && left->func == right->func);
        if (turns == start_turn + 1) {
            /* The first budget expires inside the first inner invocation.
             * Each completed body has retired exactly one read and store. */
            assert(hits() - start == (NESTED ? 2u * (unsigned)budget : 0u));
#if SHADOW
            if (fn == prefix) assert(nxls_nested_shadows_ == shadow_start + 1);
#endif
        }
        for (int i = 0; i < fn->def->slotcount; i++) {
            Bender boxed = fibers[0]->data[fibers[0]->frame + i];
            Bender linked = fibers[1]->data[fibers[1]->frame + i];
            if (bender_u64(boxed) == bender_u64(vec[0])) boxed = vec[1];
            assert(bender_u64(boxed) == bender_u64(linked));
        }
        bender_collect();
    }
    if (expected_hits >= 0) assert(hits() - start == (NESTED ? (unsigned long)expected_hits : 0));
    for (int side = 0; side < 2; side++) {
        bender_tvec_unborrow(vec[side]);
        bender_gcunroot(vec[side]);
        bender_gcunroot(bender_wrap_fiber(fibers[side]));
    }
}

int main(int argc, char **argv) {
    assert(argc == 3 && !bender_init());
#ifdef SHIFT_SPEC
    /* Isolate nested induction from speculative outer range checks. */
    SHIFT_SPEC = 0;
#endif
#ifdef PREFIX_SPEC
    PREFIX_SPEC = 0;
#endif
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    assert(!bender_dostring(env, argv[1], "fixture", NULL));
    Bender fn;
    assert(bender_resolve(env, bender_csymbol("nested-shift32!"), &fn));
    BenderFunction *shift = bender_unwrap_function(fn);

    replay(shift, -0.0, 0, 1, 0, 4, 0, BENDER_SIGNAL_OK, 0);
    replay(shift, -0.0, 2, 3, 0, 6, 0, BENDER_SIGNAL_OK, 18);
    replay(shift, 0, 3, 2, 0, 4, 0, BENDER_SIGNAL_ERROR, 6);
    replay(shift, 0, 2.5, 1, 0, 4, 0, BENDER_SIGNAL_OK, 0);
    replay(shift, 0, 2, 1, 0.5, 4, 0, BENDER_SIGNAL_ERROR, 1);
    replay(shift, 0, 1, 1, 0, INT64_C(9007199254740993), 0, BENDER_SIGNAL_OK, 0);
    uint64_t nan_bits = UINT64_C(0x7ff0000000000001);
    double snan;
    memcpy(&snan, &nan_bits, sizeof(snan));
    replay(shift, -0.0, snan, 1, 0, 4, 0, BENDER_SIGNAL_OK, 0);

    replay(shift, -0.0, 75, 2, 0, CAPACITY, 6, BENDER_SIGNAL_OK, -1);
    replay(shift, -0.0, 75, 2, 0, CAPACITY, 7, BENDER_SIGNAL_OK, -1);
    assert(turns && SHIFT_STRIP[2]);
    printf("Nested induction FP flags, successful accesses and frame recovery: %u turns\n", turns);
    assert(!bender_dostring(env, argv[2], "prefix", NULL));
    assert(bender_resolve(env, bender_csymbol("nested-prefix32!"), &fn));
    prefix = bender_unwrap_function(fn);
    unsigned prior = turns;
    replay(prefix, 0, 75, 1, 0, CAPACITY, 6, BENDER_SIGNAL_OK, -1);
    replay(prefix, 0, 75, 1, 0, CAPACITY, 7, BENDER_SIGNAL_OK, -1);
    replay(prefix, 0, 5, 1, 0, 4, 0, BENDER_SIGNAL_ERROR, 0);
    assert(turns > prior);
    printf("Nested prefix generic-body recovery: %u turns\n", turns - prior);
    bender_deinit();
    return 0;
}

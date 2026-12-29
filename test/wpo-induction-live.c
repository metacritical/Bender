/* AI-authored: compare the linked induction strips with the interpreter at
 * every scheduler return, including FP flags and partially executed stores. */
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

static BenderSignal resume(BenderFiber *fiber, Bender *out, int budget) {
    bender_vm.quantum = budget != 0;
    bender_vm.quantum_inherit = budget;
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_DIVBYZERO));
    return bender_continue(fiber, bender_wrap_nil(), out);
}

static void replay(BenderFunction *fn, const BenderNativeCode *code,
                   double low, double high, int64_t length, int budget,
                   BenderSignal expected_signal) {
    int32_t data[2][CAPACITY];
    BenderFiber *fibers[2];
    Bender vec[2];
    bender_vm.quantum = 0;
    for (int arm = 0; arm < 2; arm++) {
        for (int i = 0; i < CAPACITY; i++) data[arm][i] = i - CAPACITY / 2;
        /* The C borrow API accepts floats only; this fixture supplies the
         * matching S32 storage and switches the borrowed vector's kind. */
        vec[arm] = bender_tvec_borrow(data[arm], length, 0, 0);
        ((BenderTVec *)bender_unwrap_abstract(vec[arm]))->kind = TV_S32;
        bender_gcroot(vec[arm]);
        Bender args[] = {vec[arm], bender_wrap_number(low), bender_wrap_number(high)};
        fibers[arm] = bender_fiber(fn, 64, 3, args);
        bender_gcroot(bender_wrap_fiber(fibers[arm]));
    }
    for (;;) {
        Bender x, y;
        fn->def->native_code = NULL;
        BenderSignal vm = resume(fibers[0], &x, budget);
        int flags = fetestexcept(FE_ALL_EXCEPT);
        int remaining = bender_vm.quantum_remaining;
        if (vm == BENDER_SIGNAL_ERROR) bender_gcroot(x);
        assert(bender_native_register(fn, code));
        BenderSignal native = resume(fibers[1], &y, budget);
        assert(vm == native && flags == fetestexcept(FE_ALL_EXCEPT));
        assert(remaining == bender_vm.quantum_remaining);
        assert(!memcmp(data[0], data[1], sizeof(data[0])));
        if (vm != BENDER_SIGNAL_INTERRUPT) {
            assert(vm == expected_signal);
            assert(vm == BENDER_SIGNAL_OK ? bender_u64(x) == bender_u64(y) : bender_equals(x, y));
            if (code == &OVERFLOW_CODE) {
                assert(data[1][0] == INT32_MAX);
                for (int i = 1; i < CAPACITY; ++i) assert(data[1][i] == i - CAPACITY / 2);
            }
            if (vm == BENDER_SIGNAL_ERROR) bender_gcunroot(x);
            break;
        }
        assert(++turns < 200);
        BenderStackFrame *left = bender_fiber_frame(fibers[0]);
        BenderStackFrame *right = bender_fiber_frame(fibers[1]);
        assert(left->pc == right->pc && left->func == right->func);
        for (int i = 0; i < fn->def->slotcount; i++) {
            Bender boxed = fibers[0]->data[fibers[0]->frame + i];
            Bender linked = fibers[1]->data[fibers[1]->frame + i];
            if (bender_u64(boxed) == bender_u64(vec[0])) boxed = vec[1];
            assert(bender_u64(boxed) == bender_u64(linked));
        }
        /* Both parked fibers and both borrowed vectors remain rooted. */
        bender_collect();
    }
    for (int arm = 0; arm < 2; arm++) {
        bender_tvec_unborrow(vec[arm]);
        bender_gcunroot(vec[arm]);
        bender_gcunroot(bender_wrap_fiber(fibers[arm]));
    }
}

static double from_bits(uint64_t bits) {
    double number;
    memcpy(&number, &bits, sizeof(number));
    return number;
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    /* Compare FP status with and without induction in the generic body,
     * independently of the separate speculative integer-range guards. */
#ifdef REVERSE_SPEC
    REVERSE_SPEC = 0;
#endif
#ifdef SHIFT_SPEC
    SHIFT_SPEC = 0;
#endif
#ifdef FILL_SPEC
    FILL_SPEC = 0;
#endif
#ifdef OVERFLOW_SPEC
    OVERFLOW_SPEC = 0;
#endif
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    assert(!bender_dostring(env, argv[1], "fixture", NULL));
    Bender value;
    assert(bender_resolve(env, bender_csymbol("reverse32!"), &value));
    BenderFunction *reverse = bender_unwrap_function(value);
    assert(bender_resolve(env, bender_csymbol("shift32!"), &value));
    BenderFunction *shift = bender_unwrap_function(value);
    assert(bender_resolve(env, bender_csymbol("fill32!"), &value));
    BenderFunction *fill = bender_unwrap_function(value);
    assert(bender_resolve(env, bender_csymbol("fill32-overflow!"), &value));
    BenderFunction *overflow = bender_unwrap_function(value);

    replay(reverse, &REVERSE_CODE, -0.0, 0.0, 4, 0, BENDER_SIGNAL_OK);
    /* Reverse charges three polls/iteration, shift charges two. */
    replay(reverse, &REVERSE_CODE, -0.0, 75, CAPACITY, 6, BENDER_SIGNAL_OK);
    replay(shift, &SHIFT_CODE, -0.0, 80, CAPACITY, 6, BENDER_SIGNAL_OK);
    assert(turns && REVERSE_STRIP[2] && SHIFT_STRIP[2]);
    replay(reverse, &REVERSE_CODE, -0.0, 75, CAPACITY, 7, BENDER_SIGNAL_OK);
    replay(shift, &SHIFT_CODE, -0.0, 80, CAPACITY, 7, BENDER_SIGNAL_OK);
#if FAST
    unsigned long inducted = nxls_inducted_;
#endif
    replay(fill, &FILL_CODE, 0, 4, 4, 0, BENDER_SIGNAL_OK);
#if FAST
    assert(nxls_inducted_ - inducted == 4);
    inducted = nxls_inducted_;
#endif
    unsigned long refused = FILL_STRIP[0];
    replay(fill, &FILL_CODE, 0, 5, 4, 0, BENDER_SIGNAL_ERROR);
    if (FAST) assert(FILL_STRIP[0] > refused);
#if FAST
    assert(nxls_inducted_ == inducted);
#endif
    replay(overflow, &OVERFLOW_CODE, 0, 2, 2, 0, BENDER_SIGNAL_ERROR);
#if FAST
    assert(nxls_inducted_ - inducted == 1);
#endif
    refused = SHIFT_STRIP[0];
    replay(shift, &SHIFT_CODE, 0, 4, 4, 0, BENDER_SIGNAL_ERROR);
    if (FAST) assert(SHIFT_STRIP[0] > refused);
    refused = SHIFT_STRIP[0];
    replay(shift, &SHIFT_CODE, 0, 2.5, 4, 0, BENDER_SIGNAL_OK);
    if (FAST) assert(SHIFT_STRIP[0] > refused);

    replay(reverse, &REVERSE_CODE, 0.25, 0, 4, 0, BENDER_SIGNAL_OK);
    replay(reverse, &REVERSE_CODE, 0, from_bits(UINT64_C(0x7ff0000000000001)), 4, 0, BENDER_SIGNAL_OK);
    refused = REVERSE_STRIP[0];
    replay(reverse, &REVERSE_CODE, 0, 1, INT64_C(9007199254740993), 0, BENDER_SIGNAL_OK);
    if (FAST) assert(REVERSE_STRIP[0] > refused);
    printf("S32 induction FP flags, poll charges and frame recovery: %u turns\n", turns);
    bender_deinit();
    return 0;
}

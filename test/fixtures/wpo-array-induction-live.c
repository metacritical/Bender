/* AI-authored linked/interpreter comparison for update-range! on aliased arrays. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "native.c"

typedef enum {
    RANGE_UNCHECKED,
    RANGE_ACCEPTED,
    RANGE_REFUSED,
    RANGE_REFUSED_NONINTEGRAL,
} RangeExpectation;

typedef struct {
    double low, high;
    int32_t length, stores;
    int budget;
    BenderSignal signal;
    double result;
    int nonnumeric;
    RangeExpectation range;
} UpdateCase;

static unsigned long hits(void) {
#ifdef UPDATE_HITS
    return UPDATE_HITS;
#else
    return 0;
#endif
}

#ifdef UPDATE_RANGE_PROBE
static void check_range_probe(const UpdateCase *test, const unsigned long before[3]) {
    if (test->range == RANGE_UNCHECKED) return;
    unsigned long active = UPDATE_RANGE_PROBE[0] - before[0];
    unsigned long refused = UPDATE_RANGE_PROBE[1] - before[1];
    unsigned long generic = UPDATE_RANGE_PROBE[2] - before[2];
    int expect_active = test->range == RANGE_ACCEPTED;
    int expect_generic = !expect_active;
#ifdef UPDATE_HITS
    /* The inducted generic twin has its own guard on the endpoints, before
     * its activation counter. Fractional and NaN endpoints fail that too. */
    if (test->range == RANGE_REFUSED_NONINTEGRAL) expect_generic = 0;
#endif
    if (!!active != expect_active || !!refused != !expect_active || !!generic != expect_generic)
        fprintf(stderr, "low=%a high=%a active=%lu range-refused=%lu generic-active=%lu\n",
                test->low, test->high, active, refused, generic);
    assert(!!active == expect_active);
    assert(!!refused == !expect_active);
    assert(!!generic == expect_generic);
}
#endif

static BenderSignal resume(BenderFiber *fiber, Bender *result, int budget) {
    bender_vm.quantum = budget != 0;
    bender_vm.quantum_inherit = budget;
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_DIVBYZERO));
    return bender_continue(fiber, bender_wrap_nil(), result);
}

static void check_contents(BenderArray *array, const UpdateCase *test, int32_t stores) {
    int32_t start = stores ? (int32_t)test->low : 0;
    assert(array->count == test->length);
    for (int32_t i = 0; i < array->count; i++) {
        Bender expected = bender_wrap_integer(10 + i + (i >= start && i - start < stores));
        if (test->nonnumeric && i == test->stores) expected = bender_wrap_false();
        assert(bender_u64(array->data[i]) == bender_u64(expected));
    }
}

static unsigned replay(BenderFunction *fn, const uint32_t *call, const UpdateCase *test) {
    BenderArray *arrays[2];
    BenderFiber *fibers[2];
    Bender values[2];
    unsigned turns = 0;
#ifdef UPDATE_RANGE_PROBE
    unsigned long range_start[3];
    memcpy(range_start, UPDATE_RANGE_PROBE, sizeof(range_start));
#endif
    bender_vm.quantum = 0;
    for (int side = 0; side < 2; side++) {
        arrays[side] = bender_array(test->length);
        values[side] = bender_wrap_array(arrays[side]);
        bender_gcroot(values[side]);
        for (int32_t i = 0; i < test->length; i++) {
            Bender initial = bender_wrap_integer(10 + i);
            if (test->nonnumeric && i == test->stores) initial = bender_wrap_false();
            bender_array_push(arrays[side], initial);
        }
        Bender args[] = {values[side], values[side], bender_wrap_number(test->low),
                         bender_wrap_number(test->high)};
        fibers[side] = bender_fiber(fn, 64, 4, args);
        assert(fibers[side]);
        bender_gcroot(bender_wrap_fiber(fibers[side]));
    }

    for (;;) {
        Bender x, y;
        unsigned long before = hits();
#ifdef UPDATE_RANGE_PROBE
        unsigned long range_before[3];
        memcpy(range_before, UPDATE_RANGE_PROBE, sizeof(range_before));
#endif
        fn->def->native_code = NULL;
        BenderSignal vm = resume(fibers[0], &x, test->budget);
        int flags = fetestexcept(FE_ALL_EXCEPT);
        int remaining = bender_vm.quantum_remaining;
        assert(hits() == before);
#ifdef UPDATE_RANGE_PROBE
        assert(!memcmp(range_before, UPDATE_RANGE_PROBE, sizeof(range_before)));
#endif
        if (vm == BENDER_SIGNAL_ERROR) bender_gcroot(x);
        assert(bender_native_register(fn, &UPDATE_CODE));
        BenderSignal linked = resume(fibers[1], &y, test->budget);
        assert(vm == linked);
        int linked_flags = fetestexcept(FE_ALL_EXCEPT);
        if (flags != linked_flags)
            fprintf(stderr, "low=%a high=%a turn=%u vm_flags=%x linked_flags=%x\n",
                    test->low, test->high, turns, flags, linked_flags);
        assert((flags & FE_DIVBYZERO) && flags == linked_flags);
        assert(remaining == bender_vm.quantum_remaining);
        assert(arrays[0]->count == arrays[1]->count);
        for (int32_t i = 0; i < arrays[0]->count; i++)
            assert(bender_u64(arrays[0]->data[i]) == bender_u64(arrays[1]->data[i]));

        if (vm != BENDER_SIGNAL_INTERRUPT) {
            assert(vm == test->signal);
            if (vm == BENDER_SIGNAL_OK) {
                assert(bender_u64(x) == bender_u64(y));
                assert(bender_u64(x) == bender_u64(bender_wrap_number(test->result)));
            } else {
                assert(bender_equals(x, y));
                bender_gcunroot(x);
            }
            check_contents(arrays[0], test, test->stores);
            break;
        }

        assert(test->budget && ++turns < 500);
        assert(bender_checktype(x, BENDER_NIL) && bender_checktype(y, BENDER_NIL));
        BenderStackFrame *left = bender_fiber_frame(fibers[0]);
        BenderStackFrame *right = bender_fiber_frame(fibers[1]);
        assert(left->func == fn && right->func == fn && left->pc == right->pc);
        int at_call = left->pc == call;
        assert(at_call || ((*left->pc & 255u) == JOP_JUMP && (int32_t)*left->pc < 0));
        assert(fibers[0]->frame == fibers[1]->frame);
        assert(fibers[0]->stackstart == fibers[1]->stackstart);
        assert(fibers[0]->stacktop == fibers[0]->stackstart);
        assert(fibers[1]->stacktop == fibers[1]->stackstart);

        /* The call encodes the cursor slot. At both polls the two receivers,
         * high and the cursor are live; the call and its latch do not push. */
        unsigned index_slot = *call >> 24;
        unsigned live[] = {0, 1, 3, index_slot};
        Bender *vm_slots = fibers[0]->data + fibers[0]->frame;
        Bender *linked_slots = fibers[1]->data + fibers[1]->frame;
        for (unsigned i = 0; i < sizeof(live) / sizeof(*live); i++) {
            unsigned slot = live[i];
            Bender expected = i < 2 ? values[1] : vm_slots[slot];
            assert(i >= 2 || bender_u64(vm_slots[slot]) == bender_u64(values[0]));
            assert(bender_u64(expected) == bender_u64(linked_slots[slot]));
        }
        assert(bender_checkint(vm_slots[index_slot]));
        int32_t stores = bender_unwrap_integer(vm_slots[index_slot]) - (int32_t)test->low;
        assert(stores >= 0 && stores <= test->stores);
        if (turns == 1) {
            /* The read and the latch poll once each. An even budget stops
             * at the latch after the store; an odd budget stops at the read. */
            assert(at_call == (test->budget % 2));
            assert(stores == test->budget / 2);
#ifdef UPDATE_HITS
            if (test->signal == BENDER_SIGNAL_OK) assert(hits() > before);
#endif
        }
        check_contents(arrays[0], test, stores);
        bender_collect();
    }

    assert((turns != 0) == (test->budget != 0));
#ifdef UPDATE_RANGE_PROBE
    check_range_probe(test, range_start);
#endif
    for (int side = 0; side < 2; side++) {
        bender_gcunroot(bender_wrap_fiber(fibers[side]));
        bender_gcunroot(values[side]);
    }
    return turns;
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    assert(!bender_dostring(env, argv[1], "fixture", NULL));
    Bender fn;
    assert(bender_resolve(env, bender_csymbol("update-range!"), &fn));
    BenderFunction *update = bender_unwrap_function(fn);
    const uint32_t *call = NULL;
    for (int32_t i = 0; i < update->def->bytecode_length; i++) {
        const uint32_t *pc = update->def->bytecode + i;
        if ((*pc & 255u) != JOP_CALL_1) continue;
        assert(!call);
        call = pc;
    }
    assert(call);

    uint64_t nan_bits = UINT64_C(0x7ff0000000000001);
    double snan;
    memcpy(&snan, &nan_bits, sizeof(snan));
    const UpdateCase cases[] = {
        {.high = 5, .length = 5, .stores = 5, .signal = BENDER_SIGNAL_OK, .result = 5,
         .range = RANGE_ACCEPTED},
        {.low = -0.0, .high = 5, .length = 5, .stores = 5, .signal = BENDER_SIGNAL_OK, .result = 5,
         .range = RANGE_REFUSED},
        {.low = -0.0, .length = 5, .signal = BENDER_SIGNAL_OK, .result = -0.0,
         .range = RANGE_REFUSED},
        {.low = -0.0, .high = snan, .length = 5, .signal = BENDER_SIGNAL_OK, .result = -0.0},
        {.high = snan, .length = 5, .signal = BENDER_SIGNAL_OK, .range = RANGE_REFUSED_NONINTEGRAL},
        {.low = NAN, .high = 5, .length = 5, .signal = BENDER_SIGNAL_OK, .result = NAN,
         .range = RANGE_REFUSED_NONINTEGRAL},
        {.high = 2.5, .length = 5, .stores = 3, .signal = BENDER_SIGNAL_OK, .result = 3,
         .range = RANGE_REFUSED_NONINTEGRAL},
        {.low = 0.5, .high = 5, .length = 5, .signal = BENDER_SIGNAL_ERROR,
         .range = RANGE_REFUSED_NONINTEGRAL},
        /* Park at the first out-of-bounds read with all earlier stores visible. */
        {.high = 4, .length = 3, .stores = 3, .budget = 7, .signal = BENDER_SIGNAL_ERROR},
        /* An in-range nonnumber forces recovery from the linked strip. */
        {.high = 5, .length = 5, .stores = 3, .signal = BENDER_SIGNAL_ERROR, .nonnumeric = 1},
        {.low = -0.0, .high = 75, .length = 96, .stores = 75, .budget = 6,
         .signal = BENDER_SIGNAL_OK, .result = 75},
        {.high = 75, .length = 96, .stores = 75, .budget = 7, .signal = BENDER_SIGNAL_OK, .result = 75}
    };
    unsigned turns = 0;
    for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); i++)
        turns += replay(update, call, &cases[i]);
#ifdef UPDATE_HITS
    assert(hits() > 0);
#endif
    printf("Array induction frame recovery: %u turns, %lu inducted accesses\n", turns, hits());
    bender_deinit();
    return 0;
}

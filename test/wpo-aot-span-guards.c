/* AI-authored linked probe of update's second arithmetic span. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <bender-native-inline.h>

enum { SPAN_START = 8, SPAN_END = 13, EXIT_PC = 14, SLOT_COUNT = 11 };
static Bender entry_slots[SLOT_COUNT];
static int next_label, span_event, restores;

static int observe_restore(const fenv_t *saved) {
    ++restores;
    /* The first multiply rounded before the later division refused. */
    assert(fetestexcept(FE_ALL_EXCEPT) == (FE_INVALID | FE_INEXACT));
    return fesetenv(saved);
}

static void observe_site(BenderFuncDef *def, int32_t pc, int event) {
    if (event == BENDER_WORK_LABEL && pc >= SPAN_START && pc < SPAN_END) {
        assert(pc == next_label);
        ++next_label;
    }
    if (event == BENDER_WORK_SPAN_HIT || event == BENDER_WORK_SPAN_MISS) {
        assert(span_event == -1 && pc == SPAN_START && next_label == SPAN_START + 1);
        span_event = event;
        if (event == BENDER_WORK_SPAN_MISS) {
            /* Observe the transaction before the boxed instruction at pc 8. */
            BenderFiber *fiber = bender_vm.fiber;
            assert(!memcmp(fiber->data + fiber->frame, entry_slots, sizeof entry_slots));
            assert(fetestexcept(FE_ALL_EXCEPT) == FE_INVALID);
        }
    }
    bender_native_work_event(def, pc, event);
}

#define BENDER_NATIVE_LOOP_STRIPS 0
#define fesetenv observe_restore
#define bender_native_work_event observe_site
#include "native.c"
#undef bender_native_work_event
#undef fesetenv

static int run_span(BenderFiber *fiber, BenderFuncDef *def, int event, int late_refusal) {
    next_label = SPAN_START;
    span_event = -1;
    restores = 0;
    memcpy(fiber->data + fiber->frame, entry_slots, sizeof entry_slots);
    uint32_t *pc = def->bytecode + SPAN_START;
    bender_fiber_frame(fiber)->pc = pc;
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_INVALID));
    assert(CODE.execute(fiber, def, &pc) == BENDER_NATIVE_VM);
    int flags = fetestexcept(FE_ALL_EXCEPT);
    assert(pc == def->bytecode + EXIT_PC && bender_vm.quantum_remaining == 51);
    assert(span_event == event && restores == late_refusal);
    assert(next_label == (event == BENDER_WORK_SPAN_MISS ? SPAN_END : SPAN_START + 1));
    return flags;
}

int main(void) {
    assert(!bender_init());
    assert(CODE.length == EXIT_PC + 1 && CODE.slotcount == SLOT_COUNT && CODE.arity == 5);
    uint32_t words[EXIT_PC + 1];
    memcpy(words, CODE.words, sizeof words);
    BenderFuncDef def = {0};
    def.native_code = &CODE;
    def.bytecode = words;
    def.flags = CODE.flags;
    def.arity = def.min_arity = def.max_arity = CODE.arity;
    def.bytecode_length = CODE.length;
    def.slotcount = CODE.slotcount;
    BenderFunction fn = {0};
    fn.def = &def;
    Bender stack[BENDER_FRAME_SIZE + SLOT_COUNT + 1] = {0};
    Bender *slots = stack + BENDER_FRAME_SIZE;
    BenderFiber fiber = {0};
    fiber.data = stack;
    fiber.frame = BENDER_FRAME_SIZE;
    fiber.stackstart = fiber.stacktop = fiber.frame + SLOT_COUNT;
    fiber.maxstack = fiber.capacity = BENDER_FRAME_SIZE + SLOT_COUNT + 1;
    bender_fiber_frame(&fiber)->func = &fn;
    bender_vm.fiber = &fiber;
    bender_vm.quantum = 0;
    bender_vm.quantum_remaining = 51;

    for (int i = 0; i < SLOT_COUNT; ++i) entry_slots[i] = bender_wrap_nil();
    entry_slots[0] = bender_wrap_number(5);
    entry_slots[1] = bender_wrap_number(0.125);
    entry_slots[2] = bender_wrap_number(0x1.0000000000001p0);
    entry_slots[3] = bender_wrap_number(3);
    entry_slots[5] = bender_wrap_number(0x1.0000000000001p0);
    entry_slots[6] = bender_wrap_number(4);

    int flags = run_span(&fiber, &def, BENDER_WORK_SPAN_HIT, 0);
    assert(flags == (FE_INVALID | FE_INEXACT));
    Bender result[SLOT_COUNT];
    memcpy(result, slots, sizeof result);
    bender_native_force_deopt = 1;
    assert(run_span(&fiber, &def, BENDER_WORK_SPAN_MISS, 0) == flags);
    assert(!memcmp(result, slots, sizeof result));
    bender_native_force_deopt = 0;

    BenderNativeCode clone = CODE;
    def.native_code = &clone;
    assert(run_span(&fiber, &def, BENDER_WORK_SPAN_MISS, 0) == flags);
    assert(!memcmp(result, slots, sizeof result));
    def.native_code = &CODE;
    /* Enter the saved executor directly to exercise its own word guard. */
    for (int pc = SPAN_START; pc < SPAN_END; ++pc) {
        words[pc] ^= UINT32_C(0x100);
        assert(run_span(&fiber, &def, BENDER_WORK_SPAN_MISS, 0) == flags);
        assert(!memcmp(result, slots, sizeof result));
        words[pc] = CODE.words[pc];
    }

    entry_slots[3] = bender_wrap_number(0.0);
    flags = run_span(&fiber, &def, BENDER_WORK_SPAN_MISS, 1);
    assert(flags == (FE_INVALID | FE_INEXACT | FE_DIVBYZERO));
    assert(bender_unwrap_number(slots[5]) == INFINITY);
    assert(bender_unwrap_number(slots[6]) == 5);
    assert(bender_unwrap_number(slots[8]) == 0x1.0000000000002p0);
    assert(bender_unwrap_number(slots[9]) == 0.5);
    assert(bender_unwrap_number(slots[10]) == 0x1.0000000000004p-1);
    memcpy(result, slots, sizeof result);
    bender_native_force_deopt = 1;
    assert(run_span(&fiber, &def, BENDER_WORK_SPAN_MISS, 0) == flags);
    assert(!memcmp(result, slots, sizeof result));
    bender_native_force_deopt = 0;

    bender_vm.fiber = NULL;
    bender_deinit();
    puts("AOT span: exact descriptor and words, FP rollback, original PC and slot replay passed");
    return 0;
}

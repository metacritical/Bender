/* AI-authored differential against the VM running the fixture's bytecode. */
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#include <string.h>
#include <bender.h>

/* Capture the events emitted by the generated body regardless of the linked
 * runtime's telemetry settings. The hook never observes arithmetic values. */
static void __attribute__((unused)) record_helper_event(BenderFuncDef *def, int32_t pc, int event);
#define bender_native_work_event record_helper_event
#include "wpo-helper-fp-generated.h"
#undef bender_native_work_event

enum {
    WORDS = sizeof(helper_words) / sizeof(*helper_words),
    RET_PC = 1, DIV_PC = 2, MUL_PC = 4
};
static BenderFuncDef *helper_def;
static unsigned helper_ops[WORDS], helper_returns[WORDS];

static void record_helper_event(BenderFuncDef *def, int32_t pc, int event) {
    assert(def == helper_def && pc >= 0 && pc < WORDS);
    if (event == BENDER_WORK_HELPER_OP) {
        ++helper_ops[pc];
    } else {
        assert(event == BENDER_WORK_HELPER_RETURN);
        ++helper_returns[pc];
    }
}

static void check_events(int ran, int returned) {
    for (int pc = 0; pc < WORDS; ++pc) {
        assert(helper_ops[pc] == (TEST_HELPER_SITES && ran && pc >= DIV_PC && pc <= MUL_PC));
        assert(helper_returns[pc] == (TEST_HELPER_SITES && returned && pc == RET_PC));
    }
    memset(helper_ops, 0, sizeof helper_ops);
    memset(helper_returns, 0, sizeof helper_returns);
}

static void reset_flags(void) {
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_INEXACT));
}

static Bender vm_run(BenderFunction *fn, const Bender *args) {
    Bender result;
    assert(bender_pcall(fn, HELPER_ARITY, args, &result, NULL) == BENDER_SIGNAL_OK);
    return result;
}

static void check_success(BenderFunction *fn, const Bender *args, int ran, Bender expected) {
    reset_flags();
    Bender vm = vm_run(fn, args);
    int vm_flags = fetestexcept(FE_ALL_EXCEPT);
    assert(bender_u64(vm) == bender_u64(expected));
    assert(vm_flags == (FE_INEXACT | (ran ? FE_DIVBYZERO : 0)));

    BenderNativeHelperGate gate = {0};
    int64_t polls = 1;
    Bender result = bender_wrap_nil();
    reset_flags();
    assert(checked_helper(fn, args, &result, &polls, 2, &gate));
    assert(fetestexcept(FE_ALL_EXCEPT) == vm_flags);
    assert(bender_u64(result) == bender_u64(vm));
    assert(polls == 1 + ran);
    check_events(ran, ran);
}

static void check_late_deopt(BenderFunction *fn, const Bender *args) {
    BenderNativeHelperGate gate = {0};
    int64_t polls = 1;
    Bender result = bender_wrap_nil();
    reset_flags();
    assert(!checked_helper(fn, args, &result, &polls, 1, &gate));
    /* The dead division ran, but the backedge could not spend its poll. */
    assert(fetestexcept(FE_ALL_EXCEPT) == (FE_INEXACT | FE_DIVBYZERO));
    assert(bender_checktype(result, BENDER_NIL) && polls == 1);
    check_events(1, 0);

    Bender replay = vm_run(fn, args);
    int replay_flags = fetestexcept(FE_ALL_EXCEPT);
    reset_flags();
    Bender vm = vm_run(fn, args);
    assert(fetestexcept(FE_ALL_EXCEPT) == replay_flags);
    assert(bender_u64(replay) == bender_u64(vm));
}

int main(void) {
    assert(!bender_init());
    helper_def = bender_funcdef_alloc();
    helper_def->arity = helper_def->min_arity = helper_def->max_arity = HELPER_ARITY;
    helper_def->slotcount = HELPER_SLOTS;
    helper_def->bytecode_length = WORDS;
    helper_def->bytecode = bender_malloc(sizeof helper_words);
    memcpy(helper_def->bytecode, helper_words, sizeof helper_words);
    assert(!bender_verify(helper_def));
    BenderFunction *fn = bender_thunk(helper_def);
    bender_gcroot(bender_wrap_function(fn));

    Bender args[] = {bender_wrap_number(1), bender_wrap_number(0),
                     bender_wrap_number(-0.0), bender_wrap_number(-0.0),
                     bender_wrap_number(2), bender_wrap_true()};
    check_success(fn, args, 1, bender_wrap_number(-0.0));
    check_late_deopt(fn, args);

    /* Both ADD and MUL see distinct quiet NaNs. Reversing either operation's
     * source order changes the result payload; swap the inputs and repeat. */
    Bender q1 = bender_nanbox_from_bits(UINT64_C(0x7ff8000000000011));
    Bender q2 = bender_nanbox_from_bits(UINT64_C(0xfff8000000000022));
    args[2] = q1;
    args[3] = args[4] = q2;
    check_success(fn, args, 1, q1);
    args[2] = q2;
    args[3] = args[4] = q1;
    check_success(fn, args, 1, q2);

    args[5] = bender_wrap_false();
    check_success(fn, args, 0, args[0]);
    bender_deinit();
    puts("WPO helper FP: VM bits, sticky flags, deopt and per-PC events passed");
    return 0;
}

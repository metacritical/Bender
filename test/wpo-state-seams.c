/* AI-authored original-PC and frame-materialization check for generated C.
 * Built by test/wpo-state.sh with the real wpo-state-step executor. */
#include "fiber.h"
#include "gc.h"
#include <assert.h>
#include <stdio.h>

static int wpo_state_test_pc;
#define BENDER_WPO_STATE_TEST 1
#define BENDER_NATIVE_TELEMETRY 1
#define BENDER_NATIVE_RETIRE_CENSUS 1
#include WPO_STATE_NATIVE_C

#define WPOS_JOIN_(left, right) left ## right
#define WPOS_JOIN(left, right) WPOS_JOIN_(left, right)
#define STATE_CODE WPOS_JOIN(WPO_STATE_EXECUTOR, _code)
#define STATE_RETIRED WPOS_JOIN(WPO_STATE_EXECUTOR, _retired)
#define STATE_COMMITS WPOS_JOIN(WPO_STATE_EXECUTOR, _commits)

static BenderFunction *make_step(BenderTable *env) {
    const char *source =
        "(do (defn factory [initial &opt live]"
        "      (var state initial)"
        "      (defn wpo-state-step [amount observer]"
        "        (set state (+ state 2))"
        "        (set state (+ state amount))"
        "        (observer state))"
        "      wpo-state-step)"
        "    (factory 10))";
    Bender value;
    assert(!bender_dostring(env, source, "state-seam-fixture", &value));
    assert(bender_checktype(value, BENDER_FUNCTION));
    bender_gcroot(value);
    return bender_unwrap_function(value);
}

static Bender passthrough(int32_t argc, Bender *argv) {
    assert(argc == 1);
    return argv[0];
}

static void check_admission(BenderFuncDef *d) {
    assert(bender_native_matches(d, &STATE_CODE));
    BenderNativeCode candidate = STATE_CODE;
    candidate.frame_contract = BENDER_NATIVE_DEFER_PC;
    assert(!bender_native_matches(d, &candidate));
    candidate.frame_contract = BENDER_NATIVE_CAPTURE_READ;
    assert(!bender_native_matches(d, &candidate)); /* contains SET_UPVALUE */
    candidate.frame_contract |= BENDER_NATIVE_LIGHT_FRAME;
    assert(!bender_native_matches(d, &candidate));
    candidate = STATE_CODE;
    uint64_t mask = 3;
    candidate.region_mask = &mask;
    assert(!bender_native_matches(d, &candidate));
    int32_t mapping = d->environments[0];
    assert(mapping == -1);
    d->environments[0] = 0;
    assert(!bender_native_matches(d, &STATE_CODE));
    d->environments[0] = mapping;
    /* A live breakpoint is a refusal even if the supplied words also have it. */
    candidate = STATE_CODE;
    candidate.words = d->bytecode;
    d->bytecode[8] |= 0x80;
    assert(!bender_native_matches(d, &candidate));
    d->bytecode[8] &= ~0x80u;
}

static void check_seams(BenderFunction *step) {
    BenderFuncDef *d = step->def;
    BenderFuncEnv *env = step->envs[0];
    assert(d->bytecode_length == 9 && d->slotcount == 5 && env->offset == 0);
    unsigned capture = d->bytecode[0] >> 24;
    Bender *cell = env->as.values + capture;
    Bender args[] = {bender_wrap_integer(3), bender_wrap_cfunction(passthrough)};
    for (int k = 0; k <= 7; ++k) {
        *cell = bender_wrap_integer(10);
        BenderFiber *fiber = bender_fiber(step, 64, 2, args);
        bender_gcroot(bender_wrap_fiber(fiber));
        Bender *slots = fiber->data + fiber->frame;
        for (int i = 2; i < 5; ++i) slots[i] = bender_wrap_integer(90 + i);
        uint64_t retired_before[9];
        memcpy(retired_before, STATE_RETIRED, sizeof retired_before);
        uint64_t commits_before = STATE_COMMITS;
        uint32_t *pc = d->bytecode;
        wpo_state_test_pc = k;
        assert(WPO_STATE_EXECUTOR(fiber, d, &pc) == BENDER_NATIVE_VM);
        assert(pc == d->bytecode + k && bender_fiber_frame(fiber)->pc == d->bytecode);
        for (int i = 0; i < 9; ++i) assert(STATE_RETIRED[i] - retired_before[i] == (uint64_t)(i < k));
        assert(STATE_COMMITS - commits_before == (uint64_t)((k >= 3) + (k >= 6)));
        assert(bender_unwrap_number(*cell) == (k >= 6 ? 15 : k >= 3 ? 12 : 10));
        assert(bender_equals(slots[0], args[0]) && bender_equals(slots[1], args[1]));
        assert(bender_unwrap_number(slots[2]) == (k >= 5 ? 15 : k >= 1 ? 10 : 92));
        assert(bender_unwrap_number(slots[3]) == (k >= 2 ? 12 : 93));
        assert(bender_unwrap_number(slots[4]) == (k >= 7 ? 15 : k >= 4 ? 12 : 94));

        bender_fiber_frame(fiber)->pc = pc;
        fiber->flags |= BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP;
        Bender result;
        assert(bender_continue(fiber, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
        assert(bender_unwrap_number(result) == 15 && bender_unwrap_number(*cell) == 15);
        bender_gcunroot(bender_wrap_fiber(fiber));
    }

    /* Unsupported environments are refused before reading/writing any slot. */
    BenderFiber *fiber = bender_fiber(step, 64, 2, args);
    bender_gcroot(bender_wrap_fiber(fiber));
    Bender *slots = fiber->data + fiber->frame;
    Bender saved[5];
    memcpy(saved, slots, sizeof saved);
    Bender *values = env->as.values;
    uint64_t commits_before = STATE_COMMITS;
    wpo_state_test_pc = -1;
    uint32_t *pc = d->bytecode + 3;
    assert(WPO_STATE_EXECUTOR(fiber, d, &pc) == BENDER_NATIVE_VM && pc == d->bytecode + 3);
    pc = d->bytecode;
    env->offset = -1;
    assert(WPO_STATE_EXECUTOR(fiber, d, &pc) == BENDER_NATIVE_VM && pc == d->bytecode);
    assert(env->offset == -1);
    env->offset = 0;
    env->as.values = slots;
    assert(WPO_STATE_EXECUTOR(fiber, d, &pc) == BENDER_NATIVE_VM && pc == d->bytecode);
    env->as.values = values;
    assert(STATE_COMMITS == commits_before && !memcmp(slots, saved, sizeof saved));
    assert(bender_unwrap_number(*cell) == 15);
    bender_gcunroot(bender_wrap_fiber(fiber));
}

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    BenderFunction *step = make_step(env);
    check_admission(step->def);
    check_seams(step);
    bender_deinit();
    puts("PASS captured-state admission and eight exact resume PCs");
    return 0;
}

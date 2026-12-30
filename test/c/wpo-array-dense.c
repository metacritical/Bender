/* Observe dense transaction refusal at the original CALL before VM replay.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
#if defined(__linux__)
#define _GNU_SOURCE
#endif
#include <bender.h>
#include <bender-native-inline.h>
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static int restored_flags;
static int poll_checks;
static int last_poll_request;
static int last_poll_granted;

static int observe_restore(const fenv_t *saved) {
    restored_flags = fetestexcept(FE_ALL_EXCEPT);
    return fesetenv(saved);
}

static int observe_poll_room(BenderNativePollCache *cache, int32_t count) {
    ++poll_checks;
    last_poll_request = count;
    last_poll_granted = bender_native_poll_room_cached(cache, count);
    return last_poll_granted;
}

#define BENDER_WPO_UNBOXED_PROBE
#define fesetenv observe_restore
#define bender_native_poll_room_cached observe_poll_room
#include "native.c"
#undef bender_native_poll_room_cached
#undef fesetenv

enum { ARRAY_COUNT = 3, CELL_COUNT = 2, ARG_COUNT = 4, INITIAL_FLAGS = FE_DIVBYZERO };
enum { POLLS_AT_LIMIT = 1 + 3 * 128 };

typedef struct {
    const char *name;
    int latches;
    int budget;
    int final_poll;
    int commit;
    double last_sqrt;
} Case;

static void use_thread_stack(BenderFiber *fiber) {
    void *base;
    size_t size;
#if defined(__APPLE__)
    size = pthread_get_stacksize_np(pthread_self());
    base = (char *)pthread_get_stackaddr_np(pthread_self()) - size;
#else
    pthread_attr_t attr;
    assert(!pthread_getattr_np(pthread_self(), &attr));
    assert(!pthread_attr_getstack(&attr, &base, &size));
    assert(!pthread_attr_destroy(&attr));
#endif
    fiber->native_stack_base = fiber->native_stack = base;
    fiber->native_stack_size = size;
}

static void check_arrays(BenderArray *const arrays[], const Bender expected[][CELL_COUNT]) {
    for (int i = 0; i < ARRAY_COUNT; ++i) {
        assert(arrays[i]->count == CELL_COUNT);
        for (int j = 0; j < CELL_COUNT; ++j)
            assert(bender_u64(arrays[i]->data[j]) == bender_u64(expected[i][j]));
    }
}

static void check_call(BenderFunction *caller, BenderFunction *leaf, const Case *test) {
    fprintf(stderr, "%s\n", test->name);
    BenderFuncDef *def = caller->def;
    BenderFuncDef *leaf_def = leaf->def;
    const BenderNativeCode *caller_code = def->native_code, *leaf_code = leaf_def->native_code;
    assert(caller_code && leaf_code && def->arity == ARG_COUNT && leaf_def->arity == ARG_COUNT);
    assert(def->bytecode_length >= 2);
    uint32_t *const call_pc = def->bytecode + def->bytecode_length - 2;
    const uint32_t word = *call_pc;
    const unsigned dst = (word >> 8) & 0xff, target = (word >> 16) & 0xff;
    assert((word & 0xff) == JOP_CALL && call_pc[1] == (JOP_RETURN | (dst << 8)));
    assert(dst != target && dst < (unsigned)def->slotcount && target < (unsigned)def->slotcount);

    const Bender initial[ARRAY_COUNT][CELL_COUNT] = {
        {bender_wrap_number(1), bender_wrap_number(1)},
        {bender_wrap_number(-0.0), bender_wrap_number(-0.0)},
        {bender_wrap_number(2), bender_wrap_number(2)},
    };
    const Bender final[ARRAY_COUNT][CELL_COUNT] = {
        {initial[0][0], bender_wrap_number(1 + 2 * test->latches)},
        {initial[1][0], bender_wrap_number(test->last_sqrt)},
        {initial[2][0], initial[2][1]},
    };
    BenderArray *arrays[ARRAY_COUNT];
    Bender *data[ARRAY_COUNT];
    int32_t capacities[ARRAY_COUNT];
    Bender args[ARG_COUNT];
    for (int i = 0; i < ARRAY_COUNT; ++i) {
        arrays[i] = bender_array_n(initial[i], CELL_COUNT);
        data[i] = arrays[i]->data;
        capacities[i] = arrays[i]->capacity;
        args[i] = bender_wrap_array(arrays[i]);
        bender_gcroot(args[i]);
    }
    args[3] = bender_wrap_integer(test->latches);

    /* Materialize the live caller slots and the differently ordered CALL arguments. */
    const Bender caller_args[] = {args[3], args[2], args[1], args[0]};
    BenderFiber *fiber = bender_fiber(caller, 128, ARG_COUNT, caller_args);
    assert(fiber && !fiber->shared_stack && !fiber->native_stack_base);
    assert(fiber->capacity - fiber->stackstart >= leaf_def->slotcount + 2 * BENDER_FRAME_SIZE + 1);
    const Bender root = bender_wrap_fiber(fiber);
    bender_gcroot(root);
    const int frame_index = fiber->frame, start = fiber->stackstart, capacity = fiber->capacity;
    BenderStackFrame *const frame = bender_fiber_frame(fiber);
    Bender *const slots = fiber->data + frame_index;
    slots[dst] = bender_wrap_integer(-113);
    slots[target] = bender_wrap_function(leaf);
    memcpy(fiber->data + start, args, sizeof args);
    fiber->stacktop += ARG_COUNT;
    frame->pc = call_pc;
    BenderStackFrame expected_frame;
    memcpy(&expected_frame, frame, sizeof expected_frame);
    Bender expected_slots[def->slotcount];
    memcpy(expected_slots, slots, sizeof expected_slots);
    if (test->commit) expected_slots[dst] = args[1];

    use_thread_stack(fiber);
    assert(!bender_vm.fiber);
    bender_vm.fiber = fiber;
    assert(bender_native_branch_room(fiber));
    const int32_t quantum = bender_vm.quantum, remaining = bender_vm.quantum_remaining;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = test->budget;
    const uint64_t length_hits = nx_wpo_length_hits, write_hits = nx_wpo_write_hits;
    fenv_t saved;
    assert(!fegetenv(&saved) && !fesetenv(FE_DFL_ENV) && !feraiseexcept(INITIAL_FLAGS));
    assert(fetestexcept(FE_ALL_EXCEPT) == INITIAL_FLAGS);
    restored_flags = poll_checks = last_poll_request = last_poll_granted = 0;
    uint32_t *pc = call_pc;
    assert(caller_code->execute(fiber, def, &pc) == BENDER_NATIVE_VM);

    /* Observe whether the real final reservation ran and whether speculative
     * sqrt raised inexact before rollback. Replay could hide either defect. */
    assert(poll_checks == 1 + test->final_poll);
    assert(last_poll_request == (test->final_poll ? POLLS_AT_LIMIT : 1));
    assert(last_poll_granted == (!test->final_poll || test->commit));
    assert(restored_flags == (test->commit ? 0 : (INITIAL_FLAGS | FE_INEXACT)));
    assert(fetestexcept(FE_ALL_EXCEPT) == (INITIAL_FLAGS | (test->commit ? FE_INEXACT : 0)));
    assert(fegetround() == FE_TONEAREST);
    assert(bender_vm.fiber == fiber && bender_vm.quantum == 1);
    assert(bender_vm.quantum_remaining == test->budget - (test->commit ? POLLS_AT_LIMIT : 0));
    assert(nx_wpo_length_hits == length_hits + test->commit);
    assert(nx_wpo_write_hits == write_hits + test->commit);
    assert(pc == call_pc + test->commit && bender_fiber_frame(fiber) == frame);
    assert(fiber->frame == frame_index && fiber->data + frame_index == slots);
    assert(!memcmp(frame, &expected_frame, sizeof expected_frame));
    assert(fiber->capacity == capacity && fiber->stackstart == start);
    assert(fiber->stacktop == start + (test->commit ? 0 : ARG_COUNT));
    assert(!memcmp(slots, expected_slots, sizeof expected_slots));
    assert(!memcmp(fiber->data + start, args, sizeof args));
    for (int i = 0; i < ARRAY_COUNT; ++i) {
        assert(arrays[i]->data == data[i] && arrays[i]->capacity == capacities[i]);
    }
    check_arrays(arrays, test->commit ? final : initial);

    bender_vm.quantum = quantum;
    bender_vm.quantum_remaining = remaining;
    bender_vm.fiber = NULL;
    fiber->native_stack_base = fiber->native_stack = NULL;
    fiber->native_stack_size = 0;
    frame->pc = pc;
    def->native_code = leaf_def->native_code = NULL;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_u64(out) == bender_u64(args[1]));
    assert(fetestexcept(FE_ALL_EXCEPT) == (INITIAL_FLAGS | FE_INEXACT));
    assert(fegetround() == FE_TONEAREST);
    check_arrays(arrays, final);
    def->native_code = caller_code;
    leaf_def->native_code = leaf_code;
    assert(!fesetenv(&saved));
    for (int i = 0; i < ARRAY_COUNT; ++i) bender_gcunroot(args[i]);
    bender_gcunroot(root);
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender functions;
    assert(!bender_dostring(env, argv[1], "wpo-array-dense", &functions));
    bender_gcroot(functions);
    assert(bender_checktype(functions, BENDER_TUPLE));
    const BenderTuple defs = bender_unwrap_tuple(functions);
    assert(bender_tuple_length(defs) == 2);
    BenderFunction *caller = bender_unwrap_function(defs[0]);
    BenderFunction *leaf = bender_unwrap_function(defs[1]);
    assert(bender_native_register(caller, &DENSE_CALLER_CODE));
    assert(bender_native_register(leaf, &DENSE_LEAF_CODE));

    /* One entry poll plus three per iteration: array call, sqrt call and
     * backedge. The last sqrt inputs are 257 and 259. */
    const Case cases[] = {
        {.name = "128 latches fit and commit", .latches = 128, .budget = POLLS_AT_LIMIT + 1,
         .final_poll = 1, .commit = 1, .last_sqrt = 0x1.007fe00ff6070p+4},
        {.name = "final poll refuses after both staged writes and inexact sqrt", .latches = 128,
         .budget = POLLS_AT_LIMIT, .final_poll = 1, .last_sqrt = 0x1.007fe00ff6070p+4},
        {.name = "129 latches refuse with small arrays and ample budget", .latches = 129,
         .budget = 512, .last_sqrt = 0x1.017ee1acdc963p+4},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        check_call(caller, leaf, &cases[i]);
    bender_deinit();
    puts("WPO dense arrays: final-poll and latch refusals preserved CALL state and matched VM replay");
    return 0;
}

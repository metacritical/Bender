/* AI-authored direct recovery differential for generated checked array writes. */
#if defined(__linux__)
#define _GNU_SOURCE
#endif
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "native.c"

typedef enum {
    DISJOINT,
    SAME_OBJECT,
    OVERLAPPING_DATA
} ArrayRelation;

typedef struct {
    const char *name;
    double input[2];
    double final[2];
    double delta;
    int budget;
    int debit;
    int replay_flags;
    ArrayRelation relation;
} Case;

/* Each accepted call consumes one entry poll, two backedges, and three
 * callable array reads (two input elements and a read of the first store). */
enum { CALL_POLLS = 6, ARG_COUNT = 3 };

static BenderFunction *register_function(Bender value, const BenderNativeCode *code) {
    assert(bender_checktype(value, BENDER_FUNCTION));
    BenderFunction *fun = bender_unwrap_function(value);
    assert(bender_native_register(fun, code));
    return fun;
}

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

static BenderArray *make_array(const double values[2]) {
    BenderArray *array = bender_array(8);
    for (int i = 0; i < 2; ++i)
        bender_array_push(array, bender_wrap_number(values[i]));
    return array;
}

static void check_array(const BenderArray *array, const double values[2]) {
    assert(array->count == 2);
    for (int i = 0; i < 2; ++i)
        assert(bender_u64(array->data[i]) == bender_u64(bender_wrap_number(values[i])));
}

static int test_call(BenderFunction *caller_fun, BenderFunction *leaf_fun, const Case *test,
                     int reference) {
    BenderFuncDef *caller = caller_fun->def;
    BenderFuncDef *leaf = leaf_fun->def;
    const BenderNativeCode *caller_code = caller->native_code, *leaf_code = leaf->native_code;
    assert(caller_code && leaf_code && caller->arity == ARG_COUNT && leaf->arity == ARG_COUNT);

    const int call_pc = caller->bytecode_length - 2;
    const uint32_t call = caller->bytecode[call_pc];
    const unsigned dst = (call >> 8) & 0xff, target = (call >> 16) & 0xff;
    assert((call & 0xff) == JOP_CALL);
    assert(caller->bytecode[call_pc + 1] == (JOP_RETURN | (dst << 8)));
    assert(dst != target && dst >= ARG_COUNT);

    const double original[] = {0, 9};
    BenderArray *output = make_array(original);
    const Bender output_value = bender_wrap_array(output);
    bender_gcroot(output_value);
    BenderArray *input = test->relation == SAME_OBJECT ? output : make_array(test->input);
    const Bender input_value = bender_wrap_array(input);
    bender_gcroot(input_value);
    Bender *owned = output->data;
    if (test->relation == OVERLAPPING_DATA) {
        /* Writing output[0] changes the next input value visible to the VM. */
        bender_array_ensure(input, output->capacity + 1, 1);
        assert(bender_u64(input->data[1]) == bender_u64(owned[0]));
        input->data[2] = owned[1];
        output->data = input->data + 1;
    }
    Bender *const data = output->data;
    const int capacity = output->capacity;
    Bender args[] = {output_value, input_value, bender_wrap_number(test->delta)};

    BenderFiber *fiber = bender_fiber(caller_fun, 64, ARG_COUNT, args);
    assert(fiber && !fiber->shared_stack && !fiber->native_stack_base);
    const Bender root = bender_wrap_fiber(fiber);
    bender_gcroot(root);
    BenderStackFrame *const frame = bender_fiber_frame(fiber);
    const int frame_index = fiber->frame, start = fiber->stackstart;
    Bender *const slots = fiber->data + frame_index;
    slots[dst] = bender_wrap_integer(-113);
    slots[target] = bender_wrap_function(leaf_fun);
    memcpy(fiber->data + start, args, sizeof args);
    fiber->stacktop += ARG_COUNT;
    frame->pc = caller->bytecode + call_pc;

    const int hit = !reference && test->debit != 0;
    const Bender expected_result = bender_wrap_number(test->final[1]);
    Bender expected_slots[caller->slotcount];
    memcpy(expected_slots, slots, sizeof expected_slots);
    if (hit) expected_slots[dst] = expected_result;

    use_thread_stack(fiber);
    assert(!bender_vm.fiber);
    bender_vm.fiber = fiber;
    assert(bender_native_branch_room(fiber));
    const int32_t quantum = bender_vm.quantum, remaining = bender_vm.quantum_remaining;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = test->budget;

    fenv_t saved;
    assert(!fegetenv(&saved) && !fesetenv(FE_DFL_ENV));
    assert(!feraiseexcept(FE_DIVBYZERO));
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    uint32_t *pc = frame->pc;
    if (!reference)
        assert(caller_code->execute(fiber, caller, &pc) == BENDER_NATIVE_VM);

    /* See the rejected call before replay can hide a leaked store, FP flag,
     * consumed poll, or corrupted argument or destination. */
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    assert(fegetround() == FE_TONEAREST);
    assert(bender_vm.quantum_remaining == test->budget - (hit ? test->debit : 0));
    assert(pc == caller->bytecode + call_pc + hit && frame->pc == caller->bytecode + call_pc);
    assert(fiber->frame == frame_index && bender_fiber_frame(fiber) == frame);
    assert(frame->func == caller_fun && fiber->data + frame_index == slots);
    assert(fiber->stackstart == start && fiber->stacktop == start + (hit ? 0 : ARG_COUNT));
    assert(!memcmp(slots, expected_slots, sizeof expected_slots));
    if (!hit) assert(!memcmp(fiber->data + start, args, sizeof args));
    assert(output->data == data && output->capacity == capacity);
    check_array(output, hit ? test->final : original);
    if (input != output) check_array(input, test->input);

    /* Detach the executors so replay starts in the VM at the saved PC.
     * A commit instead resumes at the following return. */
    bender_vm.quantum = quantum;
    bender_vm.quantum_remaining = remaining;
    bender_vm.fiber = NULL;
    fiber->native_stack_base = fiber->native_stack = NULL;
    fiber->native_stack_size = 0;
    frame->pc = pc;
    caller->native_code = leaf->native_code = NULL;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_u64(out) == bender_u64(expected_result));
    const int flags = fetestexcept(FE_ALL_EXCEPT);
    assert(fegetround() == FE_TONEAREST);
    check_array(output, test->final);
    if (test->relation == OVERLAPPING_DATA) {
        check_array(input, (double[]){test->input[0], test->final[0]});
        output->data = owned;
    } else if (input != output) {
        check_array(input, test->input);
    }
    caller->native_code = caller_code;
    leaf->native_code = leaf_code;
    assert(!fesetenv(&saved));
    bender_gcunroot(root);
    bender_gcunroot(input_value);
    bender_gcunroot(output_value);
    return flags;
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender functions;
    assert(!bender_dostring(env, argv[1], "wpo-write-i32", &functions));
    bender_gcroot(functions);
    assert(bender_checktype(functions, BENDER_TUPLE));
    BenderTuple f = bender_unwrap_tuple(functions);
    assert(bender_tuple_length(f) == 2);
    BenderFunction *caller = register_function(f[0], &CHECKED_CALLER_CODE);
    BenderFunction *leaf = register_function(f[1], &CHECKED_LEAF_CODE);

    const Case cases[] = {
        {.name = "accepted with a post-write read through an array phi",
         .input = {1, 4}, .final = {2, 3}, .delta = 1,
         .budget = CALL_POLLS + 1, .debit = CALL_POLLS},
        {.name = "accepted arithmetic reaching both exact int32 endpoints",
         .input = {2147483646, -2147483647}, .final = {2147483647, -2147483648},
         .delta = 1, .budget = CALL_POLLS + 1, .debit = CALL_POLLS},
        {.name = "one poll short after both speculative writes",
         .input = {1, 4}, .final = {2, 3}, .delta = 1, .budget = CALL_POLLS},
        {.name = "late addition overflow",
         .input = {-1, 2147483647}, .final = {0, 2147483648}, .delta = 1, .budget = 16},
        {.name = "late subtraction overflow",
         .input = {1, -2147483648}, .final = {2, -2147483649}, .delta = 1, .budget = 16},
        {.name = "late immediate overflow with the final result back in range",
         .input = {-2, 2147483647}, .final = {-1, 2147483647}, .delta = 1, .budget = 16},
        {.name = "late fractional read raises inexact only on VM replay",
         .input = {1, 0.1}, .final = {2, -0.9}, .delta = 1, .budget = 16,
         .replay_flags = FE_INEXACT},
        {.name = "late negative zero preserves sign on VM replay",
         .input = {1, -0.0}, .final = {1, -0.0}, .budget = 16},
        {.name = "late subnormal survives VM replay",
         .input = {1, 0x1p-1074}, .final = {1, 0x1p-1074}, .budget = 16},
        {.name = "same array needs ordered VM replay",
         .final = {1, 8}, .delta = 1, .budget = 16, .relation = SAME_OBJECT},
        {.name = "distinct headers with live overlap need ordered VM replay",
         .input = {1, 0}, .final = {2, 1}, .delta = 1, .budget = 16, .relation = OVERLAPPING_DATA},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        const Case *test = &cases[i];
        /* Some x86 fenv implementations include the denormal operand flag
         * in FE_ALL_EXCEPT. Compare fresh VM and speculative frames on the
         * same runtime. Before replay the exact original flags are required. */
        const int reference = test_call(caller, leaf, test, 1);
        const int actual = test_call(caller, leaf, test, 0);
        fprintf(stderr, "%s: VM flags=%x replay flags=%x\n", test->name, reference, actual);
        assert(actual == reference);
        const int standard = FE_INVALID | FE_DIVBYZERO | FE_OVERFLOW | FE_UNDERFLOW | FE_INEXACT;
        assert((reference & standard) == (FE_DIVBYZERO | test->replay_flags));
    }

    bender_deinit();
    puts("direct: checked writes and VM replay preserve arrays, PC, arguments, polls and FP status");
    return 0;
}

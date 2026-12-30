/* AI-authored recovery checks for generated boxed transactional array writes. */
#if defined(__linux__)
#define _GNU_SOURCE
#endif
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static int restored_flags;

static int observe_restore(const fenv_t *saved) {
    restored_flags = fetestexcept(FE_ALL_EXCEPT);
    return fesetenv(saved);
}

#define BENDER_WPO_UNBOXED_PROBE
#define fesetenv observe_restore
#include "native.c"
#undef fesetenv

typedef struct {
    BenderFunction *caller;
    BenderFunction *leaf;
} CallSite;

typedef enum {
    DISJOINT,
    SAME_OBJECT,
    OVERLAPPING_DATA
} ArrayRelation;

typedef struct {
    const char *name;
    int output_count;
    const double *output; /* NULL means an array of ones. */
    int final_count;
    const double *final_output;
    int input_count;
    const double *input;
    const double *final_input; /* NULL means the disjoint input remains unchanged. */
    ArrayRelation relation;
    int budget;
    int debit; /* Zero means native refusal. */
    double result;
    int vm_flags;
    int late_rollback;
} Case;

static BenderFunction *register_function(Bender value, const BenderNativeCode *code) {
    assert(bender_checktype(value, BENDER_FUNCTION));
    BenderFunction *function = bender_unwrap_function(value);
    assert(bender_native_register(function, code));
    return function;
}

/* Give the direct executor a valid stack mapping for its entry guard. */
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

static BenderArray *new_array(int count, const double *elements) {
    BenderArray *array = bender_array(count);
    for (int i = 0; i < count; ++i)
        bender_array_push(array, bender_wrap_number(elements ? elements[i] : 1));
    return array;
}

static void check_array(const BenderArray *array, int count, const double *elements) {
    assert(array->count == count);
    for (int i = 0; i < count; ++i)
        assert(bender_u64(array->data[i]) == bender_u64(bender_wrap_number(elements ? elements[i] : 1)));
}

static void test_call(const CallSite *site, const Case *test) {
    fprintf(stderr, "%s\n", test->name);
    BenderFuncDef *caller = site->caller->def;
    BenderFuncDef *leaf = site->leaf->def;
    const BenderNativeCode *caller_code = caller->native_code;
    const BenderNativeCode *leaf_code = leaf->native_code;
    const int fused = leaf->arity == 1;
    const int pending = fused ? 0 : 2;
    const int hit = test->debit != 0;
    assert(caller_code && leaf_code && caller->arity == leaf->arity);
    assert(leaf->arity == 1 || leaf->arity == 2);

    const int call_pc = caller->bytecode_length - 2;
    const uint32_t word = caller->bytecode[call_pc];
    const unsigned dst = (word >> 8) & 0xff;
    const unsigned target = (word >> 16) & 0xff;
    assert((word & 0xff) == (fused ? JOP_CALL_1 : JOP_CALL));
    assert(caller->bytecode[call_pc + 1] == (JOP_RETURN | (dst << 8)));
    assert(dst != target && dst >= (unsigned)caller->arity);
    if (fused) assert(word >> 24 == 0);

    BenderArray *output = new_array(test->output_count, test->output);
    BenderArray *input = NULL;
    if (!fused)
        input = test->relation == SAME_OBJECT ? output : new_array(test->input_count, test->input);
    Bender *owned_data = NULL;
    if (test->relation == OVERLAPPING_DATA) {
        assert(input != output && test->output_count == 2 && test->input_count == 2);
        /* Distinct headers share one live element. The first PUT changes
         * the divisor that will be read on the second iteration in the VM. */
        bender_array_ensure(output, 32, 1);
        bender_array_ensure(input, output->capacity + 1, 1);
        assert(bender_u64(input->data[1]) == bender_u64(output->data[0]));
        input->data[2] = output->data[1];
        owned_data = output->data;
        output->data = input->data + 1;
    }
    Bender *const data = output->data;
    const int capacity = output->capacity;
    Bender args[] = {bender_wrap_array(output), input ? bender_wrap_array(input) : bender_wrap_nil()};
    bender_gcroot(args[0]);
    if (input && input != output) bender_gcroot(args[1]);

    /* Enter the original call with its callee slot and argument area ready. */
    BenderFiber *fiber = bender_fiber(site->caller, 64, caller->arity, args);
    assert(fiber && !fiber->shared_stack && !fiber->native_stack_base);
    const Bender root = bender_wrap_fiber(fiber);
    bender_gcroot(root);
    const int frame_index = fiber->frame;
    const int start = fiber->stackstart;
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    Bender *slots = fiber->data + frame_index;
    const Bender sentinel = bender_wrap_integer(-113);
    slots[dst] = sentinel;
    slots[target] = bender_wrap_function(site->leaf);
    for (int i = 0; i < 2; ++i) fiber->data[start + i] = pending ? args[i] : sentinel;
    fiber->stacktop += pending;
    frame->pc = caller->bytecode + call_pc;
    Bender expected_slots[caller->slotcount];
    memcpy(expected_slots, slots, sizeof expected_slots);
    const Bender expected_result = bender_wrap_number(test->result);
    if (hit) expected_slots[dst] = expected_result;

    use_thread_stack(fiber);
    assert(!bender_vm.fiber);
    bender_vm.fiber = fiber;
    assert(bender_native_branch_room(fiber));
    const int32_t quantum = bender_vm.quantum;
    const int32_t remaining = bender_vm.quantum_remaining;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = test->budget;
    const uint64_t hits = nx_wpo_length_hits;
    const uint64_t writes = nx_wpo_write_hits;

    fenv_t saved;
    assert(!fegetenv(&saved) && !fesetenv(FE_DFL_ENV));
    assert(!feraiseexcept(FE_INVALID));
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_INVALID);
    restored_flags = 0;
    uint32_t *pc = frame->pc;
    assert(caller_code->execute(fiber, caller, &pc) == BENDER_NATIVE_VM);

    /* Observe all transaction state before the VM can change it on replay. */
    assert(fetestexcept(FE_ALL_EXCEPT) == (FE_INVALID | (hit ? test->vm_flags : 0)));
    assert(fegetround() == FE_TONEAREST);
    if (test->late_rollback) assert(restored_flags == (FE_INVALID | FE_INEXACT));
    assert(bender_vm.quantum_remaining == test->budget - test->debit);
    assert(nx_wpo_length_hits == hits + hit);
    assert(nx_wpo_write_hits == writes + hit);
    assert(pc == caller->bytecode + call_pc + hit && frame->pc == caller->bytecode + call_pc);
    assert(bender_fiber_frame(fiber) == frame && frame->func == site->caller);
    assert(fiber->frame == frame_index && fiber->data + frame_index == slots);
    assert(fiber->stackstart == start && fiber->stacktop == start + (hit ? 0 : pending));
    assert(!memcmp(slots, expected_slots, sizeof expected_slots));
    for (int i = 0; i < 2; ++i)
        assert(bender_u64(fiber->data[start + i]) == bender_u64(pending ? args[i] : sentinel));
    assert(output->data == data && output->capacity == capacity);
    check_array(output, hit ? test->final_count : test->output_count,
                hit ? test->final_output : test->output);
    if (input && input != output) check_array(input, test->input_count, test->input);

    /* Detached descriptors force VM-only replay at the saved call PC. A hit
     * resumes at the following return, so a premature second write also fails. */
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
    assert(fetestexcept(FE_ALL_EXCEPT) == (FE_INVALID | test->vm_flags));
    assert(fegetround() == FE_TONEAREST);
    check_array(output, test->final_count, test->final_output);
    if (input && input != output)
        check_array(input, test->input_count, test->final_input ? test->final_input : test->input);
    caller->native_code = caller_code;
    leaf->native_code = leaf_code;
    assert(!fesetenv(&saved));
    if (owned_data) output->data = owned_data;
    if (input && input != output) bender_gcunroot(args[1]);
    bender_gcunroot(args[0]);
    bender_gcunroot(root);
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender functions;
    assert(!bender_dostring(env, argv[1], "wpo-length-write", &functions));
    bender_gcroot(functions);
    assert(bender_checktype(functions, BENDER_TUPLE));
    BenderTuple f = bender_unwrap_tuple(functions);
    assert(bender_tuple_length(f) == 4);
    const CallSite bump = {register_function(f[0], &BUMP_CALLER_CODE),
                           register_function(f[1], &BUMP_LEAF_CODE)};
    const CallSite prefix = {register_function(f[2], &PREFIX_CALLER_CODE),
                             register_function(f[3], &PREFIX_LEAF_CODE)};

    test_call(&bump, &(Case){.name = "CALL1 reads the just-written values via CALLI and CALL1",
                            .output_count = 3, .output = (double[]){2, -1, 4},
                            .final_count = 3, .final_output = (double[]){3, 0, 5},
                            .budget = 11, .debit = 10, .result = 8});

    Case two = {.output_count = 2, .output = (double[]){1, 9},
                .final_count = 2, .final_output = (double[]){2, 3},
                .input_count = 2, .input = (double[]){3, 2},
                .budget = 9, .debit = 8, .result = 0.5, .vm_flags = FE_INEXACT};
    two.name = "CALL commits writes and charges entry, three edges and four callable reads";
    test_call(&prefix, &two);

    Case refused = two;
    refused.name = "CALL final poll reservation refuses completed speculative writes";
    refused.budget = 8;
    refused.debit = 0;
    refused.late_rollback = 1;
    test_call(&prefix, &refused);

    Case bounds = refused;
    bounds.name = "CALL second PUT misses bounds, then VM replay grows the array";
    bounds.output_count = 1;
    bounds.budget = 9;
    test_call(&prefix, &bounds);

    Case late = refused;
    late.name = "CALL late zero divisor rolls back the first write and FP effects";
    late.budget = 9;
    late.input = (double[]){3, -0.0};
    late.result = -INFINITY;
    late.vm_flags = FE_INEXACT | FE_DIVBYZERO;
    test_call(&prefix, &late);

    Case alias = two;
    alias.name = "CALL refuses the same array object passed twice";
    alias.relation = SAME_OBJECT;
    alias.output = (double[]){1, 2};
    alias.debit = 0;
    alias.vm_flags = 0;
    test_call(&prefix, &alias);

    Case overlap = alias;
    overlap.name = "CALL refuses distinct headers whose backing ranges overlap";
    overlap.relation = OVERLAPPING_DATA;
    overlap.output = (double[]){2, 7};
    overlap.final_output = (double[]){3, 4};
    overlap.input = (double[]){1, 2};
    overlap.final_input = (double[]){1, 3};
    overlap.result = 1.0 / 3.0;
    overlap.vm_flags = FE_INEXACT;
    test_call(&prefix, &overlap);

    test_call(&prefix, &(Case){.name = "CALL accepts 127 + 1 backedges and charges 254 reads",
                              .output_count = 2, .final_count = 2,
                              .final_output = (double[]){127, 3}, .input_count = 127,
                              .budget = 384, .debit = 383, .result = 1});
    test_call(&prefix, &(Case){.name = "CALL refuses 128 + 1 backedges with a two-element output",
                              .output_count = 2, .final_count = 2,
                              .final_output = (double[]){128, 3}, .input_count = 128,
                              .budget = 512, .result = 1});

    bender_deinit();
    puts("WPO length write: CALL/CALL1 commits and VM replay preserve arrays, PC, arguments, polls and FP state");
    return 0;
}

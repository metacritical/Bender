/* AI-authored transaction checks for generated boxed cyclic LEN sites. */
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

typedef struct {
    const char *name;
    int length;
    const double *elements; /* NULL means an array of ones. */
    double argument;
    int budget;
    int debit; /* Zero means native rejection. */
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

/* The generated executor's stack guard needs the actual thread mapping.
 * The VM will set up its own native stack when it takes the fiber back. */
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

static void test_call(const CallSite *site, const Case *test) {
    fprintf(stderr, "%s\n", test->name);
    BenderFuncDef *caller = site->caller->def;
    BenderFuncDef *leaf = site->leaf->def;
    const BenderNativeCode *caller_code = caller->native_code;
    const BenderNativeCode *leaf_code = leaf->native_code;
    const int fused = leaf->arity == 1;
    const int pending = fused ? 0 : 2;
    const int hit = test->debit != 0;
    const uint64_t expected_result = bender_u64(bender_wrap_number(test->result));
    assert(caller_code && leaf_code && leaf->arity == caller->arity);

    /* Enter the original non-tail call with its callee slot and argument
     * area already filled. CALL1 reads the first argument from its slot. */
    const int call_pc = caller->bytecode_length - 2;
    const uint32_t word = caller->bytecode[call_pc];
    const unsigned dst = (word >> 8) & 0xff;
    const unsigned target = (word >> 16) & 0xff;
    assert((word & 0xff) == (fused ? JOP_CALL_1 : JOP_CALL));
    assert(caller->bytecode[call_pc + 1] == (JOP_RETURN | (dst << 8)));
    assert(dst != target && dst >= (unsigned)caller->arity);
    if (fused) assert(word >> 24 == 0);

    BenderArray *array = bender_array(test->length);
    for (int i = 0; i < test->length; ++i)
        bender_array_push(array, bender_wrap_number(test->elements ? test->elements[i] : 1));
    Bender args[] = {bender_wrap_array(array), bender_wrap_number(test->argument)};
    BenderFiber *fiber = bender_fiber(site->caller, 64, caller->arity, args);
    assert(fiber && !fiber->shared_stack && !fiber->native_stack_base);
    Bender root = bender_wrap_fiber(fiber);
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
    if (hit) expected_slots[dst] = bender_wrap_number(test->result);

    use_thread_stack(fiber);
    assert(!bender_vm.fiber);
    bender_vm.fiber = fiber;
    assert(bender_native_branch_room(fiber));
    const int32_t quantum = bender_vm.quantum;
    const int32_t remaining = bender_vm.quantum_remaining;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = test->budget;
    const uint64_t hits = nx_wpo_length_hits;

    fenv_t saved;
    assert(!fegetenv(&saved) && !fesetenv(FE_DFL_ENV));
    assert(!feraiseexcept(FE_INVALID));
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_INVALID);
    restored_flags = 0;
    uint32_t *pc = frame->pc;
    assert(caller_code->execute(fiber, caller, &pc) == BENDER_NATIVE_VM);

    /* Observe state before VM replay can legitimately change it. */
    assert(fetestexcept(FE_ALL_EXCEPT) == (FE_INVALID | (hit ? test->vm_flags : 0)));
    assert(fegetround() == FE_TONEAREST);
    if (test->late_rollback) assert(restored_flags == (FE_INVALID | FE_INEXACT));
    assert(bender_vm.quantum_remaining == test->budget - test->debit);
    assert(nx_wpo_length_hits == hits + hit);
    assert(pc == caller->bytecode + call_pc + hit && frame->pc == caller->bytecode + call_pc);
    assert(bender_fiber_frame(fiber) == frame && frame->func == site->caller);
    assert(fiber->frame == frame_index && fiber->data + frame_index == slots);
    assert(fiber->stackstart == start && fiber->stacktop == start + (hit ? 0 : pending));
    assert(!memcmp(slots, expected_slots, sizeof expected_slots));
    for (int i = 0; i < 2; ++i)
        assert(bender_u64(fiber->data[start + i]) == bender_u64(pending ? args[i] : sentinel));

    /* Resume with both native descriptors detached, so refusal has to replay
     * the original call and a hit has to return its already-committed value. */
    bender_vm.quantum = quantum;
    bender_vm.quantum_remaining = remaining;
    bender_vm.fiber = NULL;
    fiber->native_stack_base = fiber->native_stack = NULL;
    fiber->native_stack_size = 0;
    frame->pc = pc;
    caller->native_code = leaf->native_code = NULL;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_u64(out) == expected_result);
    assert(fetestexcept(FE_ALL_EXCEPT) == (FE_INVALID | test->vm_flags));
    assert(fegetround() == FE_TONEAREST);
    caller->native_code = caller_code;
    leaf->native_code = leaf_code;
    assert(!fesetenv(&saved));
    bender_gcunroot(root);
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender functions;
    assert(!bender_dostring(env, argv[1], "wpo-length-loop", &functions));
    bender_gcroot(functions);
    assert(bender_checktype(functions, BENDER_TUPLE));
    BenderTuple f = bender_unwrap_tuple(functions);
    assert(bender_tuple_length(f) == 6);
    CallSite sum = {register_function(f[0], &SUM_CALLER_CODE),
                    register_function(f[1], &SUM_LEAF_CODE)};
    CallSite quotient = {register_function(f[2], &QUOTIENT_CALLER_CODE),
                         register_function(f[3], &QUOTIENT_LEAF_CODE)};
    CallSite two_loops = {register_function(f[4], &TWO_LOOPS_CALLER_CODE),
                          register_function(f[5], &TWO_LOOPS_LEAF_CODE)};

    test_call(&sum, &(Case){.name = "CALL1 zero edges debits one", .budget = 2, .debit = 1});
    test_call(&sum, &(Case){.name = "CALL1 entry poll has no room", .budget = 1});
    test_call(&sum, &(Case){.name = "CALL1 128 edges debit 129", .length = 128,
                           .budget = 130, .debit = 129, .result = 128});
    test_call(&sum, &(Case){.name = "CALL1 edge cap refuses 129", .length = 129,
                           .budget = 256, .result = 129});
    test_call(&two_loops, &(Case){.name = "CALL total cap accepts 64 + 64", .length = 64,
                                 .argument = 64, .budget = 130, .debit = 129, .result = 128});
    test_call(&two_loops, &(Case){.name = "CALL total cap refuses 64 + 65", .length = 64,
                                 .argument = 65, .budget = 256, .result = 129});
    const double divisors[] = {3, 2};
    test_call(&quotient, &(Case){.name = "CALL commits earlier inexact work", .length = 2,
                                 .elements = divisors, .argument = 1, .budget = 4, .debit = 3,
                                 .result = 0.5, .vm_flags = FE_INEXACT});
    test_call(&quotient, &(Case){.name = "CALL final poll rolls back inexact work", .length = 2,
                                 .elements = divisors, .argument = 1, .budget = 3,
                                 .result = 0.5, .vm_flags = FE_INEXACT, .late_rollback = 1});
    const double zero_divisor[] = {3, -0.0};
    test_call(&quotient, &(Case){.name = "CALL late zero divisor rolls back inexact work", .length = 2,
                                 .elements = zero_divisor, .argument = 1, .budget = 4,
                                 .result = -INFINITY, .vm_flags = FE_INEXACT | FE_DIVBYZERO,
                                 .late_rollback = 1});
    const double negative[] = {-1};
    test_call(&quotient, &(Case){.name = "CALL commits negative zero", .length = 1,
                                 .elements = negative, .budget = 3, .debit = 2, .result = -0.0});
    bender_deinit();
    puts("WPO cyclic length: CALL/CALL1 commits and VM replay preserve PC, arguments, polls and FP state");
    return 0;
}

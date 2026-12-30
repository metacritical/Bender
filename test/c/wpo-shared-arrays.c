/* Check the generated read-only array transaction at its original CALL.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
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
    const char *name;
    int length;
    const double *elements; /* NULL means an array of ones. */
    int budget;
    int commit;
    double result;
    int vm_flags;
} Case;

static BenderFunction *register_function(Bender value, const BenderNativeCode *code) {
    assert(bender_checktype(value, BENDER_FUNCTION));
    BenderFunction *function = bender_unwrap_function(value);
    assert(bender_native_register(function, code));
    return function;
}

/* Give the direct executor the actual thread stack for its room check. */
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

static void test_call(BenderFunction *caller, BenderFunction *leaf, const Case *test) {
    fprintf(stderr, "%s\n", test->name);
    BenderFuncDef *def = caller->def;
    const BenderNativeCode *caller_code = def->native_code;
    const BenderNativeCode *leaf_code = leaf->def->native_code;
    assert(caller_code && leaf_code && def->arity == 2 && leaf->def->arity == 2);
    assert(def->bytecode_length >= 2);
    uint32_t *const call_pc = def->bytecode + def->bytecode_length - 2;
    const uint32_t word = *call_pc;
    const unsigned dst = (word >> 8) & 0xff;
    const unsigned target = (word >> 16) & 0xff;
    assert((word & 0xff) == JOP_CALL && call_pc[1] == (JOP_RETURN | (dst << 8)));
    assert(dst >= 2 && dst != target);
    assert(dst < (unsigned)def->slotcount && target < (unsigned)def->slotcount);

    /* Enter after the callee load and PUSH2, just as the boxed CALL sees them. */
    BenderArray *array = bender_array(test->length);
    for (int i = 0; i < test->length; ++i)
        bender_array_push(array, bender_wrap_number(test->elements ? test->elements[i] : 1));
    Bender args[] = {bender_wrap_array(array), bender_wrap_integer(test->length)};
    BenderFiber *fiber = bender_fiber(caller, 64, 2, args);
    assert(fiber && !fiber->shared_stack && !fiber->native_stack_base);
    const Bender root = bender_wrap_fiber(fiber);
    bender_gcroot(root);
    const int frame_index = fiber->frame;
    const int start = fiber->stackstart;
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    Bender *slots = fiber->data + frame_index;
    slots[dst] = bender_wrap_integer(-113);
    slots[target] = bender_wrap_function(leaf);
    memcpy(fiber->data + start, args, sizeof args);
    fiber->stacktop += 2;
    frame->pc = call_pc;
    BenderStackFrame expected_frame;
    memcpy(&expected_frame, frame, sizeof expected_frame);
    Bender expected_slots[def->slotcount];
    memcpy(expected_slots, slots, sizeof expected_slots);
    const Bender expected_result = bender_wrap_number(test->result);
    if (test->commit) expected_slots[dst] = expected_result;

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
    assert(caller_code->execute(fiber, def, &pc) == BENDER_NATIVE_VM);

    /* Each iteration polls for CALL1, CALLI and the backedge. A refused
     * transaction leaves the entry poll, pending arguments and FP flags intact. */
    const int polls = 1 + 3 * test->length;
    assert(bender_vm.quantum == 1);
    assert(bender_vm.quantum_remaining == test->budget - (test->commit ? polls : 0));
    assert(nx_wpo_length_hits == hits + test->commit);
    assert(fetestexcept(FE_ALL_EXCEPT) == (FE_INVALID | (test->commit ? test->vm_flags : 0)));
    assert(fegetround() == FE_TONEAREST);
    if (!test->commit && test->vm_flags)
        assert(restored_flags == (FE_INVALID | test->vm_flags));
    assert(pc == call_pc + test->commit && bender_fiber_frame(fiber) == frame);
    assert(fiber->frame == frame_index && fiber->data + frame_index == slots);
    assert(!memcmp(frame, &expected_frame, sizeof expected_frame));
    assert(fiber->stackstart == start && fiber->stacktop == start + (test->commit ? 0 : 2));
    assert(!memcmp(slots, expected_slots, sizeof expected_slots));
    assert(!memcmp(fiber->data + start, args, sizeof args));

    /* Refusal replays the original CALL with no native descriptors; a commit
     * returns from the following instruction with the already boxed result. */
    bender_vm.quantum = quantum;
    bender_vm.quantum_remaining = remaining;
    bender_vm.fiber = NULL;
    fiber->native_stack_base = fiber->native_stack = NULL;
    fiber->native_stack_size = 0;
    frame->pc = pc;
    def->native_code = leaf->def->native_code = NULL;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_u64(out) == bender_u64(expected_result));
    assert(fetestexcept(FE_ALL_EXCEPT) == (FE_INVALID | test->vm_flags));
    assert(fegetround() == FE_TONEAREST);
    def->native_code = caller_code;
    leaf->def->native_code = leaf_code;
    assert(!fesetenv(&saved));
    bender_gcunroot(root);
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender functions;
    assert(!bender_dostring(env, argv[1], "wpo-shared-arrays", &functions));
    bender_gcroot(functions);
    assert(bender_checktype(functions, BENDER_TUPLE));
    BenderTuple f = bender_unwrap_tuple(functions);
    assert(bender_tuple_length(f) == 2);
    BenderFunction *caller = register_function(f[0], &READ_CALLER_CODE);
    BenderFunction *leaf = register_function(f[1], &READ_LEAF_CODE);
    int call1 = 0;
    int calli = 0;
    for (int i = 0; i < leaf->def->bytecode_length; ++i) {
        const uint32_t op = leaf->def->bytecode[i] & 0xff;
        call1 += op == JOP_CALL_1;
        calli += op == JOP_CALL_I;
    }
    assert(call1 == 1 && calli == 1);

    /* 1 + 2^-54 raises inexact while still rounding to 1. The one-short
     * case must undo that speculative flag before the VM sets it on replay. */
    const double inexact[] = {1, 0x1p-54, 1};
    const Case cases[] = {
        {.name = "zero iterations debit only the entry poll", .budget = 2, .commit = 1},
        {.name = "no room for the entry poll", .budget = 1},
        {.name = "three iterations fit exactly", .length = 3, .elements = inexact,
         .budget = 11, .commit = 1, .result = 5, .vm_flags = FE_INEXACT},
        {.name = "three iterations are one poll short", .length = 3, .elements = inexact,
         .budget = 10, .result = 5, .vm_flags = FE_INEXACT},
        {.name = "128 iterations fit exactly", .length = 128, .budget = 386, .commit = 1,
         .result = 256},
        {.name = "128 iterations are one poll short", .length = 128, .budget = 385,
         .result = 256},
        {.name = "129 iterations exceed the cap even with room", .length = 129, .budget = 512,
         .result = 258},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        test_call(caller, leaf, &cases[i]);
    bender_deinit();
    puts("WPO shared array reads: quantum debit, cap and VM replay matched");
    return 0;
}

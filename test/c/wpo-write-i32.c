/* AI-authored direct recovery differential for generated checked array writes. */
#if defined(__linux__)
#define _GNU_SOURCE
#endif
#include <bender.h>
#include <bender-native-gc-gate.h>
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#ifdef WPO_TEST_FULL_WRITE
#include <bender-native-inline.h>

/* Observe the multi-poll reservation after staging while still using the
 * linked runtime gate. AI-authored by OpenAI GPT-6.2 Sol Fast. */
static int final_poll_calls, final_poll_ticks, final_poll_room;

static int observe_poll_room(BenderNativePollCache *cache, int32_t ticks) {
    const int room = bender_native_poll_room_cached(cache, ticks);
    if (ticks > 1) {
        ++final_poll_calls;
        final_poll_ticks = ticks;
        final_poll_room = room;
    }
    return room;
}
#define bender_native_poll_room_cached observe_poll_room
#endif

#include "native.c"
#ifdef WPO_TEST_FORWARD_LDC
#include "forward-ldc.h"
#endif

#ifdef WPO_TEST_FULL_WRITE
#undef bender_native_poll_room_cached
#endif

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
    int downward;
    int gc_due;
    int near_limit;
    ArrayRelation relation;
} Case;

#ifdef WPO_TEST_FULL_WRITE
/* A two-cell fill uses one entry poll, two backedges, and two source calls.
 * The post-loop immediate IN and PUTI operations do not poll. */
enum { CALL_POLLS = 5, ARG_COUNT = 2 };
#else
/* Each accepted call consumes one entry poll, two backedges, and three
 * callable array reads (two input elements and a read of the first store). */
enum { CALL_POLLS = 6, ARG_COUNT = 3 };
#endif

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

static BenderArray *make_array(const Bender values[2]) {
    BenderArray *array = bender_array(8);
    for (int i = 0; i < 2; ++i)
        bender_array_push(array, values[i]);
    return array;
}

static void check_array(const BenderArray *array, const Bender values[2]) {
    assert(array->count == 2);
    for (int i = 0; i < 2; ++i)
        assert(bender_u64(array->data[i]) == bender_u64(values[i]));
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

#ifdef WPO_TEST_FULL_WRITE
    const Bender original[] = {bender_cstringv("first old cell"), bender_cstringv("second old cell")};
#else
    const Bender original[] = {bender_wrap_integer(0), bender_wrap_integer(9)};
#endif
    const Bender initial_input[] = {bender_wrap_number(test->input[0]), bender_wrap_number(test->input[1])};
    const Bender final[] = {bender_wrap_number(test->final[0]), bender_wrap_number(test->final[1])};
    BenderArray *output = make_array(original);
    const Bender output_value = bender_wrap_array(output);
    bender_gcroot(output_value);
    BenderArray *input = test->relation == SAME_OBJECT ? output : make_array(initial_input);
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
    Bender *const input_data = input->data;
    const int input_capacity = input->capacity;
    Bender args[ARG_COUNT] = {output_value, input_value};
#ifndef WPO_TEST_FULL_WRITE
    args[2] = bender_wrap_number(test->delta);
#endif

    BenderFiber *fiber = bender_fiber(caller_fun, 64, ARG_COUNT, args);
    assert(fiber && !fiber->shared_stack && !fiber->native_stack_base);
    const Bender root = bender_wrap_fiber(fiber);
    bender_gcroot(root);
    BenderStackFrame *const frame = bender_fiber_frame(fiber);
    const int frame_index = fiber->frame, start = fiber->stackstart;
    Bender *const slots = fiber->data + frame_index;
    slots[dst] = bender_wrap_integer(-113);
#ifdef WPO_TEST_FORWARD
    /* Resume at PUSH2, before LDU overwrites its target. Keep the unused
     * argument cells distinguishable from the real arguments. Neither
     * commit nor refusal should write them. AI-authored by OpenAI GPT-6.3 Astra. */
    const int entry_pc = call_pc - 2;
    assert(entry_pc >= 0 && caller->bytecode[entry_pc] == (JOP_PUSH_2 | (1u << 16)));
#ifdef WPO_TEST_FORWARD_LDC
    assert(target == 1 && caller->bytecode[entry_pc + 1] == (JOP_LOAD_CONSTANT | (target << 8)));
    assert(bender_u64(slots[target]) == bender_u64(input_value));
#else
    assert((caller->bytecode[entry_pc + 1] & 0xffffu) == (JOP_LOAD_UPVALUE | (target << 8)));
    assert(target >= ARG_COUNT);
    slots[target] = bender_wrap_integer(-77);
#endif
    const Bender unused[] = {bender_wrap_integer(901), bender_wrap_integer(902)};
    memcpy(fiber->data + start, unused, sizeof unused);
#else
    const int entry_pc = call_pc;
    slots[target] = bender_wrap_function(leaf_fun);
    memcpy(fiber->data + start, args, sizeof args);
    fiber->stacktop += ARG_COUNT;
#endif
    frame->pc = caller->bytecode + entry_pc;

    const int hit = !reference && test->debit != 0;
    const Bender expected_result = final[1];
    Bender expected_slots[caller->slotcount];
    memcpy(expected_slots, slots, sizeof expected_slots);
#ifdef WPO_TEST_FORWARD
    if (hit) expected_slots[target] = bender_wrap_function(leaf_fun);
#endif
    if (hit) expected_slots[dst] = expected_result;

    use_thread_stack(fiber);
    assert(!bender_vm.fiber);
    bender_vm.fiber = fiber;
    if (test->gc_due || test->near_limit)
        bender_vm.next_collection = bender_vm.gc_interval +
                                    bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE - test->near_limit;
    const size_t pressure = bender_vm.next_collection;
    assert(!!bender_native_gc_due() == test->gc_due);
    assert(!!bender_native_branch_room(fiber) == !(test->gc_due || test->near_limit));
#ifdef WPO_TEST_ENTRY
    /* A nonallocating writer still requires a live ordinary frame and an
     * exact, observable-call-free descriptor. AI-authored by OpenAI GPT-6.3 Astra. */
    if (test->near_limit && !reference) {
        uintptr_t sp = (uintptr_t)&pressure;
        Bender callee = slots[target];
        assert(!bender_native_array_write_ok(fiber, callee, leaf_code, ARG_COUNT, 0));
        assert(!bender_native_array_write_ok(fiber, callee, caller_code, ARG_COUNT, sp));
        assert(!bender_native_array_write_ok(fiber, callee, leaf_code, ARG_COUNT - 1, sp));
        assert(!bender_native_array_write_ok(fiber, output_value, leaf_code, ARG_COUNT, sp));
        bender_vm.native_stepping = 1;
        assert(!bender_native_array_write_ok(fiber, callee, leaf_code, ARG_COUNT, sp));
        bender_vm.native_stepping = 0;
        fiber->flags |= BENDER_FIBER_BREAKPOINT;
        assert(!bender_native_array_write_ok(fiber, callee, leaf_code, ARG_COUNT, sp));
        fiber->flags &= ~BENDER_FIBER_BREAKPOINT;
        leaf_fun->gc.flags |= BENDER_FUNCFLAG_TRACE;
        assert(!bender_native_array_write_ok(fiber, callee, leaf_code, ARG_COUNT, sp));
        leaf_fun->gc.flags &= ~BENDER_FUNCFLAG_TRACE;
        assert(bender_native_array_write_ok(fiber, callee, leaf_code, ARG_COUNT, sp));
        /* A definition mutated after warming cannot reuse its earlier proof.
         * A cold registry snapshot needs more space than the warm helper.
         * AI-authored by OpenAI GPT-6.3 Astra. */
        uint32_t *ret = leaf->bytecode + leaf->bytecode_length - 1;
        uint32_t saved_word = *ret;
        bender_native_invalidate();
        *ret = JOP_RETURN_NIL;
        assert(!bender_native_array_write_ok(fiber, callee, leaf_code, ARG_COUNT, sp));
        bender_native_invalidate();
        *ret = saved_word;
        uintptr_t boundary = (uintptr_t)fiber->native_stack + 32u * 1024u;
        assert(!bender_native_array_write_ok(fiber, callee, leaf_code, ARG_COUNT, boundary - 1));
        assert(bender_native_array_write_ok(fiber, callee, leaf_code, ARG_COUNT, boundary));
        uint32_t gen = leaf->native_attach_gen;
        leaf->native_code = NULL;
        leaf->native_attach_gen = bender_native_registry_generation() ^ 1u;
        uint64_t attempts = bender_vm.native_attach_attempts;
        assert(!bender_native_array_write_ok(fiber, callee, leaf_code, ARG_COUNT, boundary));
        assert(bender_vm.native_attach_attempts == attempts && !leaf->native_code);
        leaf->native_code = leaf_code;
        leaf->native_attach_gen = gen;
    }
#endif
    const int32_t quantum = bender_vm.quantum, remaining = bender_vm.quantum_remaining;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = test->budget;

    fenv_t saved;
    assert(!fegetenv(&saved) && !fesetenv(FE_DFL_ENV));
    const int rounding = test->downward ? FE_DOWNWARD : FE_TONEAREST;
    assert(!fesetround(rounding));
    assert(!feraiseexcept(FE_DIVBYZERO));
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    uint32_t *pc = frame->pc;
#ifdef WPO_TEST_FULL_WRITE
    final_poll_calls = 0;
#endif
    if (!reference)
        assert(caller_code->execute(fiber, caller, &pc) == BENDER_NATIVE_VM);

    /* See the rejected call before replay can hide a leaked store, FP flag,
     * consumed poll, or corrupted argument or destination. */
#if defined(WPO_TEST_INDUCTION)
    /* This refusal is after staging the fill but before reserving polls.
     * AI-authored by OpenAI GPT-6.3 Astra. */
    assert(!final_poll_calls);
#elif defined(WPO_TEST_FULL_WRITE)
    assert(final_poll_calls == (!reference && !test->gc_due));
    if (!reference && !test->gc_due) {
        assert(final_poll_ticks == CALL_POLLS);
        assert(final_poll_room == hit);
    }
#endif
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    assert(fegetround() == rounding);
    assert(bender_vm.quantum == 1);
    assert(bender_vm.next_collection == pressure);
    assert(bender_vm.quantum_remaining == test->budget - (hit ? test->debit : 0));
    assert(pc == caller->bytecode + (hit ? call_pc + 1 : entry_pc));
    assert(frame->pc == caller->bytecode + entry_pc);
    assert(fiber->frame == frame_index && bender_fiber_frame(fiber) == frame);
    assert(frame->func == caller_fun && fiber->data + frame_index == slots);
    assert(!memcmp(slots, expected_slots, sizeof expected_slots));
#ifdef WPO_TEST_FORWARD
    assert(fiber->stackstart == start && fiber->stacktop == start);
    assert(!memcmp(fiber->data + start, unused, sizeof unused));
#else
    assert(fiber->stackstart == start && fiber->stacktop == start + (hit ? 0 : ARG_COUNT));
    if (!hit) assert(!memcmp(fiber->data + start, args, sizeof args));
#endif
    assert(output->data == data && output->capacity == capacity);
    assert(input->data == input_data && input->capacity == input_capacity);
    check_array(output, hit ? final : original);
    if (input != output) check_array(input, initial_input);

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
#ifdef WPO_TEST_INDUCTION
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_ERROR);
#else
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_u64(out) == bender_u64(expected_result));
#endif
    const int flags = fetestexcept(FE_ALL_EXCEPT);
    assert(fegetround() == rounding);
    assert(output->data == data && output->capacity == capacity);
    assert(input->data == input_data && input->capacity == input_capacity);
    check_array(output, final);
    if (test->relation == OVERLAPPING_DATA) {
        check_array(input, (Bender[]){initial_input[0], final[0]});
        output->data = owned;
    } else if (input != output) {
        check_array(input, initial_input);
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
#if defined(WPO_TEST_INDUCTION)
        {.name = "staged endpoint equals count, VM raises after the fill",
         .input = {2, -11}, .final = {2, -11}, .budget = 32},
#elif defined(WPO_TEST_FULL_WRITE)
        {.name = "shared full overwrite commits the post-loop PUTI",
         .input = {4, -11}, .final = {4, 1}, .budget = CALL_POLLS + 1, .debit = CALL_POLLS},
        {.name = "shared full overwrite is one poll short after staging PUTI",
         .input = {4, -11}, .final = {4, 1}, .budget = CALL_POLLS},
        {.name = "due collection refuses before speculative writes",
         .input = {4, -11}, .final = {4, 1}, .budget = CALL_POLLS + 1, .gc_due = 1},
#else
#ifdef WPO_TEST_ENTRY
        {.name = "no allocation headroom needed one byte below the major threshold",
         .input = {1, 4}, .final = {2, 3}, .delta = 1, .near_limit = 1,
         .budget = CALL_POLLS + 1, .debit = CALL_POLLS},
        {.name = "due collection retains CALL ownership",
         .input = {1, 4}, .final = {2, 3}, .delta = 1, .gc_due = 1, .budget = CALL_POLLS + 1},
#endif
        {.name = "accepted with a post-write read through an array phi",
         .input = {1, 4}, .final = {2, 3}, .delta = 1,
         .budget = CALL_POLLS + 1, .debit = CALL_POLLS},
        /* Exact cancellation under downward rounding must remain -0 on
         * replay. AI-authored by OpenAI GPT-6.3 Astra. */
        {.name = "directed rounding refuses signed storage",
         .input = {-1, 4}, .final = {-0.0, 5}, .delta = 1,
         .budget = CALL_POLLS + 1, .downward = 1},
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
#endif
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
#ifdef WPO_TEST_INDUCTION
        /* Formatting the VM bounds exception can set FE_INEXACT. Require
         * exact VM parity above and the original sticky flag here; before
         * replay test_call still requires FE_DIVBYZERO alone.
         * AI-authored by OpenAI GPT-6.3 Astra. */
        assert(reference & FE_DIVBYZERO);
        assert(!(reference & (FE_INVALID | FE_OVERFLOW | FE_UNDERFLOW)));
#else
        const int standard = FE_INVALID | FE_DIVBYZERO | FE_OVERFLOW | FE_UNDERFLOW | FE_INEXACT;
        assert((reference & standard) == (FE_DIVBYZERO | test->replay_flags));
#endif
    }

    bender_deinit();
#if defined(WPO_TEST_FORWARD)
    puts("direct: forwarded PUSH2, live callee, untouched argument cells and VM replay matched");
#elif defined(WPO_TEST_INDUCTION)
    puts("direct: induction refusal preserved CALL state; VM replay filled then raised");
#elif defined(WPO_TEST_FULL_WRITE)
    puts("direct: shared PUTI commit and final-poll refusal matched VM before and after replay");
#else
    puts("direct: checked writes and VM replay preserve arrays, PC, arguments, polls and FP status");
#endif
    return 0;
}

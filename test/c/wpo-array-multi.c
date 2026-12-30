/* Check exact math and both staged receivers at the original boxed CALL.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
#if defined(__linux__)
#define _GNU_SOURCE
#endif
#include <bender.h>
#include <bender-native-gc-gate.h>
#include <bender-native-inline.h>
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <errno.h>
#include <fenv.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static int restored_flags;
static int last_poll_request;

static int observe_restore(const fenv_t *saved) {
    restored_flags = fetestexcept(FE_ALL_EXCEPT);
    return fesetenv(saved);
}

static int observe_poll_room(BenderNativePollCache *cache, int32_t count) {
    last_poll_request = count;
    return bender_native_poll_room_cached(cache, count);
}

#define BENDER_WPO_UNBOXED_PROBE
#define bender_native_poll_room_cached observe_poll_room
#define fesetenv observe_restore
#include "native.c"
#undef fesetenv
#undef bender_native_poll_room_cached

enum { ARG_COUNT = 5, CALL_POLLS = 2, INITIAL_FLAGS = FE_DIVBYZERO };

typedef enum {
    NORMAL, GROWTH, REPLACE_SQRT, SHORT_C_FRAME, GC_DUE, SAME_OBJECT, OVERLAPPING_DATA
} Mode;

typedef struct {
    const char *name;
    Mode mode;
    double right_initial;
    double right_final;
    double sqrt_store;
    int budget;
    int vm_flags;
    int restored_flags;
    int last_poll_request;
    int commit;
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

static void check_cells(const BenderArray *array, const Bender *expected, int count) {
    assert(array->count == count);
    for (int i = 0; i < count; ++i) {
        if (bender_checktype(expected[i], BENDER_NUMBER) && isnan(bender_unwrap_number(expected[i]))) {
            assert(bender_checktype(array->data[i], BENDER_NUMBER));
            assert(isnan(bender_unwrap_number(array->data[i])));
        } else {
            assert(bender_u64(array->data[i]) == bender_u64(expected[i]));
        }
    }
}

static void test_call(BenderFunction *caller, BenderFunction *leaf, Bender *math_slot,
                      Bender abs_function, const Case *test) {
    fprintf(stderr, "%s\n", test->name);
    BenderFuncDef *def = caller->def;
    const BenderNativeCode *caller_code = def->native_code;
    const BenderNativeCode *leaf_code = leaf->def->native_code;
    assert(caller_code && leaf_code && def->arity == ARG_COUNT && leaf->def->arity == ARG_COUNT);
    assert(def->bytecode_length >= 2);
    uint32_t *const call_pc = def->bytecode + def->bytecode_length - 2;
    const uint32_t word = *call_pc;
    const unsigned dst = (word >> 8) & 0xff;
    const unsigned target = (word >> 16) & 0xff;
    assert((word & 0xff) == JOP_CALL && call_pc[1] == (JOP_RETURN | (dst << 8)));
    assert(dst != target && dst < (unsigned)def->slotcount && target < (unsigned)def->slotcount);

    const int same = test->mode == SAME_OBJECT;
    const int overlap = test->mode == OVERLAPPING_DATA;
    const int index = test->mode == GROWTH ? 3 : 1;
    const Bender untouched = bender_cstringv("untouched array cell");
    const Bender initial_a[] = {bender_wrap_number(7), bender_wrap_number(overlap ? 2 : 40), untouched};
    const Bender initial_b[] = {bender_wrap_number(test->right_initial), untouched};
    BenderArray *a = bender_array_n(initial_a, 3);
    BenderArray *b = same ? a : bender_array_n(initial_b, 2);
    Bender *const owned_b = b->data;
    if (overlap) {
        /* Both headers remain distinct. The VM's final a[1] write must also
         * change b[0], which shares that live cell. Restore ownership later. */
        bender_array_ensure(a, b->capacity + 1, 1);
        b->data = a->data + 1;
    }
    const Bender value_a = bender_wrap_array(a);
    const Bender value_b = bender_wrap_array(b);
    const Bender stored = bender_wrap_number(test->sqrt_store);
    Bender final_a[] = {bender_wrap_number(same ? test->right_final : 14),
                       initial_a[1], untouched, bender_wrap_nil()};
    final_a[index] = stored;
    const Bender final_b[] = {bender_wrap_number(test->right_final), untouched};
    const int final_a_count = test->mode == GROWTH ? 4 : 3;
    check_cells(a, initial_a, 3);
    if (!same) check_cells(b, initial_b, 2);
    Bender *const data_a = a->data, *const data_b = b->data;
    const int capacity_a = a->capacity, capacity_b = b->capacity;

    /* Materialize the caller and pending arguments in their actual orders. */
    const Bender i = bender_wrap_integer(0), j = bender_wrap_integer(index);
    const Bender delta = bender_wrap_integer(same ? 1 : 7);
    const Bender caller_args[] = {value_b, j, value_a, i, delta};
    const Bender call_args[] = {value_a, value_b, i, j, delta};
    BenderFiber *fiber = bender_fiber(caller, 64, ARG_COUNT, caller_args);
    assert(fiber && !fiber->shared_stack && !fiber->native_stack_base);
    const Bender root = bender_wrap_fiber(fiber);
    bender_gcroot(root);
    const int frame_index = fiber->frame, start = fiber->stackstart;
    const int c_frame_capacity = start + leaf->def->slotcount + 2 * BENDER_FRAME_SIZE + 1;
    if (test->commit)
        bender_fiber_setcapacity(fiber, c_frame_capacity);
    else if (test->mode == SHORT_C_FRAME)
        bender_fiber_setcapacity(fiber, c_frame_capacity - 1);
    const int capacity = fiber->capacity;
    assert(capacity >= start + ARG_COUNT);
    BenderStackFrame *const frame = bender_fiber_frame(fiber);
    Bender *const slots = fiber->data + frame_index;
    slots[dst] = bender_wrap_integer(-113);
    slots[target] = bender_wrap_function(leaf);
    memcpy(fiber->data + start, call_args, sizeof call_args);
    fiber->stacktop += ARG_COUNT;
    frame->pc = call_pc;

    BenderStackFrame expected_frame;
    memcpy(&expected_frame, frame, sizeof expected_frame);
    Bender expected_slots[def->slotcount];
    memcpy(expected_slots, slots, sizeof expected_slots);
    if (test->commit) expected_slots[dst] = value_b;

    use_thread_stack(fiber);
    assert(!bender_vm.fiber);
    bender_vm.fiber = fiber;
    const int gc_due = test->mode == GC_DUE;
    if (gc_due)
        bender_vm.next_collection = bender_vm.gc_interval +
                                    bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE;
    const size_t pressure = bender_vm.next_collection;
    const uint64_t major = bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR);
    assert(!!bender_native_gc_due() == gc_due);
    assert(!!bender_native_branch_room(fiber) == !gc_due);

    /* Change an opaque constant in place while the original descriptor and
     * cached shape proof are still valid. Another supported unary primitive
     * has the same ABI, but must not be treated as sqrt. */
    const Bender saved_math = *math_slot;
    if (test->mode == REPLACE_SQRT) {
        *math_slot = abs_function;
        assert(bender_native_inline_ok(fiber, bender_wrap_function(leaf), leaf_code, ARG_COUNT));
    }

    const int32_t quantum = bender_vm.quantum, remaining = bender_vm.quantum_remaining;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = test->budget;
    const uint64_t length_hits = nx_wpo_length_hits, write_hits = nx_wpo_write_hits;
    fenv_t saved;
    assert(!fegetenv(&saved) && !fesetenv(FE_DFL_ENV) && !feraiseexcept(INITIAL_FLAGS));
    assert(fetestexcept(FE_ALL_EXCEPT) == INITIAL_FLAGS);
    restored_flags = last_poll_request = 0;
    const int saved_errno = errno;
    errno = ERANGE;
    uint32_t *pc = frame->pc;
    assert(caller_code->execute(fiber, def, &pc) == BENDER_NATIVE_VM);
    assert(errno == ERANGE);

    /* Inspect the transaction before VM replay can conceal a premature write,
     * depleted poll budget, overwritten stack slot, or leaked FP flags. */
    assert(fetestexcept(FE_ALL_EXCEPT) == (INITIAL_FLAGS | (test->commit ? test->vm_flags : 0)));
    assert(fegetround() == FE_TONEAREST);
    assert(restored_flags == test->restored_flags);
    assert(last_poll_request == test->last_poll_request);
    assert(bender_vm.fiber == fiber);
    assert(bender_vm.quantum == 1);
    assert(bender_vm.quantum_remaining == test->budget - (test->commit ? CALL_POLLS : 0));
    assert(nx_wpo_length_hits == length_hits + test->commit);
    assert(nx_wpo_write_hits == write_hits + test->commit);
    assert(pc == call_pc + test->commit && bender_fiber_frame(fiber) == frame);
    assert(fiber->frame == frame_index && fiber->data + frame_index == slots);
    assert(!memcmp(frame, &expected_frame, sizeof expected_frame));
    assert(fiber->capacity == capacity && fiber->stackstart == start);
    assert(fiber->stacktop == start + (test->commit ? 0 : ARG_COUNT));
    assert(!memcmp(slots, expected_slots, sizeof expected_slots));
    assert(!memcmp(fiber->data + start, call_args, sizeof call_args));
    assert(a->data == data_a && a->capacity == capacity_a);
    assert(b->data == data_b && b->capacity == capacity_b);
    check_cells(a, test->commit ? final_a : initial_a, test->commit ? final_a_count : 3);
    if (!same) check_cells(b, test->commit ? final_b : initial_b, 2);
    assert(bender_vm.next_collection == pressure);
    assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR) == major);

    /* The normal VM must replay at CALL with the same live pool, or return
     * from the next PC with the already-published original receiver. */
    bender_vm.quantum = quantum;
    bender_vm.quantum_remaining = remaining;
    bender_vm.fiber = NULL;
    fiber->native_stack_base = fiber->native_stack = NULL;
    fiber->native_stack_size = 0;
    frame->pc = pc;
    def->native_code = leaf->def->native_code = NULL;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_u64(out) == bender_u64(value_b));
    assert(fetestexcept(FE_ALL_EXCEPT) == (INITIAL_FLAGS | test->vm_flags));
    assert(fegetround() == FE_TONEAREST);
    check_cells(a, final_a, final_a_count);
    if (!same) check_cells(b, final_b, 2);
    if (test->mode == SHORT_C_FRAME) assert(fiber->capacity > capacity);
    assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR) == major + gc_due);
    if (overlap) b->data = owned_b;
    *math_slot = saved_math;
    def->native_code = caller_code;
    leaf->def->native_code = leaf_code;
    assert(!fesetenv(&saved));
    errno = saved_errno;
    bender_gcunroot(root);
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    /* The GC statistics are opt-in even for a real major collection.
     * AI-authored by OpenAI GPT-6.3 Astra. */
    bender_native_work_counters(1);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender functions;
    assert(!bender_dostring(env, argv[1], "wpo-array-multi", &functions));
    bender_gcroot(functions);
    assert(bender_checktype(functions, BENDER_TUPLE));
    BenderTuple f = bender_unwrap_tuple(functions);
    assert(bender_tuple_length(f) == 3);
    BenderFunction *caller = register_function(f[0], &COMBINED_CALLER_CODE);
    BenderFunction *leaf = register_function(f[1], &COMBINED_LEAF_CODE);
    assert(bender_checktype(f[2], BENDER_CFUNCTION));
    assert(bender_native_exact_math_cfun(bender_unwrap_cfunction(f[2])) == 2);
    Bender *math_slot = NULL;
    for (int i = 0; i < leaf->def->constants_length; ++i) {
        Bender *slot = leaf->def->constants + i;
        if (!bender_checktype(*slot, BENDER_CFUNCTION)) continue;
        if (bender_native_exact_math_cfun(bender_unwrap_cfunction(*slot)) != 1) continue;
        assert(!math_slot);
        math_slot = slot;
    }
    assert(math_slot);

    /* These paths exercise the same acyclic leaf. Its first two PUTs stage
     * both receivers before the unary CALL1; the last PUT reads that result.
     * sqrt(2) raises inexact and has a fixed nearest-even binary64 result. */
    const double sqrt_two = 0x1.6a09e667f3bcdp+0;
    const Case cases[] = {
        {.name = "both receivers commit with exact frame room and two polls", .right_initial = 2,
         .right_final = 16, .sqrt_store = 4, .budget = CALL_POLLS + 1,
         .last_poll_request = CALL_POLLS, .commit = 1},
        {.name = "successful inexact sqrt keeps its FP flag", .right_initial = -12,
         .right_final = 2, .sqrt_store = sqrt_two, .budget = CALL_POLLS + 1,
         .last_poll_request = CALL_POLLS, .vm_flags = FE_INEXACT, .commit = 1},
        {.name = "entry poll refuses before any work", .right_initial = 2,
         .right_final = 16, .sqrt_store = 4, .budget = 1, .last_poll_request = 1},
        {.name = "one poll short after inexact sqrt and all staged writes", .right_initial = -12,
         .right_final = 2, .sqrt_store = sqrt_two, .budget = CALL_POLLS,
         .last_poll_request = CALL_POLLS, .vm_flags = FE_INEXACT,
         .restored_flags = INITIAL_FLAGS | FE_INEXACT},
        {.name = "late growth rolls back inexact sqrt and both receivers", .mode = GROWTH,
         .right_initial = -12, .right_final = 2, .sqrt_store = sqrt_two, .budget = 8,
         .last_poll_request = 1, .vm_flags = FE_INEXACT, .restored_flags = INITIAL_FLAGS | FE_INEXACT},
        {.name = "negative sqrt reaches libm only on VM replay", .right_initial = -15,
         .right_final = -1, .sqrt_store = NAN, .budget = 8, .last_poll_request = 1,
         .vm_flags = FE_INVALID, .restored_flags = INITIAL_FLAGS},
        {.name = "live math/abs constant fails the expected sqrt identity", .mode = REPLACE_SQRT,
         .right_initial = 2, .right_final = 16, .sqrt_store = 16, .budget = 8,
         .last_poll_request = 1, .restored_flags = INITIAL_FLAGS},
        {.name = "room for the leaf but one slot short for the nested C frame", .mode = SHORT_C_FRAME,
         .right_initial = 2, .right_final = 16, .sqrt_store = 4, .budget = 8, .last_poll_request = 1},
        {.name = "same receiver must replay with ordered stores", .mode = SAME_OBJECT,
         .right_final = 16, .sqrt_store = 4, .budget = 8, .last_poll_request = 1,
         .restored_flags = INITIAL_FLAGS},
        {.name = "distinct headers with offset backing must replay", .mode = OVERLAPPING_DATA,
         .right_initial = 2, .right_final = 4, .sqrt_store = 4, .budget = 8,
         .last_poll_request = 1, .restored_flags = INITIAL_FLAGS},
        {.name = "pending major GC is deferred to the original VM checkpoint", .mode = GC_DUE,
         .right_initial = 2, .right_final = 16, .sqrt_store = 4, .budget = 8, .last_poll_request = 1},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        test_call(caller, leaf, math_slot, f[2], &cases[i]);
    bender_deinit();
    puts("WPO array math and multiple writers: preserved call state and matched VM replay");
    return 0;
}

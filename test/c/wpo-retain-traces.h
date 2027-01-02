/* Compare every boxed caller slot, the four disjoint arrays, FP flags,
 * polls and recovery PC at the publication boundary. Both copies use
 * the same writer, stack and VM. AI-authored by OpenAI GPT-6.3 Astra. */
typedef struct {
    Bender slots[18], data[4][17];
    int32_t resume, remaining;
    int exceptions;
    uint64_t calls, rotations, updates;
} RotationState;

#if defined(__aarch64__) && defined(__ARM_NEON) && defined(__clang__) && \
    !defined(__AARCH64EB__) && !defined(BENDER_RETAIN_NO_LOOKAHEAD)
#define CHECK_LOOKAHEAD
#include "wpo-retain-lookahead.h"
#endif

static void check_traces(BenderTuple pair) {
    BenderFunction *caller = bender_unwrap_function(pair[0]);
    BenderFunction *leaf = bender_unwrap_function(pair[1]);
    BenderFuncDef *d = caller->def;
    assert(bender_native_register(caller, &CALLER));
    assert(bender_native_register(leaf, &LEAF));
    assert(d->slotcount == 18 && d->bytecode_length == 60 && d->bytecode[18] == 562);
    BenderArray *arrays[4];
    Bender args[5];
    for (int j = 0; j < 4; ++j) {
        arrays[j] = bender_array(17);
        for (int i = 0; i < 17; ++i) bender_array_push(arrays[j], bender_wrap_nil());
        args[j == 3 ? 4 : j] = bender_wrap_array(arrays[j]);
    }
    args[3] = bender_wrap_integer(8);
    BenderFiber *f = bender_fiber(caller, 256, 5, args);
    bender_gcroot(bender_wrap_fiber(f));
    bender_fiber_frame(f)->pc = d->bytecode + 18;
    attach(f);
    bender_vm.quantum = 1;
    bender_vm.quantum_dormant = 0;
    Bender *s = f->data + f->frame;
    unsigned cases = 0, late = 0, capped = 0;
#ifdef CHECK_LOOKAHEAD
    check_lookahead();
#endif
    for (int n = 2; n <= 17; ++n) {
        for (int variant = 0; variant < 18; ++variant) {
            for (int budget = 1; budget <= 257; ++budget) {
                int left = budget == 257 ? 1000000 : budget;
                RotationState states[2];
                memset(states, 0, sizeof states);
                for (int fast = 0; fast < 2; ++fast) {
                    RotationState *result = states + fast;
                    for (int j = 0; j < 4; ++j) arrays[j]->count = n;
                    if (variant == 5) arrays[1]->count = 1;
                    if (variant == 6) arrays[1]->count = 2;
                    if (variant == 7) arrays[2]->count = n - 1;
                    for (int i = 0; i < n; ++i) {
                        arrays[0]->data[i] = bender_wrap_integer(variant == 4 ? n - i - 1 : i);
                        arrays[1]->data[i] = bender_wrap_integer(i <= variant % 4 ? 1 : i + 1);
                        arrays[2]->data[i] = bender_wrap_integer(-10 - i);
                        arrays[3]->data[i] = bender_wrap_integer(-30 - i);
                    }
                    if (variant == 8) arrays[1]->data[1] = bender_wrap_integer(INT32_MIN);
                    if (variant == 9) arrays[1]->data[1] = bender_wrap_number(-0.0);
                    if (variant == 10) arrays[1]->data[1] = bender_wrap_number(1.25);
                    if (variant == 11) arrays[0]->data[1] = bender_wrap_integer(256);
                    if (variant == 12) arrays[1]->data[1] = bender_wrap_integer(INT32_MAX);
                    memcpy(s, args, sizeof args);
                    s[3] = variant == 13 ? bender_wrap_nil() : bender_wrap_integer(n);
                    for (int i = 5; i < 18; ++i) s[i] = bender_wrap_integer(-77);
                    s[5] = s[7] = bender_wrap_integer(0);
                    s[6] = bender_wrap_number(variant == 14 ? -0.0 : 1.0);
                    s[8] = bender_wrap_integer(variant == 15 ? 2 : 1);
                    s[9] = bender_wrap_boolean(variant != 16);
                    if (variant == 17) arrays[1]->data[1] = bender_wrap_integer(-1);
                    BenderNativePollCache cache = BENDER_NATIVE_POLL_CACHE_INIT;
                    bender_vm.quantum_remaining = left;
                    uint64_t calls = nx_retained_calls, rotations = nx_retained_rotations;
                    uint64_t updates = nx_retained_updates, traces = nx_retained_traces;
                    assert(!feclearexcept(FE_ALL_EXCEPT));
                    result->resume = (fast ? TRACE_REGION : control_region)(f, d, s, pair[1], &cache);
                    result->exceptions = fetestexcept(FE_ALL_EXCEPT);
                    result->remaining = bender_vm.quantum_remaining;
                    result->calls = nx_retained_calls - calls;
                    result->rotations = nx_retained_rotations - rotations;
                    result->updates = nx_retained_updates - updates;
                    memcpy(result->slots, s, sizeof result->slots);
                    for (int j = 0; j < 4; ++j)
                        memcpy(result->data[j], arrays[j]->data, n * sizeof(Bender));
                    if (nx_retained_traces > traces) {
                        assert(fast && n <= 16 && left > 64 && variant != 5 && variant != 8 &&
                               variant != 9 && variant != 10 && variant != 11 && variant != 13);
                        if (result->remaining == 1) ++late;
                        if (left == 1000000 && result->resume != 59 && result->calls > 500) ++capped;
                    }
                }
                assert(!memcmp(states, states + 1, sizeof *states));
                ++cases;
            }
        }
    }
#if defined(__aarch64__) && defined(__ARM_NEON) && defined(__clang__) && \
    !defined(__AARCH64EB__) && !defined(BENDER_RETAIN_NO_WINDOW)
    assert(late && capped && nx_retained_traces);
#else
    assert(!nx_retained_traces);
#endif
    printf("PASS composed rotations: %u cases, %llu paths, %u short exits, %u capped\n",
           cases, (unsigned long long)nx_retained_traces, late, capped);
#ifdef CHECK_LOOKAHEAD
    assert(nx_retained_attempts);
#ifdef WRONG_PREDICTION
    assert(!nx_retained_hits);
#else
    assert(nx_retained_hits && nx_retained_hits < nx_retained_attempts);
#endif
#else
    assert(!nx_retained_hits && !nx_retained_attempts);
#endif
    printf("PASS revalidation: %llu attempts, %llu hits\n",
           (unsigned long long)nx_retained_attempts, (unsigned long long)nx_retained_hits);
    assert(!feclearexcept(FE_ALL_EXCEPT));
    f->native_stack = f->native_stack_base = NULL;
    f->native_stack_size = 0;
    bender_vm.fiber = NULL;
    bender_vm.quantum = bender_vm.quantum_remaining = 0;
    bender_gcunroot(bender_wrap_fiber(f));
}

/* AI-authored transaction test for a linked, registered AOT frame. */
#if defined(__linux__)
#define _GNU_SOURCE
#endif
#include "state.h"
#include "fiber.h"
#include <bender-native-gc-gate.h>
#include <assert.h>
#include <fenv.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#define BENDER_NATIVE_RETIRE_CENSUS 1
#include "native.c"

enum Mode {
    TRUE_HIT, FALSE_HIT, LATE_ZERO, BAD_WORD, SHORT_VM, SHORT_NATIVE, PRESSURE,
    RESUMED, BREAKPOINT, TRACE, PENDING, ROUNDING, NO_OWNER, FORCED, STEPPING,
    LATE_NAN, SUBNORMAL, MODE_COUNT
};

static void mapping(BenderFiber *fiber) {
    void *base;
    size_t size;
#ifdef __APPLE__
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

static void run(enum Mode mode) {
    const BenderNativeCode *code = &DIVIDE_CODE;
    assert(code->length == 18 && code->slotcount == 7);
    uint32_t words[18];
    memcpy(words, code->words, sizeof words);
    BenderFuncDef d = {0};
    d.native_code = mode == NO_OWNER ? NULL : code;
    d.bytecode = words;
    d.bytecode_length = code->length;
    d.flags = code->flags;
    d.slotcount = code->slotcount;
    d.arity = d.min_arity = d.max_arity = 3;
    BenderFunction fn = {0};
    fn.def = &d;
    BenderFiber fiber = {0};
    Bender data[2 * BENDER_FRAME_SIZE + 9] = {0};
    fiber.data = data;
    fiber.frame = BENDER_FRAME_SIZE;
    fiber.stackstart = 2 * BENDER_FRAME_SIZE + 7;
    fiber.stacktop = fiber.stackstart + (mode == PENDING);
    fiber.capacity = fiber.maxstack = fiber.stackstart + (mode == SHORT_VM ? 1 : 2);
    if (mode != SHORT_NATIVE) mapping(&fiber);
    BenderStackFrame *frame = bender_fiber_frame(&fiber);
    frame->func = &fn;
    frame->pc = words + (mode == RESUMED);
    Bender *s = data + fiber.frame;
    s[0] = bender_wrap_boolean(mode != FALSE_HIT);
    s[1] = bender_wrap_number(mode == FALSE_HIT ? 0.0 : 1.0);
    s[2] = bender_wrap_number(mode == LATE_ZERO ? 0.0 : 1.0);
    if (mode == LATE_NAN) s[1] = s[2] = bender_wrap_number(INFINITY);
    if (mode == SUBNORMAL) s[1] = bender_wrap_number(0x1.8p-1021);
    for (int i = 3; i < 7; ++i) s[i] = bender_wrap_nil();
    if (mode == BAD_WORD) words[9] ^= 0x80;
    if (mode == BREAKPOINT) fiber.flags |= BENDER_FIBER_BREAKPOINT;
    if (mode == TRACE) fn.gc.flags |= BENDER_FUNCFLAG_TRACE;
    bender_vm.fiber = &fiber;
    bender_vm.native_stepping = mode == STEPPING;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = 1;
    __atomic_store_n(&bender_vm.auto_suspend, 1, __ATOMIC_RELAXED);
    bender_native_force_deopt = mode == FORCED;
    const size_t initial = bender_vm.next_collection;
    if (mode == PRESSURE)
        bender_vm.next_collection = bender_vm.gc_interval +
                                    bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE - 1;
    const size_t before = bender_vm.next_collection;
    const uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    Bender expected[sizeof data / sizeof *data];
    memcpy(expected, data, sizeof data);
    int hit = mode <= FALSE_HIT || mode == SUBNORMAL;
#ifdef EXPECT_GATE_HOOK
    hit = 0;
#endif
    if (hit && mode == TRUE_HIT) expected[fiber.frame + 6] = bender_wrap_number(0x1.5555555555555p-3);
    if (hit && mode == FALSE_HIT) expected[fiber.frame + 6] = bender_wrap_number(-0.0);
    if (hit && mode == SUBNORMAL) expected[fiber.frame + 6] = bender_wrap_number(0x1p-1023);
    fenv_t saved;
    assert(!fegetenv(&saved));
    if (mode == ROUNDING) assert(!fesetround(FE_DOWNWARD));
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    uint32_t *pc = words;
    assert(code->execute(&fiber, &d, &pc) == BENDER_NATIVE_VM);
    assert(fetestexcept(FE_ALL_EXCEPT) == (FE_DIVBYZERO | (hit && mode == TRUE_HIT ? FE_INEXACT : 0)));
    assert(fegetround() == (mode == ROUNDING ? FE_DOWNWARD : FE_TONEAREST));
    assert(!fesetenv(&saved));
    assert(pc == words + (hit ? 17 : 0));
    assert(!memcmp(data, expected, sizeof data));
    assert(bender_vm.quantum_remaining == 1);
    assert(__atomic_load_n(&bender_vm.auto_suspend, __ATOMIC_RELAXED));
    assert(bender_vm.next_collection == before);
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == allocations);
    bender_vm.next_collection = initial;
    bender_vm.fiber = NULL;
    bender_vm.native_stepping = 0;
    bender_native_force_deopt = 0;
    __atomic_store_n(&bender_vm.auto_suspend, 0, __ATOMIC_RELAXED);
}

int main(void) {
    bender_native_work_counters(1);
    assert(!bender_init());
    for (int mode = 0; mode < MODE_COUNT; ++mode) run((enum Mode)mode);
    bender_deinit();
#ifdef EXPECT_GATE_HOOK
    puts("AOT join transaction: instrumented VM retained all checkpoints");
#else
    puts("AOT join transaction: original PC, slots, pending suspension, FP and allocation checks passed");
#endif
    return 0;
}

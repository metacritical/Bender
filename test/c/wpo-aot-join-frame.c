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
#if defined(PROJECT_CODE) && defined(__x86_64__)
#include <xmmintrin.h>
#endif
#define BENDER_NATIVE_RETIRE_CENSUS 1
#include "native.c"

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

#ifdef PROJECT_CODE

typedef struct {
    int standard;
    unsigned mxcsr;
} FPStatus;

static void seed_fp_status(void) {
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
#if defined(__x86_64__)
    /* The C exception mask need not include the denormal operand bit. */
    _mm_setcsr(_mm_getcsr() & ~2u);
#endif
}

static FPStatus fp_status(void) {
    FPStatus status = {fetestexcept(FE_ALL_EXCEPT), 0};
#if defined(__x86_64__)
    status.mxcsr = _mm_getcsr() & 0x3fu;
#endif
    return status;
}

static int hash_calls;

static int32_t count_hash(void *data, size_t length) {
    (void)data;
    (void)length;
    ++hash_calls;
    return 17;
}

static const BenderAbstractType hash_probe = {
    .name = "project-field-hash-probe", .hash = count_hash
};

static void run_project(BenderFunction *fn, int truthy, Bender x, Bender y, int hit) {
    const BenderNativeCode *code = &PROJECT_CODE;
    BenderFuncDef *d = fn->def;
    int return_pc = code->length - 1;
    assert(return_pc == 12 && (d->bytecode[return_pc] & 0xff) == JOP_RETURN);
    unsigned return_slot = d->bytecode[return_pc] >> 8;
    assert(return_slot < (unsigned)d->slotcount);
    Bender args[] = {bender_wrap_boolean(truthy), x, y};
    Bender fields[] = {truthy ? x : bender_wrap_integer(2),
                       truthy ? bender_wrap_integer(1) : y};
    hash_calls = 0;
    BenderFiber *fiber = bender_fiber(fn, 64, 3, args);
    assert(fiber && !fiber->shared_stack && !fiber->native_stack_base);
    bender_gcroot(bender_wrap_fiber(fiber));
    assert(bender_native_register(fn, code));

    Bender *slots = fiber->data + fiber->frame;
    Bender expected[d->slotcount];
    memcpy(expected, slots, sizeof expected);
    if (hit) expected[return_slot] = fields[0];
    int32_t top = fiber->stacktop;
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    assert(top == fiber->stackstart && frame->pc == d->bytecode);
    mapping(fiber);

    fenv_t saved;
    assert(!fegetenv(&saved));
    seed_fp_status();
    /* MKTUP uses this exact tuple constructor and hashes both fields. */
    if (hit) (void)bender_tuple_n(fields, 2);
    FPStatus want = fp_status();
    seed_fp_status();

    bender_vm.fiber = fiber;
    const size_t pressure = bender_vm.next_collection;
    const uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    uint32_t *pc = d->bytecode;
    assert(code->execute(fiber, d, &pc) == BENDER_NATIVE_VM);
    FPStatus got = fp_status();
    assert(got.standard == want.standard && got.mxcsr == want.mxcsr);
    assert(!fesetenv(&saved));
    assert(pc == d->bytecode + (hit ? return_pc : 0));
    assert(frame->pc == d->bytecode && fiber->stacktop == top && fiber->stackstart == top);
    assert(!memcmp(slots, expected, sizeof expected));
    assert(bender_vm.next_collection == pressure);
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == allocations);
    assert(hash_calls == 0);

    /* Resume the same frame from the executor's actual exit PC. Restore the
     * lazy stack state so the VM maps its own stack, and disable native entry
     * so a refused tuple is constructed entirely by the VM. */
    fiber->native_stack_base = fiber->native_stack = NULL;
    fiber->native_stack_size = 0;
    bender_vm.fiber = NULL;
    frame->pc = pc;
    d->native_code = NULL;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_u64(out) == bender_u64(fields[0]));
    assert(hash_calls == (hit ? 0 : 1));
    bender_gcunroot(bender_wrap_fiber(fiber));
}

static void project_fields(void) {
    const BenderNativeCode *code = &PROJECT_CODE;
    BenderFuncDef *d = bender_funcdef_alloc();
    d->arity = code->arity;
    d->min_arity = code->min_arity;
    d->max_arity = code->max_arity;
    d->slotcount = code->slotcount;
    d->flags = code->flags;
    d->bytecode_length = code->length;
    size_t bytes = (size_t)code->length * sizeof(uint32_t);
    d->bytecode = bender_malloc(bytes);
    memcpy(d->bytecode, code->words, bytes);
    BenderFunction *fn = bender_thunk(d);
    bender_gcroot(bender_wrap_function(fn));
    Bender eight = bender_wrap_integer(8);
    Bender key = bender_wrap_abstract(bender_abstract(&hash_probe, 0));
    bender_gcroot(key);
    run_project(fn, 0, eight, bender_wrap_number(0x1p-1074), 1);
    run_project(fn, 1, bender_wrap_number(-0.0), eight, 1);
    run_project(fn, 0, eight, key, 0);
    bender_gcunroot(key);
    bender_gcunroot(bender_wrap_function(fn));
}

#else

enum Mode {
    TRUE_HIT, FALSE_HIT, LATE_ZERO, BAD_WORD, SHORT_VM, SHORT_NATIVE, PRESSURE,
    RESUMED, BREAKPOINT, TRACE, PENDING, ROUNDING, NO_OWNER, FORCED, STEPPING,
    LATE_NAN, SUBNORMAL, MODE_COUNT
};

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

#endif

int main(void) {
    bender_native_work_counters(1);
    assert(!bender_init());
#ifdef PROJECT_CODE
    project_fields();
#else
    for (int mode = 0; mode < MODE_COUNT; ++mode) run((enum Mode)mode);
#endif
    bender_deinit();
#if defined(PROJECT_CODE)
    puts("AOT project-field transaction: tuple FP flags, signed zero and once-only VM hash callback passed");
#elif defined(EXPECT_GATE_HOOK)
    puts("AOT join transaction: instrumented VM retained all checkpoints");
#else
    puts("AOT join transaction: original PC, slots, pending suspension, FP and allocation checks passed");
#endif
    return 0;
}

/* AI-authored differential on linked Stage 1 AOT frame recovery. */
#if TEST_ARM64 && defined(__linux__)
#define _GNU_SOURCE
#endif
#include "state.h"
#include "fiber.h"
#include <assert.h>
#ifndef TEST_I32
#define TEST_I32 0
#endif
#include <fenv.h>
#include <math.h>
#if TEST_ARM64
#include <pthread.h>
#endif
#include <stdio.h>
#include <string.h>
#include <bender-native-inline.h>

/* Disable the independent loop strips so the oracle executes boxed labels.
   The portable body can inject at any poll; physical polls execute inline. */
#if TEST_I32
#define BENDER_NATIVE_SCALAR_STRIPS 0
#endif
#define BENDER_NATIVE_LOOP_STRIPS 0
static int machine_polls, boxed_polls, interrupt_at;

static void suspend_at(int poll) {
    if (poll == interrupt_at)
        __atomic_store_n(&bender_vm.auto_suspend, 1, __ATOMIC_RELAXED);
}

static int machine_poll(const BenderNativePollView *view) {
    assert(view->auto_suspend == &bender_vm.auto_suspend);
    assert(view->quantum == &bender_vm.quantum);
    assert(view->remaining != &bender_vm.quantum_remaining);
    assert(*view->remaining == bender_vm.quantum_remaining - machine_polls);
    suspend_at(++machine_polls);
    return bender_native_view_poll(view);
}

static int boxed_poll(BenderNativePollCache *cache, int condition) {
    if (condition) suspend_at(++boxed_polls);
    return bender_native_poll_cached(cache, condition);
}

#define bender_native_view_poll machine_poll
#define bender_native_poll_cached boxed_poll
#include "native.c"
#undef bender_native_view_poll
#undef bender_native_poll_cached

enum { FRAME_SLOTS = 16, FRAME_WORDS = 16 };
typedef int (*MachineBody)(BenderFiber *, BenderFuncDef *, Bender *, int32_t *);

typedef struct {
    BenderFuncDef def;
    BenderFiber fiber;
    Bender stack[BENDER_FRAME_SIZE + FRAME_SLOTS];
    uint32_t words[FRAME_WORDS];
    uint32_t *pc;
} Frame;

typedef struct {
    Bender slots[FRAME_SLOTS];
    int pc, remaining, flags, suspended;
} Snapshot;

static Bender *slots(Frame *frame) {
    return frame->stack + BENDER_FRAME_SIZE;
}

static void reset_polls(int remaining, int suspend_at_poll) {
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = remaining;
    __atomic_store_n(&bender_vm.auto_suspend, suspend_at_poll == 1, __ATOMIC_RELAXED);
    machine_polls = boxed_polls = 0;
    interrupt_at = suspend_at_poll;
}

#if TEST_ARM64
static void set_probe_stack_bounds(BenderFiber *fiber) {
    /* A spilled leaf checks the active stack mapping before moving SP. This
       direct probe runs on the thread stack instead of a VM-managed stack. */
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
    fiber->native_stack = fiber->native_stack_base = base;
    fiber->native_stack_size = size;
}

static void check_stack_bounds(void) {
    BenderFiber f = {0}, other = {0};
    char mapping[512];
    uintptr_t sp = (uintptr_t)(mapping + 384);
    f.native_stack_base = mapping;
    f.native_stack = mapping + 64;
    f.native_stack_committed = mapping + 128;
    f.native_stack_size = sizeof mapping;
    bender_vm.fiber = &f;
    assert(!bender_native_machine_stack_room(NULL, sp, 1));
    assert(!bender_native_machine_stack_room(&other, sp, 1));
    assert(bender_native_machine_stack_room(&f, sp, 256));
    assert(!bender_native_machine_stack_room(&f, sp, 257));
    assert(!bender_native_machine_stack_room(&f, sp, SIZE_MAX));
    assert(!bender_native_machine_stack_room(&f, sp + 128, 1));
    assert(!bender_native_machine_stack_room(&f, sp - 257, 1));
    f.shared_stack = 1;
    assert(!bender_native_machine_stack_room(&f, sp, 256));
    bender_vm.fiber = NULL;
}
#endif

static void start(Frame *frame, BenderFunction *fn, const BenderNativeCode *code, const double *args,
                  int remaining, int suspend_at_poll, int force_boxed) {
    assert(code->length <= FRAME_WORDS && code->slotcount + BENDER_FRAME_SIZE < FRAME_SLOTS);
    assert(!code->constants_length);
    memset(frame, 0, sizeof *frame);
    memcpy(frame->words, code->words, code->length * sizeof *code->words);
    frame->pc = frame->words;
    frame->def.native_code = code;
    frame->def.bytecode = frame->words;
    frame->def.bytecode_length = code->length;
    frame->def.flags = code->flags;
    frame->def.slotcount = code->slotcount;
    frame->def.arity = code->arity;
    frame->def.min_arity = code->min_arity;
    frame->def.max_arity = code->max_arity;
    fn->def = &frame->def;
    frame->fiber.data = frame->stack;
    frame->fiber.frame = BENDER_FRAME_SIZE;
    frame->fiber.stacktop = frame->fiber.stackstart = 2 * BENDER_FRAME_SIZE + code->slotcount;
    frame->fiber.capacity = frame->fiber.maxstack = BENDER_FRAME_SIZE + FRAME_SLOTS;
#if TEST_ARM64
    set_probe_stack_bounds(&frame->fiber);
#endif
    bender_fiber_frame(&frame->fiber)->func = fn;
    bender_fiber_frame(&frame->fiber)->pc = frame->pc;
    for (int i = 0; i < code->arity; ++i) slots(frame)[i] = bender_wrap_number(args[i]);
    for (int i = code->arity; i < code->slotcount; ++i) slots(frame)[i] = bender_wrap_nil();
    bender_vm.fiber = &frame->fiber;
    bender_native_force_deopt = force_boxed;
    reset_polls(remaining, suspend_at_poll);
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_INVALID));
}

static Snapshot snapshot(Frame *frame, int pc) {
    Snapshot result = {
        .pc = pc,
        .remaining = bender_vm.quantum_remaining,
        .flags = fetestexcept(FE_ALL_EXCEPT),
        .suspended = __atomic_load_n(&bender_vm.auto_suspend, __ATOMIC_RELAXED)
    };
    memcpy(result.slots, slots(frame), frame->def.slotcount * sizeof *result.slots);
    return result;
}

static void compare(Snapshot actual, Snapshot expected, int slotcount) {
    assert(actual.pc == expected.pc);
    assert(actual.remaining == expected.remaining);
    assert(actual.flags == expected.flags);
    assert(actual.suspended == expected.suspended);
    assert(!memcmp(actual.slots, expected.slots, slotcount * sizeof *actual.slots));
}

static Bender return_value(const BenderNativeCode *code, Snapshot state) {
    assert(state.pc == code->length - 1);
    uint32_t word = code->words[state.pc];
    assert((word & 0xff) == JOP_RETURN);
    assert((word >> 8) < (uint32_t) code->slotcount);
    return state.slots[word >> 8];
}

static Snapshot resume_to_ret(Frame *frame, int budget, int polls) {
    const BenderNativeCode *code = frame->def.native_code;
    /* Resume at the unexecuted jump. Its first poll uses the resumed budget. */
    reset_polls(budget, 0);
    assert(code->execute(&frame->fiber, &frame->def, &frame->pc) == BENDER_NATIVE_VM);
    assert(machine_polls == 0 && boxed_polls == polls);
    Snapshot result = snapshot(frame, frame->pc - frame->words);
    assert(result.remaining == budget - polls);
    return result;
}

static void check_interrupt(const BenderNativeCode *code, MachineBody body, const double *args,
                            int iterations, int remaining, int suspend_at_poll, int flags) {
    int expected_polls = suspend_at_poll ? suspend_at_poll : remaining;
    int expected_left = suspend_at_poll ? remaining - (suspend_at_poll - 1) : 0;
    int resume_budget = suspend_at_poll ? expected_left : 19;
    int resume_polls = iterations - (expected_polls - 1);
    int latch = code->length - 2;
    assert(!TEST_ARM64 || TEST_LATE_SUSPEND || suspend_at_poll <= 1);
    assert((code->words[latch] & 0xff) == JOP_JUMP);

    Frame frame;
    BenderFunction fn = {0};
    start(&frame, &fn, code, args, remaining, suspend_at_poll, 1);
    assert(code->execute(&frame.fiber, &frame.def, &frame.pc) == BENDER_NATIVE_INTERRUPT);
    Snapshot interrupted = snapshot(&frame, frame.pc - frame.words);
    assert(machine_polls == 0 && boxed_polls == expected_polls);
    assert(interrupted.pc == latch && interrupted.remaining == expected_left);
    assert(interrupted.flags == flags);
    assert(interrupted.suspended == (suspend_at_poll != 0));
    Snapshot resumed = resume_to_ret(&frame, resume_budget, resume_polls);
    Bender expected = return_value(code, resumed);

    start(&frame, &fn, code, args, remaining, suspend_at_poll, 0);
    int32_t edges = -1;
    int step = body(&frame.fiber, &frame.def, slots(&frame), &edges);
    assert(step == -(latch + 1) && edges == expected_polls);
    assert(machine_polls == (TEST_ARM64 ? 0 : expected_polls) && boxed_polls == 0);
    compare(snapshot(&frame, -step - 1), interrupted, code->slotcount);

    start(&frame, &fn, code, args, remaining, suspend_at_poll, 0);
    assert(code->execute(&frame.fiber, &frame.def, &frame.pc) == BENDER_NATIVE_INTERRUPT);
    assert(machine_polls == (TEST_ARM64 ? 0 : expected_polls) && boxed_polls == 0);
    compare(snapshot(&frame, frame.pc - frame.words), interrupted, code->slotcount);
    compare(resume_to_ret(&frame, resume_budget, resume_polls), resumed, code->slotcount);

    /* The resumed result also agrees bit for bit with an uninterrupted body. */
    start(&frame, &fn, code, args, 19, 0, 0);
    assert(body(&frame.fiber, &frame.def, slots(&frame), &edges) == 1);
    assert(edges == iterations && machine_polls == (TEST_ARM64 ? 0 : iterations) && boxed_polls == 0);
    Snapshot completed = snapshot(&frame, code->length - 1);
    Bender actual = return_value(code, completed);
    assert(completed.flags == resumed.flags && completed.remaining == 19 - iterations);
    assert(!memcmp(&actual, &expected, sizeof actual));
    bender_vm.fiber = NULL;
}

static void check_admission_refusal(void) {
    const BenderNativeCode *code = &EXCHANGE_CODE;
    const double args[] = {5, 29, TEST_I32 ? -7 : -0.0};
    Frame frame;
    BenderFunction fn = {0};
    for (int guard = 0; guard < 4; ++guard) {
        start(&frame, &fn, code, args, 19, 0, 0);
        switch (guard) {
            case 0: frame.words[1] ^= 0x100; break;
            case 1: slots(&frame)[code->arity] = bender_wrap_number(17); break;
            case 2: bender_vm.quantum_remaining = 0; break;
            case 3: assert(!fesetround(FE_DOWNWARD)); break;
        }
        Snapshot initial = snapshot(&frame, 0);
        int rounding = fegetround();
        int32_t edges = -1;
        assert(EXCHANGE_BODY(&frame.fiber, &frame.def, slots(&frame), &edges) == 0);
        assert(machine_polls == 0 && boxed_polls == 0 && edges == -1);
        assert(fegetround() == rounding);
        compare(snapshot(&frame, frame.pc - frame.words), initial, code->slotcount);
        assert(!fesetround(FE_TONEAREST));
    }
    bender_vm.fiber = NULL;
}

static void check_division_fallback(void) {
    const BenderNativeCode *code = &DIVIDE_CODE;
    const double args[] = {5, 10};
    Frame frame;
    BenderFunction fn = {0};
    start(&frame, &fn, code, args, 19, 0, 0);
    Snapshot initial = snapshot(&frame, 0);
    int32_t edges = -1;
    assert(DIVIDE_BODY(&frame.fiber, &frame.def, slots(&frame), &edges) == 0);
    /* Three polls passed and inexact was raised before division by zero. */
    assert(machine_polls == (TEST_ARM64 ? 0 : 3) && boxed_polls == 0 && edges == -1);
    compare(snapshot(&frame, frame.pc - frame.words), initial, code->slotcount);

    start(&frame, &fn, code, args, 19, 0, 1);
    assert(code->execute(&frame.fiber, &frame.def, &frame.pc) == BENDER_NATIVE_VM);
    Snapshot expected = snapshot(&frame, frame.pc - frame.words);
    Bender value = return_value(code, expected);
    assert(isinf(bender_unwrap_number(value)));
    assert(machine_polls == 0 && boxed_polls == 5);
    assert(expected.remaining == 14 && expected.flags == (FE_INVALID | FE_INEXACT | FE_DIVBYZERO));

    start(&frame, &fn, code, args, 19, 0, 0);
    assert(code->execute(&frame.fiber, &frame.def, &frame.pc) == BENDER_NATIVE_VM);
    assert(machine_polls == (TEST_ARM64 ? 0 : 3) && boxed_polls == 5);
    compare(snapshot(&frame, frame.pc - frame.words), expected, code->slotcount);
    bender_vm.fiber = NULL;
}

#if TEST_I32
/* The fourth addition crosses INT32_MAX after three shadow polls. The
   boxed replay must pay for those edges again from the original budget.
   AI-authored by OpenAI GPT-6.2 Sol Fast. */
static void check_i32_overflow(void) {
    const BenderNativeCode *code = &ACCUMULATE_CODE;
    const double args[] = {5, INT32_MAX - 3};
    Frame frame;
    BenderFunction fn = {0};
    start(&frame, &fn, code, args, 19, 0, 0);
    Snapshot initial = snapshot(&frame, 0);
    int32_t edges = -1;
    assert(ACCUMULATE_BODY(&frame.fiber, &frame.def, slots(&frame), &edges) == 0);
    assert(machine_polls == 3 && boxed_polls == 0 && edges == -1);
    assert(bender_fiber_frame(&frame.fiber)->pc == frame.words);
    compare(snapshot(&frame, frame.pc - frame.words), initial, code->slotcount);

    const struct {
        int budget, polls, status;
    } replays[] = {
        {19, 5, BENDER_NATIVE_VM},
        {4, 4, BENDER_NATIVE_INTERRUPT}
    };
    for (size_t i = 0; i < sizeof replays / sizeof *replays; ++i) {
        int budget = replays[i].budget;
        int polls = replays[i].polls;
        int status = replays[i].status;
        start(&frame, &fn, code, args, budget, 0, 1);
        assert(code->execute(&frame.fiber, &frame.def, &frame.pc) == status);
        Snapshot expected = snapshot(&frame, frame.pc - frame.words);
        assert(machine_polls == 0 && boxed_polls == polls);
        assert(expected.remaining == budget - polls && expected.flags == FE_INVALID);
        assert(!expected.suspended);
        if (status == BENDER_NATIVE_VM) {
            Bender value = return_value(code, expected);
            assert(bender_checktype(value, BENDER_NUMBER));
            assert(bender_unwrap_number(value) == (double)INT32_MAX + 7.0);
        } else {
            assert(expected.pc == code->length - 2);
            assert((code->words[expected.pc] & 0xff) == JOP_JUMP);
        }

        start(&frame, &fn, code, args, budget, 0, 0);
        assert(code->execute(&frame.fiber, &frame.def, &frame.pc) == status);
        assert(machine_polls == 3 && boxed_polls == polls);
        compare(snapshot(&frame, frame.pc - frame.words), expected, code->slotcount);
    }
    bender_vm.fiber = NULL;
}

#if defined(__aarch64__)
static const uint64_t fp_flush_to_zero = UINT64_C(1) << 24;

static uint64_t read_fp_control(void) {
    uint64_t value;
    __asm__ volatile("mrs %0, fpcr" : "=r"(value) :: "memory");
    return value;
}

static void write_fp_control(uint64_t value) {
    __asm__ volatile("msr fpcr, %0\n\tisb" :: "r"(value) : "memory");
}
#else
static const uint64_t fp_flush_to_zero = UINT64_C(1) << 15;

static uint64_t read_fp_control(void) {
    uint32_t value;
    __asm__ volatile("stmxcsr %0" : "=m"(value) :: "memory");
    return value;
}

static void write_fp_control(uint64_t value) {
    uint32_t mxcsr = (uint32_t)value;
    __asm__ volatile("ldmxcsr %0" :: "m"(mxcsr) : "memory");
}
#endif

/* Nearest alone is insufficient: refuse flush-to-zero before the first
   shadow poll, without changing the caller's control or sticky flags.
   AI-authored by OpenAI GPT-6.2 Sol Fast. */
static void check_i32_fp_control(void) {
    const BenderNativeCode *code = &ACCUMULATE_CODE;
    const double args[] = {5, 1};
    Frame frame;
    BenderFunction fn = {0};
    start(&frame, &fn, code, args, 19, 0, 0);
    uint64_t saved = read_fp_control();
    write_fp_control(saved | fp_flush_to_zero);
    uint64_t control = read_fp_control();
    /* Some emulators discard writes to this control bit. */
    if (control & fp_flush_to_zero) {
        assert(control == (saved | fp_flush_to_zero));
        assert(fegetround() == FE_TONEAREST);
        Snapshot initial = snapshot(&frame, 0);
        int32_t edges = -1;
        assert(ACCUMULATE_BODY(&frame.fiber, &frame.def, slots(&frame), &edges) == 0);
        assert(machine_polls == 0 && boxed_polls == 0 && edges == -1);
        assert(read_fp_control() == control && fegetround() == FE_TONEAREST);
        compare(snapshot(&frame, frame.pc - frame.words), initial, code->slotcount);
    }
    write_fp_control(saved);
    bender_vm.fiber = NULL;
}
#endif

int main(void) {
    assert(!bender_init());
#if TEST_ARM64
    check_stack_bounds();
#endif
    const double exchange[] = {5, 29, TEST_I32 ? -7 : -0.0};
    const double divide[] = {3, 10};
    /* An armed budget expires after two polls. The late-suspend probe makes
       the flag pending at poll three, before that poll debits the shadow. */
    int suspend_at_poll = (TEST_ARM64 && !TEST_LATE_SUSPEND) ? 1 : 3;
    check_interrupt(&EXCHANGE_CODE, EXCHANGE_BODY, exchange, 5, 2, 0, FE_INVALID);
    check_interrupt(&EXCHANGE_CODE, EXCHANGE_BODY, exchange, 5, 13, suspend_at_poll, FE_INVALID);
    check_interrupt(&DIVIDE_CODE, DIVIDE_BODY, divide, 3, 2, 0, FE_INVALID | FE_INEXACT);
    check_interrupt(&DIVIDE_CODE, DIVIDE_BODY, divide, 3, 13, suspend_at_poll, FE_INVALID | FE_INEXACT);
#ifdef DOUBLE_CODE
    /* Compare the original multiplication's flags, slots and resumed bits
       with the lowered addition. AI-authored by OpenAI GPT-6.3 Astra. */
    const double inputs[] = {-0.0, 0.0, 0x1p-1074, -0x1p-1022, 0x1.fffffffffffffp+1023,
                             -0x1.fffffffffffffp+1023, INFINITY, -INFINITY, 1.25};
    for (unsigned i = 0; i < sizeof inputs / sizeof *inputs; i++) {
        const double args[] = {5, inputs[i]};
        int flags = FE_INVALID;
        if (isfinite(inputs[i]) && fabs(inputs[i]) > 0x1p1023) flags |= FE_OVERFLOW | FE_INEXACT;
        check_interrupt(&DOUBLE_CODE, DOUBLE_BODY, args, 5, 2, 0, flags);
        check_interrupt(&DOUBLE_CODE, DOUBLE_BODY, args, 5, 13, suspend_at_poll, flags);
    }
#endif
    check_admission_refusal();
    check_division_fallback();
#if TEST_I32
    check_i32_overflow();
    check_i32_fp_control();
#endif
    bender_deinit();
    const char *mode = TEST_LATE_SUSPEND ? "physical AArch64 with late suspend" :
                       TEST_ARM64 ? "physical AArch64" : "portable";
    printf("Stage 1 AOT live recovery (%s): frame, PC, FP flags, quantum, resume and fallback match\n", mode);
    return 0;
}

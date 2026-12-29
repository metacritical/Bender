/* AI-authored transaction checks for the generated boxed mixed LEN sites. */
#if defined(__linux__)
#define _GNU_SOURCE
#endif
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include <bender-native-inline.h>
#include <bender-native-gc-gate.h>
#include <assert.h>
#include <fenv.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#if defined(__x86_64__)
#include <xmmintrin.h>
#endif

/* Inject a pending suspend at the second poll-room check, after the leaf
 * returned. Observe the flags immediately before a real FP rollback. */
static int suspend_late;
static int room_checks;
static int restores;
static int before_restore;

static int observe_room(BenderNativePollCache *cache, int32_t n) {
    if (++room_checks == 2 && suspend_late)
        __atomic_store_n(&bender_vm.auto_suspend, 1, __ATOMIC_RELAXED);
    return bender_native_poll_room_cached(cache, n);
}

static int observe_restore(const fenv_t *env) {
    ++restores;
    before_restore = fetestexcept(FE_ALL_EXCEPT);
    return fesetenv(env);
}

#define BENDER_NATIVE_RETIRE_CENSUS 1
#define BENDER_WPO_UNBOXED_PROBE
#define bender_native_poll_room_cached observe_room
#define fesetenv observe_restore
#include "native.c"
#undef fesetenv
#undef bender_native_poll_room_cached

typedef struct {
    const char *name;
    const BenderNativeCode *code;
    const uint64_t *retired;
    BenderFunction *caller;
    BenderFunction *callee;
    BenderFunction *other;
    int fused;
} CallSite;

typedef enum {
    HIT, EARLY_POLL, LATE_POLL, LATE_ZERO, GC_DUE, WRONG_DESCRIPTOR, ROUNDING,
    SUBNORMAL_POLL, SNAN_ARGUMENT, SUBNORMAL_UNUSED,
} Mode;

static BenderFunction *get_function(Bender value) {
    assert(bender_checktype(value, BENDER_FUNCTION));
    return bender_unwrap_function(value);
}

static void register_code(BenderFunction *fn, const BenderNativeCode *code) {
    if (bender_native_register(fn, code)) return;
    BenderFuncDef *d = fn->def;
    fprintf(stderr, "%s: live/emitted length %d/%d, slots %d/%d, flags %#x/%#x\n",
            (const char *)d->name, d->bytecode_length, code->length, d->slotcount, code->slotcount,
            d->flags, code->flags);
    for (int i = 0; i < d->bytecode_length && i < code->length; ++i)
        fprintf(stderr, "PC %d: %#x/%#x\n", i, d->bytecode[i], code->words[i]);
    assert(0 && "generated descriptor refused");
}

/* Execute a real fiber's boxed frame on this thread's stack. Give the native
 * stack guard that mapping only until the VM takes over the same fiber. */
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

static int denormal_flag(void) {
#if defined(__x86_64__)
    /* MXCSR.DE is not in x86's FE_ALL_EXCEPT. */
    return (_mm_getcsr() & 2u) != 0;
#else
    return 0;
#endif
}

static void run(const CallSite *site, const char *label, Mode mode, int length,
                double divisor, double result, int vm_flags) {
    fprintf(stderr, "%s/%s\n", site->name, label);
    const int hit = mode == HIT || mode == SUBNORMAL_UNUSED;
    const int rollback = mode == LATE_ZERO || mode == LATE_POLL;
    const int rounding = mode == ROUNDING ? FE_UPWARD : FE_TONEAREST;
    const int initial_flags = mode == SNAN_ARGUMENT ? FE_DIVBYZERO : FE_INVALID;
    const int pending = site->fused ? 0 : 3;
    BenderFunction *callee = mode == WRONG_DESCRIPTOR ? site->other : site->callee;
    BenderFuncDef *d = site->caller->def;
    assert(d->native_code == site->code && callee->def->native_code);

    /* Enter at the real call PC with the state after its load and, for CALL,
     * after the pushes. CALL1 still reads its argument from the caller slot. */
    int k = d->bytecode_length - 2;
    uint32_t word = d->bytecode[k];
    assert((word & 0xff) == (site->fused ? JOP_CALL_1 : JOP_CALL));
    assert((d->bytecode[k + 1] & 0xff) == JOP_RETURN);
    unsigned dst = (word >> 8) & 0xff;
    unsigned target = (word >> 16) & 0xff;
    assert(dst == d->bytecode[k + 1] >> 8);
    assert(dst != target && dst >= (unsigned)d->arity);
    if (site->fused) assert((word >> 24) == 0);

    BenderArray *array = bender_array(length);
    for (int i = 0; i < length; ++i) bender_array_push(array, bender_wrap_nil());
    const int untaken = mode == SUBNORMAL_POLL || mode == SNAN_ARGUMENT || mode == SUBNORMAL_UNUSED;
    Bender args[] = {bender_wrap_array(array), bender_wrap_number(divisor),
                     bender_wrap_boolean(!untaken)};
    if (mode == SNAN_ARGUMENT) args[1] = bender_nanbox_from_bits(UINT64_C(0x7ff0000000000001));
    BenderFiber *fiber = bender_fiber(site->caller, 64, site->fused ? 1 : 3, args);
    assert(fiber && !fiber->shared_stack && !fiber->native_stack_base);
    Bender root = bender_wrap_fiber(fiber);
    bender_gcroot(root);
    Bender *slots = fiber->data + fiber->frame;
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    const Bender sentinel = bender_wrap_integer(-113);
    slots[dst] = sentinel;
    slots[target] = bender_wrap_function(callee);
    const int32_t frame_index = fiber->frame;
    const int32_t start = fiber->stackstart;
    for (int i = 0; i < 3; ++i) fiber->data[start + i] = pending ? args[i] : sentinel;
    fiber->stacktop += pending;
    frame->pc = d->bytecode + k;
    Bender expected[d->slotcount];
    memcpy(expected, slots, sizeof expected);
    if (hit) expected[dst] = bender_wrap_number(result);
    uint64_t retired[d->bytecode_length];
    memcpy(retired, site->retired, sizeof retired);
    uint64_t hits = nx_wpo_length_hits;
    use_thread_stack(fiber);
    assert(!bender_vm.fiber);
    bender_vm.fiber = fiber;

    if (mode == GC_DUE)
        bender_vm.next_collection = bender_vm.gc_interval +
                                    bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE;
    const size_t pressure = bender_vm.next_collection;
    const uint64_t major = bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR);
    assert(!!bender_native_gc_due() == (mode == GC_DUE));
    assert(!!bender_native_branch_room(fiber) == (mode != GC_DUE));

    const int32_t quantum = bender_vm.quantum;
    const int32_t remaining = bender_vm.quantum_remaining;
    const int early_poll = mode == EARLY_POLL || mode == SUBNORMAL_POLL;
    const int32_t budget = early_poll ? 1 : 9;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = budget;
    assert(!__atomic_load_n(&bender_vm.auto_suspend, __ATOMIC_RELAXED));
    room_checks = restores = before_restore = 0;
    suspend_late = mode == LATE_POLL;

    fenv_t saved;
    assert(!fegetenv(&saved) && !fesetenv(FE_DFL_ENV) && !fesetround(rounding));
    assert(!feraiseexcept(initial_flags));
    assert(fetestexcept(FE_ALL_EXCEPT) == initial_flags && !denormal_flag());
    uint32_t *pc = frame->pc;
    assert(site->code->execute(fiber, d, &pc) == BENDER_NATIVE_VM);
    /* Replay can re-raise new flags, so inspect the original call exit first. */
    assert(fetestexcept(FE_ALL_EXCEPT) == (initial_flags | (hit ? vm_flags : 0)));
    assert(!denormal_flag() && fegetround() == rounding);
    if (hit || suspend_late) assert(room_checks == 2);
    if (early_poll || mode == LATE_ZERO) assert(room_checks == 1);
    assert(restores == rollback);
    if (rollback) assert(before_restore == (initial_flags | FE_INEXACT));
    assert(pc == d->bytecode + k + hit && frame->pc == d->bytecode + k);
    assert(bender_fiber_frame(fiber) == frame && frame->func == site->caller);
    assert(fiber->frame == frame_index && fiber->data + frame_index == slots);
    assert(fiber->stackstart == start && fiber->stacktop == start + (hit ? 0 : pending));
    assert(!memcmp(slots, expected, sizeof expected));
    for (int i = 0; i < 3; ++i)
        assert(bender_u64(fiber->data[start + i]) == bender_u64(pending ? args[i] : sentinel));
    assert(bender_vm.quantum_remaining == budget - hit);
    assert(nx_wpo_length_hits == hits + hit);
    for (int i = 0; i < d->bytecode_length; ++i)
        assert(site->retired[i] == retired[i] + (i == k ? hit : 0));
    assert(bender_vm.next_collection == pressure);
    assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR) == major);

    /* Commit the executor's exit PC as the VM dispatcher would. Replay from
     * that PC with both descriptors detached, using the original arguments. */
    assert(!!__atomic_load_n(&bender_vm.auto_suspend, __ATOMIC_RELAXED) == suspend_late);
    __atomic_store_n(&bender_vm.auto_suspend, 0, __ATOMIC_RELAXED);
    bender_vm.quantum = quantum;
    bender_vm.quantum_remaining = remaining;
    bender_vm.fiber = NULL;
    fiber->native_stack_base = fiber->native_stack = NULL;
    fiber->native_stack_size = 0;
    frame->pc = pc;
    const BenderNativeCode *callee_code = callee->def->native_code;
    d->native_code = callee->def->native_code = NULL;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_u64(out) == bender_u64(bender_wrap_number(result)));
    assert(fetestexcept(FE_ALL_EXCEPT) == (initial_flags | vm_flags));
    assert(!denormal_flag() && fegetround() == rounding);
    assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR) == major + (mode == GC_DUE));
    assert(!d->native_code && !callee->def->native_code);
    d->native_code = site->code;
    callee->def->native_code = callee_code;
    assert(!fesetenv(&saved));
    bender_gcunroot(root);
}

static void test_site(const CallSite *site) {
    const double rounded = 0x1.5555555555555p-1;
    const double upward = 0x1.5555555555556p-1;
    run(site, "hit", HIT, 2, 1, rounded, FE_INEXACT);
    run(site, "negative-zero-result", HIT, 0, -1, -0.0, 0);
    run(site, "early-poll", EARLY_POLL, 2, 1, rounded, FE_INEXACT);
    run(site, "late-poll", LATE_POLL, 2, 1, rounded, FE_INEXACT);
    run(site, "late-zero-divisor", LATE_ZERO, 1, -0.0, site->fused ? INFINITY : -INFINITY,
        FE_INEXACT | FE_DIVBYZERO);
    run(site, "due-gc", GC_DUE, 2, 1, rounded, FE_INEXACT);
    run(site, "wrong-descriptor", WRONG_DESCRIPTOR, 2, 1, site->fused ? 6 : 7, 0);
    run(site, "nondefault-rounding", ROUNDING, 2, 1, upward, FE_INEXACT);
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    bender_native_work_counters(1);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender functions;
    assert(!bender_dostring(env, argv[1], "wpo-length-guard", &functions));
    bender_gcroot(functions);
    assert(bender_checktype(functions, BENDER_TUPLE));
    BenderTuple fns = bender_unwrap_tuple(functions);
    assert(bender_tuple_length(fns) == 6);

    CallSite call = {"CALL", &CALL_CODE, CALL_RETIRED, get_function(fns[0]),
                     get_function(fns[2]), get_function(fns[4]), 0};
    CallSite call1 = {"CALL1", &CALL1_CODE, CALL1_RETIRED, get_function(fns[1]),
                      get_function(fns[3]), get_function(fns[5]), 1};
    register_code(call.caller, call.code);
    register_code(call1.caller, call1.code);
    register_code(call.callee, &MIXED_CODE);
    register_code(call1.callee, &UNARY_CODE);
    register_code(call.other, &OTHER_MIXED_CODE);
    register_code(call1.other, &OTHER_UNARY_CODE);

    test_site(&call);
    test_site(&call1);
    const double subnormal = 0x0.08p-1022;
    const double rounded = 0x1.5555555555555p-1;
    run(&call, "subnormal-before-poll", SUBNORMAL_POLL, 2, subnormal, rounded, FE_INEXACT);
    run(&call, "snan-unused-argument", SNAN_ARGUMENT, 2, 0, rounded, FE_INEXACT);
    run(&call, "subnormal-unused-argument", SUBNORMAL_UNUSED, 2, subnormal, rounded, FE_INEXACT);
    bender_deinit();
    puts("WPO length guard: boxed CALL/CALL1 recovery, GC, polls and FP state passed");
    return 0;
}

/* AI-authored transaction and VM replay checks for linked pair-count frames. */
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
#if defined(__x86_64__)
#include <xmmintrin.h>
#endif
#define BENDER_NATIVE_RETIRE_CENSUS 1
#include "native.c"

typedef struct {
    const BenderNativeCode *code;
    int (*body)(BenderFiber *, BenderFuncDef *, Bender *);
    unsigned length_pc, return_pc;
} Pair;

static const Pair count = {&COUNT_CODE, COUNT_BODY, 2, 3};
static const Pair observe = {&OBSERVE_CODE, OBSERVE_BODY, 2, 5};
static const Pair sum = {&SUM_CODE, SUM_BODY, 4, 6};

enum Mode { NORMAL, PRESSURE, CHECKPOINT, PENDING_INTERRUPT, FORCED, ROUNDING, INTERIOR,
            CHANGED_WORD, SHORT_NATIVE, SHORT_VM, STEPPING };

static size_t major_threshold(void) {
    return bender_vm.gc_interval + bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE;
}

#ifdef PAIR_COUNT_CHECKPOINT
static BenderFiber *checkpoint_fiber;
static unsigned checkpoint_phases;
static uint64_t checkpoint_collections;

void pair_count_checkpoint(BenderFiber *fiber, int stage, int phase) {
    if (fiber != checkpoint_fiber || stage != 0) return;
    assert((unsigned)phase == checkpoint_phases);
    ++checkpoint_phases;
    assert(fiber->stacktop == fiber->stackstart + 2);
    const Bender *args = fiber->data + fiber->stackstart;
    assert(bender_unwrap_integer(args[0]) == INT32_MIN);
    assert(bender_unwrap_integer(args[1]) == INT32_MAX);
    const uint64_t collections = bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR);
    if (!phase) {
        checkpoint_collections = collections;
        bender_vm.next_collection = major_threshold();
    } else {
        assert(collections == checkpoint_collections + 1);
    }
}
#endif

typedef struct {
    int flags;
    unsigned denormal;
} FPStatus;

static FPStatus fp_status(void) {
    FPStatus status = {fetestexcept(FE_ALL_EXCEPT), 0};
#if defined(__x86_64__)
    /* The C exception mask need not include the denormal operand bit. */
    status.denormal = _mm_getcsr() & 2u;
#endif
    return status;
}

static void same_fp(FPStatus expected) {
    FPStatus got = fp_status();
    assert(got.flags == expected.flags && got.denormal == expected.denormal);
}

static void seed_fp(void) {
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
#if defined(__x86_64__)
    _mm_setcsr(_mm_getcsr() & ~2u);
#endif
}

static int hash_calls;

static int32_t hash_probe(void *data, size_t length) {
    (void)data;
    (void)length;
    ++hash_calls;
    return 17;
}

static const BenderAbstractType hash_type = {
    .name = "pair-count-hash-probe", .hash = hash_probe
};

static void map_test_stack(BenderFiber *fiber) {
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

static BenderFunction *make_function(const Pair *pair) {
    const BenderNativeCode *code = pair->code;
    assert(code->arity == 2 && code->length == (int32_t)pair->return_pc + 1);
    assert((code->words[0] & 0xff) == JOP_PUSH_2);
    assert((code->words[1] & 0xff) == JOP_MAKE_TUPLE);
    assert((code->words[pair->length_pc] & 0xff) == JOP_LENGTH);
    assert((code->words[pair->return_pc] & 0xff) == JOP_RETURN);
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
    return bender_thunk(d);
}

static void check(const Pair *pair, BenderFunction *fn, enum Mode mode,
                  Bender x, Bender y, int hit, int vm_hashes) {
    BenderFuncDef *d = fn->def;
    Bender args[] = {x, y};
    fenv_t saved;
    assert(!fegetenv(&saved));
    const int rounding = mode == ROUNDING ? FE_DOWNWARD : FE_TONEAREST;
    assert(!fesetround(rounding));

    /* Run the same original words from PC 0 with no registered executor. */
    assert(!d->native_code);
    BenderFiber *baseline = bender_fiber(fn, 64, 2, args);
    assert(baseline);
    Bender want;
    hash_calls = 0;
    seed_fp();
    assert(bender_continue(baseline, bender_wrap_nil(), &want) == BENDER_SIGNAL_OK);
    FPStatus vm_fp = fp_status();
    assert(hash_calls == vm_hashes);

    BenderFiber *fiber = bender_fiber(fn, 64, 2, args);
    assert(fiber && !fiber->shared_stack && !fiber->native_stack_base);
    bender_gcroot(bender_wrap_fiber(fiber));
    assert(bender_native_register(fn, pair->code));
    map_test_stack(fiber);
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    Bender *slots = fiber->data + fiber->frame;
    Bender expected[d->slotcount];
    memcpy(expected, slots, sizeof expected);
    unsigned return_slot = d->bytecode[pair->return_pc] >> 8;
    assert(return_slot < (unsigned)d->slotcount);
    if (hit) expected[return_slot] = want;
    int32_t top = fiber->stacktop;
    assert(top == fiber->stackstart && top + 2 <= fiber->capacity && frame->pc == d->bytecode);
    fiber->data[top] = bender_wrap_false();
    fiber->data[top + 1] = bender_wrap_true();

    if (mode == INTERIOR) frame->pc = d->bytecode + pair->length_pc;
    if (mode == CHANGED_WORD) d->bytecode[pair->length_pc] ^= UINT32_C(0x100);
    BenderStackFrame snapshot;
    memcpy(&snapshot, frame, sizeof snapshot);

    bender_vm.fiber = fiber;
    if (mode == PRESSURE) bender_vm.next_collection = major_threshold() - 1;
    if (mode == CHECKPOINT) assert(bender_native_machine_enter_ok(fiber));
    if (mode == PENDING_INTERRUPT) bender_interpreter_interrupt(NULL);
    const int32_t maxstack = fiber->maxstack;
    if (mode == SHORT_VM) fiber->maxstack = top + 1;
    if (mode == SHORT_NATIVE) fiber->native_stack_size = 1;
    bender_vm.native_stepping = mode == STEPPING;
    bender_native_force_deopt = mode == FORCED;
    const size_t pressure = bender_vm.next_collection;
    const uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    const uint64_t collections = bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR);
    const int32_t quantum = bender_vm.quantum_remaining;

    hash_calls = 0;
    seed_fp();
    FPStatus sticky = fp_status();
    uint32_t *pc = d->bytecode;
    if (mode == INTERIOR || mode == CHANGED_WORD) {
        /* Exercise the body guard directly, independent of registry validation. */
        assert(!pair->body(fiber, d, slots));
    } else {
        assert(pair->code->execute(fiber, d, &pc) == BENDER_NATIVE_VM);
    }
    same_fp(hit ? vm_fp : sticky);
    assert(fegetround() == rounding);
    assert(pc == d->bytecode + (hit ? pair->return_pc : 0));
    assert(!memcmp(frame, &snapshot, sizeof snapshot));
    assert(!memcmp(slots, expected, sizeof expected));
    assert(fiber->stacktop == top && fiber->stackstart == top);
    assert(bender_u64(fiber->data[top]) == bender_u64(bender_wrap_false()));
    assert(bender_u64(fiber->data[top + 1]) == bender_u64(bender_wrap_true()));
    assert(bender_vm.quantum_remaining == quantum);
    assert(bender_vm.next_collection == pressure);
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == allocations);
    assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR) == collections && hash_calls == 0);
    if (mode == PENDING_INTERRUPT) {
        /* The prefix contains no interrupt poll, so it must leave it pending. */
        assert(bender_atomic_load_relaxed(&bender_vm.auto_suspend) == 1);
        bender_interpreter_interrupt_handled(NULL);
    }

    if (mode == CHANGED_WORD) d->bytecode[pair->length_pc] = pair->code->words[pair->length_pc];
    bender_native_force_deopt = 0;
    bender_vm.native_stepping = 0;
    fiber->maxstack = maxstack;
    bender_vm.fiber = NULL;
    fiber->native_stack_base = fiber->native_stack = NULL;
    fiber->native_stack_size = 0;
    frame->pc = pc;
    d->native_code = NULL;
    Bender got;
#ifdef PAIR_COUNT_CHECKPOINT
    assert(mode == CHECKPOINT);
    checkpoint_fiber = fiber;
#endif
    assert(bender_continue(fiber, bender_wrap_nil(), &got) == BENDER_SIGNAL_OK);
#ifdef PAIR_COUNT_CHECKPOINT
    checkpoint_fiber = NULL;
    assert(checkpoint_phases == 2);
#endif
    same_fp(vm_fp);
    assert(bender_u64(got) == bender_u64(want));
    assert(hash_calls == (hit ? 0 : vm_hashes));
    if (mode == PRESSURE)
        assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR) > collections);
    assert(!fesetenv(&saved));
    bender_gcunroot(bender_wrap_fiber(fiber));
}

int main(void) {
    bender_native_work_counters(1);
    assert(!bender_init());
    BenderFunction *count_fn = make_function(&count);
    bender_gcroot(bender_wrap_function(count_fn));
    BenderFunction *observe_fn = make_function(&observe);
    bender_gcroot(bender_wrap_function(observe_fn));
    BenderFunction *sum_fn = make_function(&sum);
    bender_gcroot(bender_wrap_function(sum_fn));
    Bender key = bender_wrap_abstract(bender_abstract(&hash_type, 0));
    bender_gcroot(key);
    bender_collect();

    Bender lo = bender_wrap_integer(INT32_MIN), hi = bender_wrap_integer(INT32_MAX);
#ifdef PAIR_COUNT_CHECKPOINT
    check(&count, count_fn, CHECKPOINT, lo, hi, 0, 0);
#else
    Bender one = bender_wrap_integer(1), zero = bender_wrap_number(-0.0);
    check(&count, count_fn, NORMAL, lo, hi, 1, 0);
    check(&count, count_fn, PENDING_INTERRUPT, zero, one, 1, 0);
    check(&observe, observe_fn, NORMAL, one, zero, 1, 0);
    check(&sum, sum_fn, NORMAL, hi, lo, 1, 0);
    check(&count, count_fn, NORMAL, bender_wrap_number(1.5), one, 0, 0);
    check(&count, count_fn, NORMAL, one, bender_wrap_number(0x1p-1074), 0, 0);
    check(&count, count_fn, NORMAL, bender_wrap_number(-2147483649.0), one, 0, 0);
    check(&count, count_fn, NORMAL, one, bender_wrap_number(2147483648.0), 0, 0);
    check(&count, count_fn, NORMAL, one, bender_wrap_number(INFINITY), 0, 0);
    check(&count, count_fn, NORMAL, bender_nanbox_from_bits(UINT64_C(0x7ff0000000000001)), one, 0, 0);
    check(&count, count_fn, NORMAL, one, bender_wrap_number(NAN), 0, 0);
    check(&count, count_fn, NORMAL, one, key, 0, 1);
    check(&observe, observe_fn, NORMAL, key, zero, 0, 1);
    check(&sum, sum_fn, NORMAL, one, key, 0, 1);
    check(&count, count_fn, ROUNDING, zero, one, 0, 0);
    check(&count, count_fn, FORCED, one, one, 0, 0);
    check(&count, count_fn, INTERIOR, one, one, 0, 0);
    check(&count, count_fn, CHANGED_WORD, one, one, 0, 0);
    check(&count, count_fn, PRESSURE, one, one, 0, 0);
    check(&sum, sum_fn, SHORT_NATIVE, one, one, 0, 0);
    check(&observe, observe_fn, SHORT_VM, one, zero, 0, 0);
    check(&count, count_fn, STEPPING, one, one, 0, 0);
#endif

    bender_gcunroot(key);
    bender_gcunroot(bender_wrap_function(sum_fn));
    bender_gcunroot(bender_wrap_function(observe_fn));
    bender_gcunroot(bender_wrap_function(count_fn));
    bender_deinit();
#ifdef PAIR_COUNT_CHECKPOINT
    puts("pair-count frame: checkpoint hook refusal and VM PUSH2 collection passed");
#else
    puts("pair-count frame: exact slots, FP state, GC headroom and VM replay passed");
#endif
    return 0;
}

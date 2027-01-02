/* Compare the integer and scalar bodies, debit and interruption behavior
 * against a VM thunk and explicit counts. AI-authored by OpenAI GPT-6.3 Astra. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <bender.h>

static int entered, samples, interrupt_at;
static int sample(volatile BenderAtomicInt *p) {
    return ++samples == interrupt_at || __atomic_load_n(p, __ATOMIC_RELAXED);
}
#include "bounded-helpers.h"

typedef int (*Body)(BenderFunction *, const Bender *, Bender *, int64_t *,
                    int64_t, const BenderNativeHelperGate *);
typedef struct {
    BenderFunction *fn;
    Body fast, scalar;
    int room;
} Pair;
static volatile BenderAtomicInt pending;
static BenderNativeHelperGate gate;
static unsigned comparisons, interruptions, fallbacks;

static uint64_t fpsr(void) {
    uint64_t status;
    __asm__ volatile("mrs %0, fpsr" : "=r"(status) :: "memory");
    return status;
}

static void reset(void) {
    samples = entered = interrupt_at = 0;
    __asm__ volatile("msr fpsr, %0" :: "r"((uint64_t)2) : "memory");
}

static BenderFunction *thunk(int argc, int slots, const uint32_t *words, size_t bytes) {
    BenderFuncDef *def = bender_funcdef_alloc();
    def->arity = def->min_arity = def->max_arity = argc;
    def->slotcount = slots;
    def->bytecode_length = bytes / sizeof(*words);
    def->bytecode = bender_malloc(bytes);
    memcpy(def->bytecode, words, bytes);
    assert(!bender_verify(def));
    BenderFunction *fn = bender_thunk(def);
    bender_gcroot(bender_wrap_function(fn));
    return fn;
}

#define PAIR(name, room) {thunk(name##_argc, name##_slots, name##_words, sizeof name##_words), \
                          name, name##_scalar, room}

/* Scalar misses retain their own FP effects, even when the scalar deopts. */
static void fallback(Pair p, Bender x, Bender y, int room) {
    Bender args[] = {x, y};
    Bender a = bender_wrap_nil(), b = a;
    int64_t left = 7, right = 7;
    reset();
    int expected = p.scalar(p.fn, args, &a, &left, 7 + room, &gate);
    uint64_t flags = fpsr();
    reset();
    assert(p.fast(p.fn, args, &b, &right, 7 + room, &gate) == expected);
    assert(!entered && !samples && flags == fpsr());
    assert(left == right && bender_u64(a) == bender_u64(b));
    if (!expected) assert(right == 7 && bender_checktype(b, BENDER_NIL));
    ++fallbacks;
}

static void check(Pair p, int x, int y, int needed) {
    Bender args[] = {bender_wrap_integer(x), bender_wrap_integer(y)};
    Bender result, oracle;
    BenderFiber *fiber = NULL;
    BenderSignal sig = bender_pcall(p.fn, p.fn->def->arity, args, &oracle, &fiber);
    while (sig == BENDER_SIGNAL_INTERRUPT)
        sig = bender_continue(fiber, bender_wrap_nil(), &oracle);
    assert(sig == BENDER_SIGNAL_OK);
    assert(needed <= p.room);
    for (int exact = 0; exact < 2; ++exact) {
        int64_t np = 7;
        int room = exact ? needed : p.room;
        reset();
        assert(p.fast(p.fn, args, &result, &np, 7 + room, &gate));
        assert(fpsr() == 2 && np == 7 + needed);
        assert(entered == (room == p.room) && samples == (entered ? needed : 0));
        assert(bender_u64(result) == bender_u64(oracle));
        ++comparisons;
    }
    if (!needed) return;
    int64_t np = 7;
    result = bender_wrap_nil();
    reset();
    assert(!p.fast(p.fn, args, &result, &np, 6 + needed, &gate));
    assert(np == 7 && !entered && !samples && bender_checktype(result, BENDER_NIL));
    for (int i = 1; i <= needed; i += needed <= 128 ? 1 : needed - 1) {
        reset();
        interrupt_at = i;
        assert(!p.fast(p.fn, args, &result, &np, INT32_MAX, &gate));
        assert(np == 7 && entered == 1 && samples == i && fpsr() == 2);
        assert(bender_checktype(result, BENDER_NIL));
        ++interruptions;
    }
}

int main(void) {
    assert(!bender_init());
    gate.view.auto_suspend = &pending;
    Pair a = PAIR(seek, 1398059), b = PAIR(past, 11585), c = PAIR(square, 46340);
    for (int x = 0; x < 4096; ++x) {
        int n = x % 197, i = 1;
        while (i < n && x % i != 2) i += 3;
        check(a, x, n, (i - 1) / 3);
        i = 2;
        while (i * i <= x && n % i) i += 4;
        check(b, x, n, (i - 2) / 4);
        i = 1;
        while (i * i <= x) ++i;
        check(c, x, 0, i - 1);
    }
    check(a, 0, 4194176, 1398059);
    check(b, INT32_MAX, 1, 11585);
    check(c, INT32_MAX, 0, 46340);
    Bender n = bender_wrap_integer(41);
    Bender invalid[] = {bender_wrap_nil(), bender_wrap_true(), bender_wrap_integer(-1),
        bender_wrap_number(-0.0), bender_wrap_number(0.25), bender_wrap_number(2147483648.0),
        bender_wrap_number(0x1p-1074), bender_wrap_number(INFINITY), bender_wrap_number(-INFINITY),
        bender_nanbox_from_bits(UINT64_C(0x7ff8000000000001)),
        bender_nanbox_from_bits(UINT64_C(0x7ff0000000000001))};
    for (unsigned i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        fallback(a, invalid[i], n, a.room);
        fallback(b, n, invalid[i], b.room);
    }
    fallback(a, bender_wrap_integer(4194177), n, a.room);
    fallback(a, n, n, a.room - 1);
    gate.view.auto_suspend = NULL;
    fallback(a, n, n, a.room);
    gate.view.auto_suspend = &pending;
    __atomic_store_n(&pending, 1, __ATOMIC_RELAXED);
    reset();
    Bender args[] = {n, n}, out = bender_wrap_nil();
    int64_t np = 1;
    assert(!a.fast(a.fn, args, &out, &np, INT32_MAX, &gate));
    assert(entered && samples == 1 && np == 1 && bender_checktype(out, BENDER_NIL));
    __atomic_store_n(&pending, 0, __ATOMIC_RELAXED);
    for (uint64_t mode = 1; mode <= 3; ++mode) {
        __asm__ volatile("msr fpcr, %0" :: "r"(mode << 22) : "memory");
        fallback(a, n, n, a.room);
    }
    __asm__ volatile("msr fpcr, xzr" ::: "memory");
    bender_deinit();
    printf("PASS %u VM comparisons, %u interrupted latches, %u scalar controls\n",
           comparisons, interruptions, fallbacks);
}

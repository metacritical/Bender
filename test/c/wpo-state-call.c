/* Exercise the generated transaction directly, before any fallback can
 * hide a premature store, poll or FP exception.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#if defined(__linux__)
#define _GNU_SOURCE
#endif
#include <bender.h>
#include <bender-native-gc-gate.h>
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "native.c"

static void attach_stack(BenderFiber *f) {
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
    assert(!f->shared_stack && !f->native_stack_base && !bender_vm.fiber);
    f->native_stack_base = f->native_stack = base;
    f->native_stack_size = size;
    bender_vm.fiber = f;
}

static void miss(BenderFiber *f, Bender callee, Bender *seed) {
    Bender saved = *seed, result = bender_wrap_integer(-73);
    uint64_t edges = bender_vm.native_continuations;
    int32_t room = bender_vm.quantum_remaining;
    int flags = fetestexcept(FE_ALL_EXCEPT);
    assert(!STATE_CALL(f, callee, &result));
    assert(edges == bender_vm.native_continuations);
    assert(saved.u64 == seed->u64 && result.u64 == bender_wrap_integer(-73).u64);
    assert(room == bender_vm.quantum_remaining && flags == fetestexcept(FE_ALL_EXCEPT));
}

static void hit(BenderFiber *f, Bender callee, Bender *cell, unsigned seed) {
    Bender result = bender_wrap_nil();
    uint64_t edges = bender_vm.native_continuations;
    *cell = bender_wrap_number((double)seed);
    bender_vm.quantum_remaining = 2;
    assert(STATE_CALL(f, callee, &result));
    assert(bender_vm.native_continuations == edges + 1);
    assert(bender_vm.quantum_remaining == 1);
    double residue = fmod((double)seed * 3877 + 29573, 139968);
    assert(cell->u64 == bender_wrap_number(residue).u64);
    assert(result.u64 == bender_wrap_number(residue / 139968).u64);
}

/* One outer call, one producer, two unary calls per visited element,
 * one poll per backedge and one indexed tail. Refusal at every shorter
 * budget must leave both the result and the argument stack replayable.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#ifdef STATE_CHAIN
static void chains(BenderFiber *f, Bender consumer, Bender receiver, Bender chars, Bender *cells) {
    BenderArray *a = bender_unwrap_array(receiver);
    Bender *args = f->data + f->stackstart;
    assert(f->stacktop == f->stackstart && f->stackstart + 2 < f->capacity);
    args[0] = receiver;
    args[1] = chars;
    f->stacktop += 2;
    double next = fmod(42.0 * 3877.0 + 29573.0, 139968.0);
    double fraction = next / 139968.0;
    for (int i = 0; i <= 4; ++i) {
        int cost = i < 4 ? 3 * i + 5 : 3 * i + 3;
        for (int k = 0; k < 4; ++k) a->data[k] = bender_wrap_number(k < i ? fraction : 1.0);
        for (int budget = 0; budget <= cost + 1; ++budget) {
            cells[4] = bender_wrap_integer(42);
            Bender dst = bender_wrap_integer(-3);
            bender_vm.quantum_remaining = budget;
            uint64_t edges = bender_vm.native_continuations;
            assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
            int before = fetestexcept(FE_ALL_EXCEPT);
            int ok = STATE_CHAIN(f, consumer, &dst);
            assert(ok == (budget > cost));
            assert(bender_vm.quantum_remaining == budget - ok * cost);
            assert(bender_vm.native_continuations == edges + 2 * ok);
            assert(bender_unwrap_number(cells[4]) == (ok ? next : 42.0));
            assert(bender_unwrap_number(dst) == (ok ? "abcd"[i < 4 ? i : 3] : -3));
            assert(f->stacktop == f->stackstart + 2);
            assert(args[0].u64 == receiver.u64 && args[1].u64 == chars.u64);
            if (!ok) assert(before == fetestexcept(FE_ALL_EXCEPT));
        }
    }
    cells[4] = bender_wrap_integer(42);
    Bender sentry = bender_wrap_false(), saved = cells[5];
    bender_vm.quantum_remaining = 100;
    BenderFunction *outer = bender_unwrap_function(consumer);
    Bender original = outer->def->constants[0];
    for (int i = 0; i < 9; ++i) {
        int32_t limit = f->maxstack;
        Bender *data = a->data;
        if (i == 0) a->data[3].u64 = UINT64_C(0x7ff0000000000001);
        if (i == 1) cells[5] = bender_wrap_nil();
        if (i == 2) a->data = cells + 1;
        if (i == 3) f->maxstack = f->stacktop + 3;
        if (i == 4) bender_vm.auto_suspend = 1;
        if (i == 5) args[1] = bender_wrap_nil();
        if (i == 6) outer->gc.flags |= BENDER_FUNCFLAG_TRACE;
        if (i == 7) outer->def->constants[0] = bender_wrap_nil();
        if (i == 8) outer->def->native_code = NULL;
        assert(!feclearexcept(FE_ALL_EXCEPT));
        assert(!STATE_CHAIN(f, consumer, &sentry));
        assert(!fetestexcept(FE_ALL_EXCEPT));
        assert(bender_vm.quantum_remaining == 100 && bender_unwrap_number(cells[4]) == 42);
        assert(sentry.u64 == bender_wrap_false().u64);
        cells[5] = saved;
        a->data = data;
        a->data[3] = bender_wrap_number(fraction);
        f->maxstack = limit;
        bender_vm.auto_suspend = 0;
        args[1] = chars;
        outer->gc.flags &= ~BENDER_FUNCFLAG_TRACE;
        outer->def->constants[0] = original;
        outer->def->native_code = &CHAIN_CODE;
    }
    int32_t limit = f->maxstack;
    f->maxstack = f->stackstart + CHAIN_CODE.slotcount + STATE_CODE.slotcount + 2 * BENDER_FRAME_SIZE;
    --f->maxstack;
    assert(!STATE_CHAIN(f, consumer, &sentry));
    ++f->maxstack;
    assert(STATE_CHAIN(f, consumer, &sentry));
    f->maxstack = limit;
    f->stacktop -= 2;
    puts("PASS state chain: ties, exhaustion, late refusals, FP status and exact poll budgets");
}
#endif

#ifdef STATE_REPEAT
#include "wpo-state-repeat.h"
#endif

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
#ifdef STATE_REPEAT
    repeat_tests(env);
#endif
    Bender objects;
    assert(!bender_dostring(env,
        "(do (def factory (fn [unused modulus factor bias]"
        " (var seed 42) (defn gen-random []"
        " (set seed (% (+ (* seed factor) bias) modulus))"
        " (/ (* 1.0 seed) modulus))"
        " (defn select-char [cum chars] (def r (gen-random)) (var i 0) (def n (length cum))"
        " (while (and (< i n) (not (< r (cum i)))) (++ i))"
        " (if (= i n) (chars (- n 1)) (chars i)))"
        " [gen-random select-char]))"
        " (def pair (factory nil 139968 3877 29573))"
        " [factory (pair 0) ((factory nil 139968 3877 29573) 0) (pair 1) @[0 0 0 0] \"abcd\"])",
        "state-test", &objects));
    bender_gcroot(objects);
    BenderTuple all = bender_unwrap_tuple(objects);
    BenderFunction *factory = bender_unwrap_function(all[0]);
    BenderFunction *first = bender_unwrap_function(all[1]);
    BenderFunction *other = bender_unwrap_function(all[2]);
    assert(first != other && first->def == other->def);
    assert(bender_native_register(first, &STATE_CODE));
#ifdef STATE_CHAIN
    assert(bender_native_register(bender_unwrap_function(all[3]), &CHAIN_CODE));
#endif
    Bender args[] = {bender_wrap_nil(), bender_wrap_integer(139968),
                     bender_wrap_integer(3877), bender_wrap_integer(29573)};
    BenderFiber *f = bender_fiber(factory, 128, 4, args);
    bender_gcroot(bender_wrap_fiber(f));
    int32_t outer = f->frame;
    assert(!bender_fiber_funcframe(f, first));
    BenderStackFrame *owner = (BenderStackFrame *)(f->data + outer - BENDER_FRAME_SIZE);
    attach_stack(f);
    BenderFuncEnv *closure = first->envs[0];
    assert(!closure->offset && closure->length == factory->def->slotcount && closure->length > 4);
    Bender *v = closure->as.values;
    Bender *seed = &v[4];
    bender_vm.quantum = 1;
    assert(!fesetenv(FE_DFL_ENV));
#ifdef STATE_CHAIN
    assert(v[5].u64 == all[1].u64);
    chains(f, all[3], all[4], all[5], v);
#endif
    for (unsigned i = 0; i < 139968; ++i) hit(f, all[1], seed, i);
    Bender saved = *seed;
    hit(f, all[2], other->envs[0]->as.values + 4, 873);
    assert(saved.u64 == seed->u64);
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    miss(f, all[1], seed); /* one poll short after staging */
    bender_vm.quantum_remaining = 2;
    bender_vm.auto_suspend = 1;
    miss(f, all[1], seed);
    bender_vm.auto_suspend = 0;
    miss(f, all[0], seed);
    miss(f, bender_wrap_nil(), seed);
    seed->u64 = UINT64_C(0x7ff0000000000001);
    miss(f, all[1], seed);
    *seed = bender_wrap_number(-0.0);
    miss(f, all[1], seed);
    *seed = bender_wrap_number(UINT32_MAX);
    miss(f, all[1], seed);
    *seed = bender_wrap_integer(42);
    v[1] = bender_wrap_number(17);
#if TEST_CARRY == 2
    /* Without literal substitution, use the new live divisor. */
    Bender live_result;
    assert(STATE_CALL(f, all[1], &live_result));
    double live_seed = fmod(42 * 3877 + 29573, 17);
    assert(seed->u64 == bender_wrap_number(live_seed).u64);
    assert(live_result.u64 == bender_wrap_number(live_seed / 17).u64);
    *seed = bender_wrap_integer(42);
    bender_vm.quantum_remaining = 2;
#else
    miss(f, all[1], seed);
#endif
    v[1] = args[1];
    v[2] = bender_wrap_nil();
    miss(f, all[1], seed);
    v[2] = args[2];
    assert(!fesetround(FE_DOWNWARD));
    miss(f, all[1], seed);
    assert(!fesetround(FE_TONEAREST));
    bender_vm.profile_table = env;
    miss(f, all[1], seed);
    bender_vm.profile_table = NULL;
    bender_vm.native_stepping = 1;
    miss(f, all[1], seed);
    bender_vm.native_stepping = 0;
    f->flags |= BENDER_FIBER_BREAKPOINT;
    miss(f, all[1], seed);
    f->flags &= ~BENDER_FIBER_BREAKPOINT;
    first->gc.flags |= BENDER_FUNCFLAG_TRACE;
    miss(f, all[1], seed);
    first->gc.flags &= ~BENDER_FUNCFLAG_TRACE;
    f->stacktop++;
    miss(f, all[1], seed);
    f->stacktop--;
    size_t pressure = bender_vm.next_collection;
    bender_vm.next_collection = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE;
    assert(bender_native_gc_due());
    miss(f, all[1], seed);
    bender_vm.next_collection = pressure;
    first->def->native_code = NULL;
    miss(f, all[1], seed);
    first->def->native_code = &STATE_CODE;
    uint32_t *word = first->def->bytecode + 13, original = *word;
    hit(f, all[1], seed, 42);
    *seed = bender_wrap_integer(42);
    bender_vm.quantum_remaining = 2;
    assert(first->def->native_inline_epoch == bender_vm.native_code_epoch + 1);
    ++bender_vm.native_epoch; /* A resume invalidates only the entry proof. */
    *word = JOP_RETURN_NIL;
    miss(f, all[1], seed);
    assert(first->def->native_inline_epoch == 0);
    *word = original;
    hit(f, all[1], seed, 42);
    *seed = bender_wrap_integer(42);
    bender_vm.quantum_remaining = 2;
    bender_native_invalidate();
    *word = JOP_RETURN_NIL;
    miss(f, all[1], seed);
    *word = original;
    bender_native_invalidate();
    /* The caller cannot be the storage owner. Only an exact live ancestor
     * with a matching environment can receive the numeric store. */
    closure->as.values = f->data;
    miss(f, all[1], seed);
    closure->as.fiber = f;
    closure->offset = -outer;
    miss(f, all[1], seed);
    closure->offset = f->frame;
    miss(f, all[1], seed);
    closure->offset = outer;
    miss(f, all[1], seed);
    owner->env = closure;
    hit(f, all[1], f->data + outer + 4, 42);
    assert(seed->u64 == bender_wrap_integer(42).u64);
    owner->env = NULL;
    closure->offset = 0;
    closure->as.values = v;
    hit(f, all[1], seed, 42);
    f->native_stack = f->native_stack_base = NULL;
    f->native_stack_size = 0;
    bender_vm.fiber = NULL;
    bender_deinit();
    puts("PASS captured call: exact period, detached and attached state, refusal and poll accounting");
    return 0;
}

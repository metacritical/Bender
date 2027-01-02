/* Inspect the published banks and resume state before replay can overwrite
 * them. AI-authored by OpenAI GPT-6.3 Astra. */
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
#include <stdlib.h>
#include <string.h>
#ifdef REFUSE_VIEW
/* Exercise an older runtime which leaves the requested view untouched.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#include <bender-native-poll.h>
static unsigned refused_views;
#define bender_native_poll_view(version, size, out) (++refused_views, 0)
#endif
#include "native.c"

static void attach(BenderFiber *f) {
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
    assert(!f->shared_stack && !f->native_stack && !bender_vm.fiber);
    f->native_stack = f->native_stack_base = base;
    f->native_stack_size = size;
    bender_vm.fiber = f;
}

static void check(BenderTuple pair, int budget, double next, int calls, int resume, int overlap) {
    BenderFunction *caller = bender_unwrap_function(pair[0]);
    BenderFunction *leaf = bender_unwrap_function(pair[1]);
    BenderFuncDef *d = caller->def;
    assert(bender_native_register(caller, &CALLER));
    assert(bender_native_register(leaf, &LEAF));
    assert(d->slotcount == 9 && d->bytecode_length == 12);
    uint32_t call = d->bytecode[6];
    unsigned result = (call >> 8) & 255, callee = call >> 16;
    assert((call & 255) == JOP_CALL && result == 8 && callee == 7);
    const uint32_t layout[] = {
        JOP_LOAD_INTEGER | (4u << 8), JOP_LOAD_INTEGER | (5u << 8),
        JOP_LESS_THAN | 0x02050600u, JOP_JUMP_IF_NOT | 0x00080600u,
        JOP_PUSH_2 | 0x00010000u, JOP_LOAD_UPVALUE | (callee << 8),
        call, JOP_ADD | 0x00040400u | (result << 24),
        JOP_PUT_INDEX | 0x00030100u, JOP_ADD_IMMEDIATE | 0x01050500u,
        JOP_JUMP | 0xfffff800u, JOP_RETURN | (4u << 8)
    };
    assert(!memcmp(layout, d->bytecode, sizeof layout));
    BenderArray *src = bender_array(16), *dst = bender_array(8);
    Bender args[] = {bender_wrap_array(dst), bender_wrap_array(src),
                     bender_wrap_integer(17), bender_wrap_number(next)};
    for (int i = 0; i < 3; ++i) {
        bender_array_push(src, bender_wrap_integer(9 + i));
        bender_array_push(dst, bender_wrap_integer(-9 - i));
    }
    BenderFiber *f = bender_fiber(caller, 256, 4, args);
    bender_gcroot(bender_wrap_fiber(f));
    bender_gcroot(args[0]);
    bender_gcroot(args[1]);
    Bender *owned = dst->data;
    src->data[3] = bender_wrap_integer(64);
    if (overlap == 1) dst->data = src->data + 1;
    if (overlap == 2) dst->data = f->data + f->frame + 4;
    Bender *s = f->data + f->frame;
    BenderFuncEnv *env = caller->envs[0];
    assert(!env->offset && env->length > 0);
    Bender *saved = env->as.values;
    BenderStackFrame *frame = bender_fiber_frame(f);
    int start = f->stackstart;
    Bender *original_source = src->data;
    if (overlap == 4) bender_array_push(src, bender_wrap_number(0.5));
    if (overlap == 5) {
        src->data = f->data + start + 2;
        memcpy(src->data, original_source, 3 * sizeof(Bender));
    }
    Bender sentinels[] = {bender_wrap_integer(722), bender_wrap_integer(723)};
    if (overlap == 3) {
        env->as.values = f->data + start;
        sentinels[0] = pair[1];
    }
    memcpy(f->data + start, sentinels, sizeof sentinels);
    s[4] = s[5] = bender_wrap_integer(0);
    s[6] = bender_wrap_true();
    s[7] = s[8] = bender_wrap_integer(-77);
    Bender expected[9];
    memcpy(expected, s, sizeof expected);
    uint32_t *pc = frame->pc = d->bytecode + 4;
    attach(f);
    bender_vm.quantum = 1;
    bender_vm.quantum_dormant = 0;
    bender_vm.quantum_remaining = budget;
    assert(!fesetenv(FE_DFL_ENV) && !feraiseexcept(FE_DIVBYZERO));
    uint64_t regions = nx_retained_regions, committed = nx_retained_calls;
    uint64_t edges = bender_vm.native_continuations;
    BenderNativeStep step = CALLER.execute(f, d, &pc);
    int flags = fetestexcept(FE_ALL_EXCEPT);
    assert(flags == FE_DIVBYZERO && step == BENDER_NATIVE_VM);
    assert(nx_retained_regions == regions + !overlap && nx_retained_calls == committed + calls);
    assert(bender_vm.native_continuations == edges + calls);
    assert(pc == d->bytecode + resume && frame->pc == d->bytecode + 4);
    /* Three array reads, three backedges, two result reads, one CALL.
     * The caller's jump costs one more unless that is the refusal PC. */
    int charged = calls * 10 - (resume == 10 || resume == 8);
    assert(bender_vm.quantum_remaining == budget - charged);
    assert(f->stacktop == start && f->stackstart == start && bender_fiber_frame(f) == frame);
    assert(!memcmp(f->data + start, sentinels, sizeof sentinels));
    int stores = calls - (resume == 8);
    if (calls) {
        expected[4] = bender_wrap_number(10 + (calls - 1) * (next + 1));
        expected[5] = bender_wrap_integer(stores);
        expected[callee] = pair[1];
        expected[result] = bender_wrap_number(calls == 1 ? 10 : next + 1);
    }
    assert(!memcmp(s, expected, sizeof expected));
    for (int i = 0; i < 3; ++i) {
        double from = !i && stores ? next : 9 + i;
        double to = calls ? (!i ? (calls == 1 ? 10 : next + 1) : 9 + i) : -9 - i;
        if (overlap == 1) to = i == 2 ? 64 : 10 + i;
        assert(src->data[i].u64 == bender_wrap_number(from).u64);
        if (overlap != 2) assert(dst->data[i].u64 == bender_wrap_number(to).u64);
    }
    if (overlap == 4 || overlap == 5) {
        /* Re-enter after a real push and load. A cold refusal must not
         * admit a second writer with weaker frame or decode checks. */
        memcpy(f->data + start, args, 2 * sizeof(Bender));
        f->stacktop += 2;
        s[callee] = pair[1];
        pc = frame->pc = d->bytecode + 6;
        assert(CALLER.execute(f, d, &pc) == BENDER_NATIVE_VM);
        assert(pc == d->bytecode + 6 && f->stacktop == start + 2);
        assert(nx_retained_calls == committed && bender_vm.native_continuations == edges);
        assert(bender_vm.quantum_remaining == budget);
        assert(dst->data[0].u64 == bender_wrap_integer(-9).u64);
        assert(!memcmp(f->data + start, args, 2 * sizeof(Bender)));
    }
    src->data = original_source;
    dst->data = owned;
    env->as.values = saved;
    f->native_stack_base = f->native_stack = NULL;
    f->native_stack_size = 0;
    bender_vm.fiber = NULL;
    bender_vm.quantum = 0;
    bender_vm.quantum_remaining = 0;
    /* The overlapping layouts above are synthetic and already restored.
     * For real layouts resume with no native executors, then compare to
     * an independent interpreter run from the function entry. */
    if (!overlap) {
        frame->pc = pc;
        d->native_code = leaf->def->native_code = NULL;
        Bender resumed, control;
        assert(bender_continue(f, bender_wrap_nil(), &resumed) == BENDER_SIGNAL_OK);
        BenderArray *a = bender_array(3), *b = bender_array(3);
        for (int i = 0; i < 3; ++i) {
            bender_array_push(a, bender_wrap_integer(-9 - i));
            bender_array_push(b, bender_wrap_integer(9 + i));
        }
        Bender argv[] = {bender_wrap_array(a), bender_wrap_array(b), args[2], args[3]};
        BenderFiber *vm = bender_fiber(caller, 256, 4, argv);
        bender_gcroot(bender_wrap_fiber(vm));
        bender_gcroot(argv[0]);
        bender_gcroot(argv[1]);
        assert(bender_continue(vm, bender_wrap_nil(), &control) == BENDER_SIGNAL_OK);
        assert(resumed.u64 == control.u64 && a->count == dst->count && b->count == src->count);
        assert(!memcmp(a->data, dst->data, 3 * sizeof(Bender)));
        assert(!memcmp(b->data, src->data, 3 * sizeof(Bender)));
        bender_gcunroot(argv[0]);
        bender_gcunroot(argv[1]);
        bender_gcunroot(bender_wrap_fiber(vm));
        d->native_code = &CALLER;
        leaf->def->native_code = &LEAF;
    }
    bender_gcunroot(args[0]);
    bender_gcunroot(args[1]);
    bender_gcunroot(bender_wrap_fiber(f));
}

#ifdef INDICES
/* Resume a second caller with a guarded live-in used by an indexed load
 * that overwrites its own key. Compare every slot before VM replay.
 * AI-authored by OpenAI GPT-6.3 Astra. */
static void indices(BenderTuple pair, double key, int budget, int at, int calls, int ticks) {
    BenderFunction *caller = bender_unwrap_function(pair[0]);
    BenderFunction *leaf = bender_unwrap_function(pair[1]);
    BenderFuncDef *d = caller->def;
    assert(bender_native_register(caller, &CALLER));
    assert(bender_native_register(leaf, &LEAF));
    const uint32_t layout[] = {
        1067, 197915, 1579, 33949475, 1115934, 65586, 2093, 526645, 151258118,
        330020, 198942, 17106183, 540, 17106181, 4278520098u, 264478, 50661412,
        133150, 83952980, 17171973, 4294962972u, 1027
    };
    assert(d->slotcount == 10 && d->bytecode_length == 22);
    assert(!memcmp(d->bytecode, layout, sizeof layout));
    BenderArray *src = bender_array(3), *dst = bender_array(3);
    for (int i = 0; i < 3; ++i) {
        bender_array_push(src, bender_wrap_integer(9 + i));
        bender_array_push(dst, bender_wrap_integer(-9 - i));
    }
    Bender args[] = {bender_wrap_array(dst), bender_wrap_array(src),
                     bender_wrap_integer(2), bender_wrap_number(key)};
    BenderFiber *f = bender_fiber(caller, 256, 4, args);
    bender_gcroot(bender_wrap_fiber(f));
    bender_gcroot(args[0]);
    bender_gcroot(args[1]);
    Bender *s = f->data + f->frame;
    BenderStackFrame *frame = bender_fiber_frame(f);
    s[4] = s[6] = bender_wrap_integer(0);
    s[5] = args[3];
    s[7] = bender_wrap_true();
    s[8] = s[9] = bender_wrap_integer(-77);
    Bender expected[10];
    memcpy(expected, s, sizeof expected);
    uint32_t *pc = frame->pc = d->bytecode + 5;
    attach(f);
    bender_vm.quantum = 1;
    bender_vm.quantum_dormant = 0;
    bender_vm.quantum_remaining = budget;
    assert(!fesetenv(FE_DFL_ENV) && !feraiseexcept(FE_DIVBYZERO));
    uint64_t before = nx_retained_calls;
    assert(CALLER.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    assert(nx_retained_calls == before + calls);
    assert(pc == d->bytecode + at && frame->pc == d->bytecode + 5);
    assert(f->stacktop == f->stackstart && bender_vm.quantum_remaining == budget - ticks);
    if (calls) {
        expected[4] = bender_wrap_integer(calls * 10);
        expected[8] = pair[1];
        expected[9] = bender_wrap_boolean(key < 0);
        if (at == 18 || at == 20) {
            expected[5] = bender_wrap_integer(at == 18 ? 1 : 10);
            expected[6] = bender_wrap_integer(at == 18 ? 0 : 1);
            expected[8] = expected[9] = bender_wrap_true();
        }
    }
    assert(!memcmp(s, expected, sizeof expected));
    for (int i = 0; i < 3; ++i) {
        assert(src->data[i].u64 == bender_wrap_integer(9 + i).u64);
        assert(dst->data[i].u64 == bender_wrap_integer(calls ? (i ? 9 + i : 10) : -9 - i).u64);
    }
    f->native_stack = f->native_stack_base = NULL;
    f->native_stack_size = 0;
    bender_vm.fiber = NULL;
    bender_vm.quantum = bender_vm.quantum_remaining = 0;
    frame->pc = pc;
    d->native_code = leaf->def->native_code = NULL;
    Bender resumed;
    assert(bender_continue(f, bender_wrap_nil(), &resumed) == BENDER_SIGNAL_OK);
    assert(resumed.u64 == bender_wrap_integer(20).u64);
    for (int i = 0; i < 3; ++i) {
        assert(src->data[i].u64 == bender_wrap_integer(9 + i).u64);
        assert(dst->data[i].u64 == bender_wrap_integer(i ? 9 + i : 10).u64);
    }
    d->native_code = &CALLER;
    leaf->def->native_code = &LEAF;
    bender_gcunroot(args[0]);
    bender_gcunroot(args[1]);
    bender_gcunroot(bender_wrap_fiber(f));
}
#endif

#ifdef INTERVAL
/* The first writer commits nine polls, then each shift needs one read
 * and one backedge. Stop after the guard or just before either poll.
 * Use distinct lengths so dst can require growth while src remains valid.
 * AI-authored by OpenAI GPT-6.3 Astra. */
static void interval(BenderTuple pair, int limit, int budget, int at, int stores,
                     int nsrc, int interrupt) {
    BenderFunction *caller = bender_unwrap_function(pair[0]);
    BenderFunction *leaf = bender_unwrap_function(pair[1]);
    BenderFuncDef *d = caller->def;
    assert(bender_native_register(caller, &CALLER));
    assert(bender_native_register(leaf, &LEAF));
    const uint32_t layout[] = {
        811, 1067, 197931, 84149795, 1246750, 65586, 1837, 460853, 134415110, 2347,
        34146339, 395294, 17368837, 117508692, 168362044, 17369349, 4294965788u,
        133156, 198686, 67371, 117571644, 17040389, 4294962460u, 771
    };
    assert(d->slotcount == 11 && d->bytecode_length == 24);
    assert(!memcmp(d->bytecode, layout, sizeof layout));
    BenderArray *dst = bender_array(3), *src = bender_array(5);
    for (int i = 0; i < 3; ++i) bender_array_push(dst, bender_wrap_integer(-9));
    for (int i = 0; i < nsrc; ++i) bender_array_push(src, bender_wrap_integer(9 + 3 * i));
    Bender args[] = {bender_wrap_array(dst), bender_wrap_array(src), bender_wrap_integer(limit)};
    BenderFiber *f = bender_fiber(caller, 256, 3, args);
    bender_gcroot(bender_wrap_fiber(f));
    bender_gcroot(args[0]);
    bender_gcroot(args[1]);
    Bender *s = f->data + f->frame;
    BenderStackFrame *frame = bender_fiber_frame(f);
    s[3] = bender_wrap_integer(0);
    s[4] = bender_wrap_integer(interrupt ? 2 : 0);
    s[5] = bender_wrap_integer(3);
    s[6] = bender_wrap_true();
    for (int i = 7; i < 11; ++i) s[i] = bender_wrap_integer(-77);
    Bender expected[11];
    memcpy(expected, s, sizeof expected);
    uint32_t *pc = frame->pc = d->bytecode + 5;
    attach(f);
    bender_vm.quantum = 1;
    bender_vm.quantum_dormant = 0;
    bender_vm.quantum_remaining = budget;
    uint64_t before = nx_retained_calls;
    uint64_t shifts = nx_retained_shifts;
    assert(CALLER.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(nx_retained_calls == before + 1);
    assert(nx_retained_shifts == shifts + (at == 22));
    assert(pc == d->bytecode + at && frame->pc == d->bytecode + 5);
    assert(f->stacktop == f->stackstart && bender_fiber_frame(f) == frame);
    assert(bender_vm.quantum_remaining == budget - 9 - 2 * stores + (at == 16));
    expected[3] = bender_wrap_integer(10);
    expected[7] = at == 10 ? pair[1] : bender_wrap_integer(stores + (at == 13));
    expected[8] = at == 10 ? expected[3] : bender_wrap_boolean(at != 22);
    if (at == 22) expected[4] = bender_wrap_integer(interrupt ? 3 : 1);
    expected[9] = bender_wrap_integer(stores);
    if (stores) expected[10] = bender_wrap_integer(9 + 3 * stores);
    assert(!memcmp(s, expected, sizeof expected));
    assert(dst->count == 3 && src->count == nsrc);
    for (int i = 0; i < nsrc; ++i) {
        assert(src->data[i].u64 == bender_wrap_integer(9 + 3 * i).u64);
        int value = i < stores ? 12 + 3 * i : (i ? 9 + 3 * i : 10);
        if (i < 3) assert(dst->data[i].u64 == bender_wrap_integer(value).u64);
    }
    f->native_stack = f->native_stack_base = NULL;
    f->native_stack_size = 0;
    bender_vm.fiber = NULL;
    bender_vm.quantum = bender_vm.quantum_remaining = 0;
    frame->pc = pc;
    d->native_code = leaf->def->native_code = NULL;
    Bender resumed;
    if (interrupt) {
        /* Stop at the uncharged poll on the final outer pass. A later writer
         * would hide a replayed store. AI-authored by OpenAI GPT-6.3 Astra. */
        bender_vm.quantum = 1;
        bender_vm.quantum_inherit = 1;
        assert(bender_continue(f, bender_wrap_nil(), &resumed) == BENDER_SIGNAL_INTERRUPT);
        assert(bender_vm.quantum_remaining == 0);
        assert(bender_fiber_frame(f)->pc == pc && f->stacktop == f->stackstart);
        const int flags = BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP;
        assert((f->flags & flags) == flags);
        assert(!memcmp(f->data + f->frame, expected, sizeof expected));
        bender_vm.quantum = 0;
        if (stores) bender_putindex(args[0], stores - 1, bender_wrap_integer(-71));
        if (stores < limit) bender_putindex(args[1], stores + 1, bender_wrap_integer(83));
        bender_collect();
    }
    if (nsrc == limit) {
        assert(bender_continue(f, bender_wrap_nil(), &resumed) == BENDER_SIGNAL_ERROR);
        assert(bender_fiber_frame(f)->pc == d->bytecode + 13);
        assert(dst->count == 3 && dst->data[0].u64 == bender_wrap_integer(12).u64);
        assert(dst->data[1].u64 == bender_wrap_integer(15).u64);
        assert(dst->data[2].u64 == bender_wrap_integer(15).u64);
    } else {
        assert(bender_continue(f, bender_wrap_nil(), &resumed) == BENDER_SIGNAL_OK);
        assert(resumed.u64 == bender_wrap_integer(interrupt ? 10 : 30).u64);
        assert(dst->count == limit && src->count == nsrc);
        for (int i = 0; i < limit; ++i) {
            int val = interrupt && i == stores - 1 ? -71 :
                      interrupt && i == stores ? 83 : 12 + 3 * i;
            assert(dst->data[i].u64 == bender_wrap_integer(val).u64);
        }
    }
    d->native_code = &CALLER;
    leaf->def->native_code = &LEAF;
    bender_gcunroot(args[0]);
    bender_gcunroot(args[1]);
    bender_gcunroot(bender_wrap_fiber(f));
}
#endif

#ifdef UPDATE_CELL
#include "wpo-retain-update.h"
#endif

#ifdef WINDOW_SHIFT
#include "wpo-retain-window.h"
#endif

#ifdef REVERSE_INTERVAL
#include "wpo-retain-reverse.h"
#endif

#ifdef ROTATION
#include "wpo-retain-rotation.h"
#endif

#ifdef TRACE_REGION
#include "wpo-retain-traces.h"
#endif

#ifdef READ_VALUE
/* On the final pass, suspend after the loaded cell has changed but before
 * either store of the saved value. The VM must see the boxed copy.
 * AI-authored by OpenAI GPT-6.3 Astra. */
static void read_value(BenderTuple pair, int key) {
    BenderFunction *caller = bender_unwrap_function(pair[0]);
    BenderFunction *leaf = bender_unwrap_function(pair[1]);
    BenderFuncDef *d = caller->def;
    assert(bender_native_register(caller, &CALLER));
    assert(bender_native_register(leaf, &LEAF));
    assert(d->slotcount == 10 && d->bytecode_length == 26);
    assert((d->bytecode[5] & 255) == JOP_PUSH_2 && (d->bytecode[7] & 255) == JOP_CALL);
    const int32_t inputs[] = {9, INT32_MIN, 6};
    BenderArray *dst = bender_array(3), *src = bender_array(3);
    for (int i = 0; i < 3; ++i) {
        bender_array_push(dst, bender_wrap_nil());
        bender_array_push(src, bender_wrap_integer(inputs[i]));
    }
    Bender args[] = {bender_wrap_array(dst), bender_wrap_array(src), bender_wrap_integer(key)};
    BenderFiber *f = bender_fiber(caller, 256, 3, args);
    bender_gcroot(bender_wrap_fiber(f));
    bender_gcroot(args[0]);
    bender_gcroot(args[1]);
    Bender *s = f->data + f->frame;
    s[3] = bender_wrap_integer(0);
    s[4] = bender_wrap_integer(2);
    s[5] = bender_wrap_integer(3);
    s[6] = bender_wrap_true();
    uint32_t *pc = bender_fiber_frame(f)->pc = d->bytecode + 5;
    attach(f);
    bender_vm.quantum_dormant = 0;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = 11;
    uint64_t count = nx_retained_calls;
    assert(CALLER.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(nx_retained_calls == count + 1 && bender_vm.quantum_remaining == 1);
    assert(pc == d->bytecode + 19 && f->stacktop == f->stackstart);
    const int from_writer = READ_VALUE == 2;
    Bender old = bender_wrap_integer(from_writer && !key ? 10 : inputs[key]);
    assert(s[8].u64 == old.u64);
    assert(src->data[key].u64 == bender_wrap_integer(from_writer ? inputs[key] : 71).u64);
    if (!key) assert(dst->data[0].u64 == bender_wrap_integer(from_writer ? 71 : 10).u64);
    assert(dst->data[1].u64 == bender_wrap_integer(key ? 88 : 60).u64);
    f->native_stack = f->native_stack_base = NULL;
    f->native_stack_size = 0;
    bender_vm.fiber = NULL;
    bender_fiber_frame(f)->pc = pc;
    d->native_code = leaf->def->native_code = NULL;
    bender_vm.quantum_inherit = 1;
    Bender out;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_INTERRUPT);
    assert(bender_fiber_frame(f)->pc == pc && f->data[f->frame + 8].u64 == old.u64);
    bender_vm.quantum = 0;
    bender_putindex(args[0], 1, bender_wrap_integer(-97));
    bender_putindex(args[1], key, bender_wrap_integer(-99));
    bender_putindex(args[1], 2, bender_wrap_integer(83));
    bender_collect();
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(out.u64 == bender_wrap_integer(10).u64 && dst->data[0].u64 == bender_wrap_integer(83).u64);
    assert(dst->data[1].u64 == bender_wrap_integer(-97).u64);
    assert(dst->data[2].u64 == old.u64 && src->data[key].u64 == old.u64);
    d->native_code = &CALLER;
    leaf->def->native_code = &LEAF;
    bender_gcunroot(args[0]);
    bender_gcunroot(args[1]);
    bender_gcunroot(bender_wrap_fiber(f));
}
#endif

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender functions;
    assert(!bender_dostring(env, argv[1], "retain", &functions));
    bender_gcroot(functions);
    BenderTuple pair = bender_unwrap_tuple(functions);
#if defined(REVERSE_INTERVAL)
    check_reversals();
#elif defined(TRACE_REGION)
    check_traces(pair);
#elif defined(ROTATION)
    check_rotations(pair);
#elif defined(WINDOW_SHIFT)
    check_windows(pair);
#elif defined(UPDATE_CELL)
    update_cell(pair, 3, 10, 9, 0);
    update_cell(pair, 3, 11, 12, 0);
    update_cell(pair, 3, 12, 17, 1);
    update_cell(pair, 1, 12, 17, 1);
    update_cell(pair, -0.0, 12, 17, 0);
    update_cell(pair, 0.25, 12, 11, 0);
    update_cell(pair, INT32_MIN, 12, 11, 0);
    for (int budget = 37; budget <= 101; ++budget)
        update_cell(pair, 5, budget, 18, 3);
    puts("PASS retained updates: exact charges, frame slots, overflow, fallback and VM replay");
#elif defined(READ_VALUE)
    read_value(pair, 0);
    read_value(pair, 1);
    puts("PASS retained read: both branches, two stores, mutation, interrupt and GC");
#elif defined(INTERVAL)
    interval(pair, 4, 100, 10, 0, 5, 0);
    interval(pair, 3, 100, 10, 0, 3, 0);
    interval(pair, 3, 16, 22, 3, 4, 1);
    for (int i = 0; i < 3; ++i) {
        for (int interrupt = 0; interrupt <= 1; ++interrupt) {
            interval(pair, 3, 10 + 2 * i, 13, i, 5, interrupt);
            interval(pair, 3, 11 + 2 * i, 16, i + 1, 5, interrupt);
        }
    }
    puts("PASS retained intervals: source endpoint, six interrupts, mutation and GC");
    puts("PASS retained intervals: guard, read and backedge PCs, slots, polls and VM growth");
#elif defined(INDICES)
#if defined(REFUSE_VIEW) && defined(BENDER_NATIVE_POLL_CACHE_INLINE) && !defined(BENDER_NO_INTERPRETER_INTERRUPT)
    indices(pair, 0, 100, 5, 0, 0);
    assert(refused_views == 1);
    puts("PASS rejected poll view: unchanged PUSH2, slots, arrays, quantum and VM replay");
#else
    indices(pair, -0.0, 100, 5, 0, 0);
    indices(pair, 3.5, 100, 5, 0, 0);
    indices(pair, INT32_MIN, 100, 11, 1, 9);
    indices(pair, INT32_MAX, 100, 13, 1, 9);
    indices(pair, 0, 10, 18, 1, 9);
    indices(pair, 0, 11, 20, 1, 10);
    puts("PASS retained indices: live guards, overflow, same-slot read, polls and replay");
#endif
#else
    check(pair, 100, 17, 0, 4, 2);
    check(pair, 100, 17, 0, 4, 3);
    if (getenv("BENDER_NATIVE_NO_CONTINUATION")) {
        puts("PASS overlapping stack and binding with continuations disabled");
        bender_deinit();
        return 0;
    }
    check(pair, 9, 17, 0, 4, 0);
    check(pair, 10, 17, 1, 10, 0);
    check(pair, 11, 17, 1, 4, 0);
    check(pair, 19, 17, 1, 4, 0);
    check(pair, 20, 17, 2, 10, 0);
    check(pair, 29, 17, 2, 4, 0);
    check(pair, 39, 17, 3, 4, 0);
    check(pair, 100, 2147483647.0, 1, 4, 0);
    check(pair, 100, 0.25, 1, 8, 0);
    check(pair, 100, -0.0, 1, 8, 0);
    check(pair, 100, 17, 0, 4, 1);
    check(pair, 100, 17, 0, 4, 4);
    check(pair, 100, 17, 0, 4, 5);
    puts("PASS retained banks: budgets, PCs, slots, overlap, late refusals and VM replay");
#endif
    bender_deinit();
    return 0;
}

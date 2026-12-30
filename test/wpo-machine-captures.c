/* Compare captured machine execution and every interrupted VM slot with
 * the original boxed executor. AI-authored by OpenAI GPT-6.3 Astra. */
#if TEST_ARM64 && defined(__linux__)
#define _GNU_SOURCE
#endif
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>
#include <stdlib.h>
#include <string.h>
#if TEST_ARM64
#include <pthread.h>
#endif
#include <bender-native-inline.h>
#define BENDER_NATIVE_LOOP_STRIPS 0
#include "native.c"
#if TEST_ARM64 && !defined(BENDER_AOT_MACHINE_ARM64_HELPERS)
#error expected physical capture body
#endif

int main(void) {
    assert(!bender_init());
    assert(CODE.length == 23 && CODE.slotcount <= 16 && !CODE.constants_length);
    uint32_t words[23];
    memcpy(words, CODE.words, sizeof words);
    BenderFuncDef d = {0}, owner_def = {0};
    d.native_code = &CODE;
    d.flags = CODE.flags;
    d.slotcount = CODE.slotcount;
    d.arity = d.min_arity = d.max_arity = 2;
    d.environments_length = 1;
    d.bytecode = words;
    d.bytecode_length = CODE.length;
    BenderFunction *fn = calloc(1, sizeof *fn + sizeof(BenderFuncEnv *));
    assert(fn);
    fn->def = &d;
    BenderFuncEnv env = {0};
    BenderFiber f = {0}, foreign = {0};
    Bender stack[64] = {0};
    f.data = stack;
    f.frame = 2 * BENDER_FRAME_SIZE + 1;
    f.stackstart = f.stacktop = f.frame + CODE.slotcount + BENDER_FRAME_SIZE;
    f.maxstack = f.capacity = 64;
#if TEST_ARM64
    /* Use the real stack that the physical body spills into. */
    void *base;
    size_t bytes;
#ifdef __APPLE__
    bytes = pthread_get_stacksize_np(pthread_self());
    base = (char *)pthread_get_stackaddr_np(pthread_self()) - bytes;
#else
    pthread_attr_t attr;
    assert(!pthread_getattr_np(pthread_self(), &attr));
    assert(!pthread_attr_getstack(&attr, &base, &bytes));
    assert(!pthread_attr_destroy(&attr));
#endif
    f.native_stack = f.native_stack_base = base;
    f.native_stack_size = bytes;
#endif
    Bender *s = stack + f.frame;
    BenderStackFrame *frame = bender_fiber_frame(&f);
    frame->func = fn;
    frame->pc = words;
    BenderFunction owner = {0};
    owner.def = &owner_def;
    owner_def.slotcount = 1;
    BenderStackFrame *parent = (BenderStackFrame *)stack;
    parent->func = &owner;
    Bender *cell = stack + BENDER_FRAME_SIZE;
    bender_vm.fiber = &f;
    bender_vm.quantum = 1;
    Bender initial[16], interrupted[16];
    for (int i = 0; i < d.slotcount; ++i) initial[i] = bender_wrap_nil();
    initial[0] = bender_wrap_number(-0.0);
    initial[1] = bender_wrap_number(0);
    for (int mode = 0; mode < 16; ++mode) {
        fn->envs[0] = &env;
        parent->env = &env;
        frame->prevframe = BENDER_FRAME_SIZE;
        env.length = 1;
        env.offset = 0;
        env.as.values = cell;
        *cell = bender_wrap_number(50);
        if (mode >= 6) {
            env.offset = BENDER_FRAME_SIZE;
            env.as.fiber = &f;
        }
        switch (mode) {
            case 0: fn->envs[0] = NULL; break;
            case 1: env.as.values = NULL; break;
            case 2: env.length = 0; break;
            case 3: *cell = bender_wrap_number(49); break;
            case 4: *cell = bender_wrap_nil(); break;
            case 5: cell->u64 = UINT64_C(0x7ff0000000000001); break;
            case 6: env.offset = -BENDER_FRAME_SIZE; break;
            case 7: env.as.fiber = &foreign; break;
            case 8: parent->env = NULL; break;
            case 9: env.offset = f.frame; break;
            case 10: frame->prevframe = f.frame; break;
            case 11: frame->prevframe = 0; break;
            case 12: env.length = 2; break;
            case 13: words[3] ^= 0x100; break;
            case 14: env.offset = 0; env.as.values = cell; break;
        }
        memcpy(s, initial, d.slotcount * sizeof *s);
        bender_vm.quantum_remaining = 64;
        assert(!feclearexcept(FE_ALL_EXCEPT));
        int32_t edges = -1;
        int status = BODY(&f, &d, s, &edges);
        assert(!fetestexcept(FE_INVALID));
        if (mode == 13) words[3] ^= 0x100;
        if (mode < 14) {
            assert(!status && edges == -1 && bender_vm.quantum_remaining == 64);
            assert(!memcmp(s, initial, d.slotcount * sizeof *s));
            continue;
        }
        assert(status == 1 && edges == 50 && bender_vm.quantum_remaining == 14);
        assert(bender_unwrap_number(s[4]) == 50);
        for (int limit = 1; limit <= 50; ++limit) {
            memcpy(s, initial, d.slotcount * sizeof *s);
            bender_vm.quantum_remaining = limit;
            assert(BODY(&f, &d, s, &edges) == -22 && edges == limit);
            assert(!bender_vm.quantum_remaining);
            memcpy(interrupted, s, d.slotcount * sizeof *s);
            memcpy(s, initial, d.slotcount * sizeof *s);
            bender_vm.quantum_remaining = limit;
            bender_native_force_deopt = 1;
            uint32_t *pc = words;
            assert(CODE.execute(&f, &d, &pc) == BENDER_NATIVE_INTERRUPT);
            bender_native_force_deopt = 0;
            assert(pc == words + 21 && !bender_vm.quantum_remaining);
            assert(!memcmp(s, interrupted, d.slotcount * sizeof *s));
            frame->pc = words;
        }
        /* A changed bound after suspension must be reloaded on resume. */
        *cell = bender_wrap_number(51);
        bender_vm.quantum_remaining = 32;
        uint32_t *pc = words + 21;
        frame->pc = pc;
        assert(CODE.execute(&f, &d, &pc) == BENDER_NATIVE_VM);
        assert(pc == words + 22 && bender_unwrap_number(s[4]) == 51);
        frame->pc = words;
        memcpy(s, initial, d.slotcount * sizeof *s);
        *cell = bender_wrap_number(50);
        s[0] = bender_wrap_number(3);
        assert(BODY(&f, &d, s, &edges) == 1 && edges == 0);
        assert(bender_unwrap_number(s[4]) == 0);
    }
    bender_vm.fiber = NULL;
    free(fn);
    bender_deinit();
    puts("Captured machine guards, break, 100 interrupted frames and live resume passed");
    return 0;
}

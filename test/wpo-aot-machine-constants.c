/* AI-authored live-pool checks against the generated constant-loop executor. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>

#define BENDER_NATIVE_LOOP_STRIPS 0
#include "native.c"

int main(void) {
    assert(!bender_init());
    assert(CODE.constants_length == 2 && CODE.arity == 1 && CODE.slotcount <= 64);
    Bender constants[2];
    int zero_slot = -1, multiplier_slot = -1;
    for (int i = 0; i < 2; ++i) {
        assert(CODE.constants[i].type == BENDER_NUMBER);
        constants[i] = bender_wrap_number(CODE.constants[i].number);
        if (bender_u64(constants[i]) == UINT64_C(0x8000000000000000)) zero_slot = i;
        if (bender_u64(constants[i]) == UINT64_C(0xbfe0000000000000)) multiplier_slot = i;
    }
    assert(zero_slot != -1 && multiplier_slot != -1);

    uint32_t words[64];
    assert(CODE.length <= 64);
    memcpy(words, CODE.words, CODE.length * sizeof(*words));
    uint32_t *ret = words + CODE.length - 1;
    assert((*ret & 255u) == JOP_RETURN && (*ret >> 8) < (uint32_t)CODE.slotcount);
    uint32_t result_slot = *ret >> 8;
    BenderFuncDef d = {0};
    d.native_code = &CODE;
    d.bytecode = words;
    d.bytecode_length = CODE.length;
    d.slotcount = CODE.slotcount;
    d.arity = d.min_arity = d.max_arity = CODE.arity;
    d.flags = CODE.flags;
    d.constants = constants;
    d.constants_length = CODE.constants_length;
    assert(bender_native_matches(&d, &CODE));

    BenderFunction fn = {0};
    fn.def = &d;
    Bender stack[BENDER_FRAME_SIZE + 64] = {0};
    Bender *s = stack + BENDER_FRAME_SIZE;
    BenderFiber f = {0};
    f.data = stack;
    f.frame = BENDER_FRAME_SIZE;
    f.stackstart = f.stacktop = f.frame + CODE.slotcount;
    f.maxstack = f.capacity = BENDER_FRAME_SIZE + 64;
    bender_fiber_frame(&f)->func = &fn;
    bender_vm.fiber = &f;
    bender_vm.quantum = 0;
    bender_vm.quantum_remaining = 51;
    s[0] = bender_wrap_number(1);
    Bender before[64];
    memcpy(before, s, sizeof before);
    int32_t edges = -1;
    assert(BODY(&f, &d, s, &edges));
    assert(edges == 1 && bender_u64(s[result_slot]) == 0);
    memcpy(s, before, sizeof before);
    edges = -1;
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));

    /* Reject changed pool shape before any load. */
    d.constants = NULL;
    assert(!BODY(&f, &d, s, &edges));
    d.constants_length = 0;
    assert(!BODY(&f, &d, s, &edges));
    d.constants = constants;
    d.constants_length = CODE.constants_length;
    assert(edges == -1 && !memcmp(before, s, sizeof before));

    /* A missed guard leaves the original entry available. On replay the
       boxed executor reloads the live pool, producing the opposite sign. */
    for (int i = 0; i < 2; ++i) {
        int index = i ? multiplier_slot : zero_slot;
        Bender original = constants[index];
        constants[index] = bender_wrap_number(i ? 0.5 : 0.0);
        assert(!BODY(&f, &d, s, &edges));
        assert(edges == -1 && !memcmp(before, s, sizeof before));
        assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO && bender_vm.quantum_remaining == 51);
        uint32_t *pc = words;
        assert(CODE.execute(&f, &d, &pc) == BENDER_NATIVE_VM && pc == ret);
        assert(bender_u64(s[result_slot]) == UINT64_C(0x8000000000000000));
        constants[index] = original;
        memcpy(s, before, sizeof before);
    }

    /* Live subnormal, signaling NaN and a reference must miss without FP
       classification, unboxing, or dereferencing the changed payload. */
    Bender original = constants[zero_slot];
    Bender bad[] = {bender_nanbox_from_bits(UINT64_C(1)),
                    bender_nanbox_from_bits(UINT64_C(0x7ff0000000000001)),
                    bender_cstringv("not a number")};
    for (size_t i = 0; i < sizeof(bad) / sizeof(*bad); ++i) {
        constants[zero_slot] = bad[i];
        assert(!BODY(&f, &d, s, &edges));
        assert(edges == -1 && !memcmp(before, s, sizeof before));
        assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO && bender_vm.quantum_remaining == 51);
    }
    constants[zero_slot] = original;
    assert(BODY(&f, &d, s, &edges) && edges == 1 && bender_u64(s[result_slot]) == 0);
    bender_vm.fiber = NULL;
    bender_deinit();
    puts("Stage 1 AOT machine constants: exact signed-zero, finite payload and replay checks passed");
}

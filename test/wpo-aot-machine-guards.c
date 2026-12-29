/* AI-authored differential on the generated divide-down executor. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>
#include <bender-native-inline.h>

/* Leave only the boxed executor as the replay oracle. */
#define BENDER_NATIVE_LOOP_STRIPS 0
static int checkpoints;
static int checkpoint(void) {
    ++checkpoints;
    return bender_native_gc_due();
}
#define bender_native_gc_due checkpoint
#if OVERRIDE
static int polls;
#define bender_native_poll(condition) ((condition) && ++polls == 2)
#else
static int reservations, interrupt_at;
static int room(const BenderNativePollView *view, int32_t count) {
    if (++reservations == interrupt_at)
        __atomic_store_n(view->auto_suspend, 1, __ATOMIC_RELAXED);
    return bender_native_view_room(view, count);
}
#define bender_native_view_room room
#endif
#include "native.c"

static void clear_flags(void) {
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_INVALID));
}

int main(void) {
    assert(!bender_init());
    BenderFuncDef d = {0};
    BenderFunction fn = {0};
    fn.def = &d;
    uint32_t words[10];
    assert(CODE.length == 10 && CODE.slotcount == 7);
    memcpy(words, CODE.words, sizeof words);
    d.native_code = &CODE;
    d.bytecode = words;
    d.flags = CODE.flags;
    d.arity = d.min_arity = d.max_arity = CODE.arity;
    d.bytecode_length = CODE.length;
    d.slotcount = CODE.slotcount;
    Bender stack[BENDER_FRAME_SIZE + 16] = {0};
    Bender *s = stack + BENDER_FRAME_SIZE;
    BenderFiber f = {0};
    f.data = stack;
    f.frame = BENDER_FRAME_SIZE;
    f.stackstart = f.stacktop = f.frame + CODE.slotcount;
    f.maxstack = f.capacity = BENDER_FRAME_SIZE + 16;
    bender_fiber_frame(&f)->func = &fn;
    bender_vm.fiber = &f;
    bender_vm.quantum = 0;
    bender_vm.quantum_remaining = 51;
    s[0] = bender_wrap_number(3);
    s[1] = bender_wrap_number(10);
    uint32_t *pc = words;
    clear_flags();
#if OVERRIDE
    assert(CODE.execute(&f, &d, &pc) == BENDER_NATIVE_INTERRUPT);
    assert(pc == words + 8 && polls == 2 && bender_unwrap_number(s[2]) == 2);
    puts("poll override: interrupted on the second original backedge");
#else
    Bender before[7];
    memcpy(before, s, sizeof before);
    int32_t edges = -1;
    size_t pressure = bender_vm.next_collection;
    bender_vm.next_collection = SIZE_MAX;
    assert(!BODY(&f, &d, s, &edges));
    bender_vm.next_collection = pressure;
    bender_vm.fiber = NULL;
    assert(!BODY(&f, &d, s, &edges));
    bender_vm.fiber = &f;
    BenderNativeCode clone = CODE;
    d.native_code = &clone;
    assert(!BODY(&f, &d, s, &edges));
    d.native_code = &CODE;
    words[3] ^= 0x100;
    assert(!BODY(&f, &d, s, &edges));
    words[3] ^= 0x100;
    assert(!fesetround(FE_DOWNWARD));
    assert(!BODY(&f, &d, s, &edges) && fegetround() == FE_DOWNWARD);
    assert(!fesetround(FE_TONEAREST));
    assert(!checkpoints && edges == -1 && reservations == 0 && !memcmp(before, s, sizeof before));

    /* Refuse after inexact arithmetic, including the last pre-commit check. */
    for (int at = 2; at <= 4; at += 2) {
        reservations = 0;
        interrupt_at = at;
        clear_flags();
        assert(!BODY(&f, &d, s, &edges));
        assert(!checkpoints);
        assert(reservations == at && edges == -1);
        assert(fetestexcept(FE_ALL_EXCEPT) == FE_INVALID);
        assert(!memcmp(before, s, sizeof before) && bender_vm.quantum_remaining == 51);
        __atomic_store_n(&bender_vm.auto_suspend, 0, __ATOMIC_RELAXED);
    }
    reservations = 0;
    interrupt_at = 2;
    assert(CODE.execute(&f, &d, &pc) == BENDER_NATIVE_INTERRUPT);
    /* The still-pending external interrupt is first observed on replay at
       the first physical latch. The original arguments were never advanced. */
    assert(pc == words + 8 && bender_unwrap_number(s[2]) == 1 && reservations == 2);
    assert(bender_vm.quantum_remaining == 51);
    __atomic_store_n(&bender_vm.auto_suspend, 0, __ATOMIC_RELAXED);

    interrupt_at = reservations = 0;
    pc = words;
    memcpy(s, before, sizeof before);
    clear_flags();
    assert(CODE.execute(&f, &d, &pc) == BENDER_NATIVE_VM);
    assert(pc == words + 9 && reservations == 4);
    int flags = fetestexcept(FE_ALL_EXCEPT);
    assert((flags & (FE_INVALID | FE_INEXACT)) == (FE_INVALID | FE_INEXACT));
    Bender result = s[3];
    for (int mode = 0; mode < 2; ++mode) {
        assert(!fesetround(mode ? FE_DOWNWARD : FE_TONEAREST));
        memcpy(s, before, sizeof before);
        pc = words;
        clear_flags();
        bender_native_force_deopt = !mode;
        assert(CODE.execute(&f, &d, &pc) == BENDER_NATIVE_VM);
        assert(pc == words + 9 && reservations == 4);
        assert(fetestexcept(FE_ALL_EXCEPT) == flags);
        assert(mode ? bender_unwrap_number(s[3]) < bender_unwrap_number(result)
                    : !memcmp(&s[3], &result, sizeof result));
    }
    assert(!fesetround(FE_TONEAREST));
    puts("AOT machine: exact descriptor, original PC, tick rollback and FP status passed");
#endif
    bender_vm.fiber = NULL;
    bender_deinit();
    return 0;
}

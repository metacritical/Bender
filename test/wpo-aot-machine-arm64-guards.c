/* AI-authored differential against the original divide-down executor. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>
#include <bender-native-inline.h>

#define BENDER_NATIVE_LOOP_STRIPS 0
static int checks, interrupt_before_commit;

static int room(const BenderNativePollView *view, int32_t count) {
    ++checks;
    if (interrupt_before_commit)
        __atomic_store_n(view->auto_suspend, 1, __ATOMIC_RELAXED);
    return bender_native_view_room(view, count);
}

#define bender_native_view_room room
#include "native.c"

static void reset_flags(void) {
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_INVALID));
}

int main(void) {
    assert(!bender_init());
    BenderFuncDef d = {0};
    BenderFunction fn = {0};
    fn.def = &d;
    uint32_t words[10];
    assert(CODE.length == 10 && CODE.slotcount == 7 && CODE.arity == 2);
    memcpy(words, CODE.words, sizeof words);
    d.native_code = &CODE;
    d.bytecode = words;
    d.flags = CODE.flags;
    d.arity = d.min_arity = d.max_arity = CODE.arity;
    d.bytecode_length = CODE.length;
    d.slotcount = CODE.slotcount;

    Bender stack[BENDER_FRAME_SIZE + 16] = {0};
    Bender *s = stack + BENDER_FRAME_SIZE;
    for (unsigned i = 0; i < CODE.slotcount; ++i) s[i] = bender_wrap_integer(i);
    s[0] = bender_wrap_number(3);
    s[1] = bender_wrap_number(10);
    Bender before[7];
    memcpy(before, s, sizeof before);

    BenderFiber f = {0};
    f.data = stack;
    f.frame = BENDER_FRAME_SIZE;
    f.stackstart = f.stacktop = f.frame + CODE.slotcount;
    f.maxstack = f.capacity = BENDER_FRAME_SIZE + 16;
    bender_fiber_frame(&f)->func = &fn;
    bender_vm.fiber = &f;
    bender_vm.quantum = 0;
    bender_vm.quantum_remaining = 51;

    /* Exercise the actual inline loads with an armed view independently of
       the outer adapter (which refuses an already armed quantum). */
    BenderAtomicInt suspended = 0;
    int32_t quantum = 1, remaining = 2;
    Arm64PollState low_room = {0, 0, {&suspended, &quantum, &remaining}};
    (void)RAW(&low_room, 3, 10);
    assert(!low_room.hit && !low_room.polls && remaining == 2);
    remaining = 4;
    Arm64PollState enough_room = {0, 0, {&suspended, &quantum, &remaining}};
    double result = RAW(&enough_room, 3, 10);
    assert(enough_room.hit && enough_room.polls == 3 && remaining == 4);

    int32_t edges = -1;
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
    assert(!checks && edges == -1 && !memcmp(before, s, sizeof before));

    reset_flags();
    __atomic_store_n(&bender_vm.auto_suspend, 1, __ATOMIC_RELAXED);
    assert(!BODY(&f, &d, s, &edges)); /* First physical poll rejects after inexact division. */
    assert(!checks && edges == -1 && !memcmp(before, s, sizeof before));
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_INVALID && bender_vm.quantum_remaining == 51);
    uint32_t *pc = words;
    assert(CODE.execute(&f, &d, &pc) == BENDER_NATIVE_INTERRUPT);
    assert(pc == words + 8 && bender_unwrap_number(s[2]) == 1);
    __atomic_store_n(&bender_vm.auto_suspend, 0, __ATOMIC_RELAXED);

    memcpy(s, before, sizeof before);
    reset_flags();
    interrupt_before_commit = 1;
    assert(!BODY(&f, &d, s, &edges));
    assert(checks == 1 && edges == -1 && !memcmp(before, s, sizeof before));
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_INVALID && bender_vm.quantum_remaining == 51);
    __atomic_store_n(&bender_vm.auto_suspend, 0, __ATOMIC_RELAXED);

    reset_flags();
    checks = interrupt_before_commit = 0;
    pc = words;
    assert(CODE.execute(&f, &d, &pc) == BENDER_NATIVE_VM);
    assert(pc == words + 9 && checks == 1);
    int flags = fetestexcept(FE_ALL_EXCEPT);
    assert((flags & (FE_INVALID | FE_INEXACT)) == (FE_INVALID | FE_INEXACT));
    Bender expected[7];
    memcpy(expected, before, sizeof expected);
    expected[3] = bender_wrap_number(result);
    assert(!memcmp(expected, s, sizeof expected));

    memcpy(s, before, sizeof before);
    reset_flags();
    pc = words;
    bender_native_force_deopt = 1;
    assert(CODE.execute(&f, &d, &pc) == BENDER_NATIVE_VM);
    assert(pc == words + 9 && !memcmp(&expected[3], &s[3], sizeof s[3]));
    assert(fetestexcept(FE_ALL_EXCEPT) == flags);
    bender_native_force_deopt = 0;

    bender_vm.fiber = NULL;
    bender_deinit();
    return 0;
}

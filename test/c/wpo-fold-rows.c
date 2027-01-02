/* Compare both generated strips at every poll boundary across three rows.
 * Interrupt speculative work at each internal check, including the last
 * check before publication. AI-authored by OpenAI GPT-6.3 Astra. */
#include <assert.h>
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "state.h"
#include <bender-native-inline.h>

static unsigned attempts, committed, aborted, calls, refuse;
static int keep_interrupt;
static uint64_t status(void) {
    uint64_t flags;
    __asm__ volatile("mrs %0, fpsr" : "=r"(flags) :: "memory");
    return flags;
}

static void restored(uint64_t prior) {
    assert(prior == status());
    ++aborted;
}

static int check_room(const BenderNativePollView *view, int32_t required) {
    if (++calls != refuse) return bender_native_view_room(view, required);
    assert(!*view->auto_suspend);
    *view->auto_suspend = 1;
    assert(!bender_native_view_room(view, required));
    if (!keep_interrupt) *view->auto_suspend = 0;
    return 0;
}

#include "rows-probe.c"

enum { WIDTH = 258, SLOTS = 12 };
typedef int32_t (*Strip)(Bender *, BenderFuncDef *, uint64_t *, BenderFiber *, BenderNativePollCache *);
static Strip strips[] = {ROW_STRIPS}, refs[] = {ROW_REFS};
static unsigned cases, trips;

static void compare(int lane, BenderFiber *fiber, BenderFuncDef *def, BenderArray *src,
                    BenderArray *dst, int n, int budget, int mode, unsigned interrupt) {
    Bender before[WIDTH], expected[WIDTH], initial[SLOTS], ref[SLOTS];
    /* The upvalue guard reads the owning frame immediately below slot 0. */
    Bender *slots = fiber->data + fiber->frame;
    Bender *owned = dst->data;
    BenderNativePollCache cache = BENDER_NATIVE_POLL_CACHE_INIT;
    uint64_t counts[3] = {0};
    src->count = n + 1;
    dst->count = n - (mode == 3);
    if (mode == 1) dst->data = src->data;
    if (mode == 2) dst->data = src->data + 1;
    for (int k = 0; k < n; ++k) owned[k] = bender_wrap_integer(-123 - k);
    memcpy(before, dst->data, n * sizeof(Bender));
    slots[0] = bender_wrap_integer(n);
    slots[1] = bender_wrap_array(src);
    slots[2] = bender_wrap_array(dst);
    int rows = mode == 5 ? 6 : 3;
    slots[3] = bender_wrap_integer(n - rows);
    for (int i = 4; i < SLOTS; ++i) slots[i] = bender_wrap_integer(-77 - i);
    memcpy(initial, slots, sizeof initial);
    keep_interrupt = mode == 6;
    assert(!bender_vm.auto_suspend);
    bender_vm.quantum_remaining = budget;
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    int pc = refs[lane](slots, def, counts, fiber, &cache);
    uint64_t flags = status();
    int remaining = bender_vm.quantum_remaining;
    assert(!!bender_vm.auto_suspend == keep_interrupt);
    bender_vm.auto_suspend = 0;
    memcpy(ref, slots, sizeof ref);
    memcpy(slots, initial, sizeof initial);
    memcpy(expected, dst->data, n * sizeof(Bender));
    memcpy(dst->data, before, n * sizeof(Bender));

    unsigned old = committed, failures = aborted;
    refuse = interrupt;
    calls = 0;
    bender_vm.quantum_remaining = budget;
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    int got = strips[lane](slots, def, counts, fiber, &cache);
    assert(status() == flags);
    assert(!!bender_vm.auto_suspend == keep_interrupt);
    bender_vm.auto_suspend = 0;
    assert(pc == got && remaining == bender_vm.quantum_remaining);
    assert(!memcmp(slots, ref, sizeof ref));
    assert(!memcmp(expected, dst->data, n * sizeof(Bender)));
    if ((mode && mode != 5) || n < 16 || budget <= 6 * n) assert(committed == old);
    if (mode == 5) {
        /* The preceding pair leaves exactly two unpaid latch polls. */
        unsigned count = 0;
        for (int p = 0; p < rows / 2; ++p)
            count += budget > p * (6 * n + 2) + 6 * n;
        assert(committed == old + count);
    }
    if (!mode && !interrupt && n >= 16 && budget > 6 * n) {
        assert(committed == old + 1);
        if (pc != 19) ++trips;
    }
    if (interrupt) {
        assert(calls >= interrupt);
        assert(aborted == failures + (interrupt > 1));
    }
    /* Even a failing header test reserves the two possible body calls. */
    if ((!mode || mode == 5) && budget > rows * (3 * n + 1) + 2) {
        assert(pc == 19 && remaining == budget - rows * (3 * n + 1));
    }
    memcpy(dst->data, before, n * sizeof(Bender));
    dst->data = owned;
    ++cases;
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    Bender tuple;
    assert(!bender_dostring(bender_core_env(NULL), argv[1], "row-pairs", &tuple));
    bender_gcroot(tuple);
    int lock = bender_gclock();
    BenderArray *src = bender_array(WIDTH), *dst = bender_array(WIDTH);
    Bender args[] = {bender_wrap_integer(0), bender_wrap_array(src), bender_wrap_array(dst)};
    const int lengths[] = {15, 16, 17, 63, 64, 65, 66, 127, 128, 129, 130, 257};
    const double special[] = {0x1p-1074, -0.0, -0x1p-1022, 0x1.fffffffffffffp1023, INFINITY, -INFINITY};
    for (int lane = 0; lane < 2; ++lane) {
        BenderFunction *fn = bender_unwrap_function(bender_unwrap_tuple(tuple)[lane]);
        assert(fn->def->slotcount == SLOTS && fn->def->environments_length > 0);
        BenderFiber *fiber = bender_fiber(fn, 256, 3, args);
        BenderFuncEnv *env = fn->envs[0];
        assert(!env->offset && env->length > lane);
        Bender binding = env->as.values[lane];
        env->as.values[lane] = bender_wrap_cfunction(lane ? weight_wrapper : curve_wrapper);
        bender_vm.quantum = 1;
        bender_vm.quantum_dormant = 0;
        for (unsigned i = 0; i < sizeof(lengths) / sizeof(*lengths); ++i) {
            int n = lengths[i], full = 3 * (3 * n + 1) + 3;
            for (int j = 0; j <= n; ++j) src->data[j] = bender_wrap_number((j & 1 ? -1.0 : 1.0) / (j + 1));
            for (int budget = 1; budget <= full; ++budget)
                compare(lane, fiber, fn->def, src, dst, n, budget, 0, 0);
            for (int mode = 1; mode <= 3; ++mode)
                compare(lane, fiber, fn->def, src, dst, n, full, mode, 0);
            if (n >= 16) {
                for (int p = 2; p <= 3; ++p)
                    for (int k = -3; k <= 3; ++k)
                        compare(lane, fiber, fn->def, src, dst, n, p * (6 * n + 2) + k, 5, 0);
            }
            for (int j = 0; j <= n; ++j) src->data[j] = bender_wrap_number(special[j % 6]);
            compare(lane, fiber, fn->def, src, dst, n, full, 0, 0);
            if (n >= 16) {
                for (int k = 1; k <= 1 + (n + 62) / 64; ++k) {
                    compare(lane, fiber, fn->def, src, dst, n, full, 0, k);
                    compare(lane, fiber, fn->def, src, dst, n, full, 6, k);
                }
            }
            unsigned old = attempts;
            assert(!fesetround(FE_UPWARD));
            compare(lane, fiber, fn->def, src, dst, n, full, 4, 0);
            assert(!fesetround(FE_TONEAREST));
            assert(attempts == old);
        }
        env->as.values[lane] = binding;
    }
    assert(committed && trips && aborted && attempts == committed + aborted);
    printf("PASS ordered rows: %u comparisons, %u commits, %u interrupted exits, %u rollbacks\n",
           cases, committed, trips, aborted);
    bender_vm.quantum = bender_vm.quantum_remaining = 0;
    bender_gcunlock(lock);
    bender_deinit();
    return 0;
}

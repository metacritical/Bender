/* AI-authored probe appended to an independently installed machine entry. */
#undef bender_ssa_leaf
#include <bender-native-frame.h>
#include <assert.h>

enum { HIT, LATE_ZERO, PRESSURE, DUE, ROUNDING, SHORT_STACK, FORCED };

BENDER_EXPORT int bender_ssa_leaf(int32_t argc, const Bender *argv, Bender *out) {
    assert(argc == 5);
    const int mode = bender_unwrap_integer(argv[4]);
    BenderFiber *f = bender_current_fiber();
    bender_native_work_counters(1);
    static int calibrated;
    if (!calibrated) {
        const uint64_t start = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
        (void)bender_tuple_n(argv + 2, 2);
        assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == start + 1);
        calibrated = 1;
    }
    NfCtx ctx;
    assert(bender_native_frame_enter(&ctx, f, BENDER_NATIVE_FRAME_GC_VERSION, sizeof ctx));
    assert(ctx.gc.next_collection && ctx.gc.gc_major_live_blocks && ctx.gc.gc_interval);
    size_t *pressure = (size_t *)ctx.gc.next_collection;
    const size_t initial = *pressure;
    const size_t major = *ctx.gc.gc_interval + *ctx.gc.gc_major_live_blocks * BENDER_FULL_SCALE;
    const int32_t limit = f->maxstack;
    const int forced = bender_native_force_deopt;
    fenv_t saved;
    assert(!fegetenv(&saved));
    if (mode == ROUNDING) assert(!fesetround(FE_DOWNWARD));
    if (mode == PRESSURE || mode == DUE) {
        *pressure = major - (mode == PRESSURE);
        assert(!!bender_native_gc_due() == (mode == DUE));
    }
    if (mode == SHORT_STACK) f->maxstack = f->stackstart + 1;
    if (mode == FORCED) bender_native_force_deopt = 1;
    const uint64_t count = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    const uint64_t bytes = bender_native_stat(BENDER_NATIVE_STAT_ALLOC_BYTES);
    const uint64_t majors = bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR);
    const uint64_t minors = bender_native_stat(BENDER_NATIVE_STAT_GC_MINOR);
    const uint64_t scoped = bender_native_stat(BENDER_NATIVE_STAT_GC_FIBER_MINOR);
    const size_t before = *pressure;
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    Bender result = bender_wrap_nil();
    const int hit = checked_join(argc - 1, argv, &result);
    assert(hit == (mode == HIT));
    /* The truthy arm evaluates 1/3. A zero denominator in the final
       projection must undo that operation's inexact flag on replay. */
    const int inexact = hit && bender_truthy(argv[1]);
    assert(fetestexcept(FE_ALL_EXCEPT) == (FE_DIVBYZERO | (inexact ? FE_INEXACT : 0)));
    assert(fegetround() == (mode == ROUNDING ? FE_DOWNWARD : FE_TONEAREST));
    assert(!fesetenv(&saved));
    assert(*pressure == before);
    assert(count == bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS));
    assert(bytes == bender_native_stat(BENDER_NATIVE_STAT_ALLOC_BYTES));
    assert(majors == bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR));
    assert(minors == bender_native_stat(BENDER_NATIVE_STAT_GC_MINOR));
    assert(scoped == bender_native_stat(BENDER_NATIVE_STAT_GC_FIBER_MINOR));
    bender_native_work_counters(0);
    *pressure = initial;
    f->maxstack = limit;
    bender_native_force_deopt = forced;
    if (hit) *out = result;
    else assert(bender_checktype(result, BENDER_NIL));
    return hit;
}

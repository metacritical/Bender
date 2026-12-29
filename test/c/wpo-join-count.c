/* AI-authored test-only observer for a warmed standalone tier call. */
#include <bender.h>
#include <assert.h>
#include <fenv.h>

BENDER_EXPORT int bender_ssa_leaf(int32_t argc, const Bender *argv, Bender *out) {
    static fenv_t saved;
    static uint64_t initial;
    assert(argc == 2);
    if (bender_truthy(argv[1])) {
        assert(!fegetenv(&saved) && !feclearexcept(FE_ALL_EXCEPT));
        bender_native_work_counters(1);
        initial = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
        *out = bender_wrap_true();
    } else {
        const uint64_t count = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) - initial;
        bender_native_work_counters(0);
        /* A normal divided by a power of two produced an exact subnormal.
           No arithmetic should have consumed that subnormal on return. */
        assert(!fetestexcept(FE_ALL_EXCEPT));
#if defined(__x86_64__)
        unsigned mxcsr;
        __asm__ volatile("stmxcsr %0" : "=m"(mxcsr));
        assert(!(mxcsr & 2u));
#endif
        assert(!fesetenv(&saved));
        *out = bender_wrap_number((double)count);
    }
    return 1;
}

/* AI-authored oracle for draw order, conversion and FP rounding mode. */
#include <bender.h>
#include <assert.h>
#include <fenv.h>
#include <math.h>
#include <string.h>

int main(void) {
    const int modes[] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
    for (unsigned m = 0; m < sizeof modes / sizeof *modes; m++) {
        assert(!fesetround(modes[m]));
        for (uint32_t seed = 0; seed < 64; ++seed) {
            BenderRNG actual, ref;
            bender_rng_seed(&actual, seed * UINT32_C(2654435761));
            ref = actual;
            for (int i = 0; i < 8192; ++i) {
                uint64_t bits = (uint64_t)bender_rng_u32(&ref) << 32;
                bits |= bender_rng_u32(&ref);
                double expected = ldexp((double)(bits >> 12), -52);
                double got = bender_rng_double(&actual);
                assert(!memcmp(&expected, &got, sizeof got));
            }
            assert(bender_rng_u32(&actual) == bender_rng_u32(&ref));
        }
    }
    return 0;
}

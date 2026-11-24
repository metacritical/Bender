/* AI-authored qualification: this does not certify any FP execution path. */
#include "../src/core/native_strict_fp.h"
#include <errno.h>
#include <fenv.h>
#include <stdio.h>
int main(void) {
    int before_round, before_flags;
#ifdef FE_DOWNWARD
    (void) fesetround(FE_DOWNWARD);
#endif
#ifdef FE_INVALID
    (void) feraiseexcept(FE_INVALID);
#endif
    before_round = fegetround();
    before_flags = fetestexcept(FE_ALL_EXCEPT);
    errno = EDOM;
    if (bender_native_strict_fp_caps() != 0 || errno != EDOM ||
        fegetround() != before_round || fetestexcept(FE_ALL_EXCEPT) != before_flags) {
        fputs("strict FP skeleton changed state or authorized execution\n", stderr);
        return 1;
    }
    return 0;
}

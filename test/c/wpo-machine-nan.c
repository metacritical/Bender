/* AI-authored differential for compiled AOT C spans. */
#include <assert.h>
#include <float.h>
#include <math.h>
#include "fixture.h"

typedef int (*Span)(Bender *);

static int run(Span span, Bender *slots) {
#pragma STDC FENV_ACCESS ON
    fenv_t saved;
    assert(!fegetenv(&saved));
    if (span(slots)) return 1;
    assert(!fesetenv(&saved));
    return 0;
}

struct Case {
    double args[4];
    int hit;
    int flags;
};

int main(void) {
    const struct Case cases[] = {
        {{-0.0, 2, -0.0, 7}, 1, 0},                  /* signed zero */
        {{0x1p-1074, 1, 0, 1}, 1, 0},                /* subnormal */
        {{DBL_MAX, 2, 1, 1}, 1, FE_OVERFLOW},        /* checked infinity */
        {{0, INFINITY, 1, 1}, 0, 0},                 /* first multiply produces NaN */
        {{DBL_MAX, 2, -INFINITY, 1}, 0, 0},          /* add produces NaN after overflow */
        {{INFINITY, 1, 1, INFINITY}, 0, 0},          /* only last division produces NaN */
        {{0, INFINITY, 1, 0.0}, 0, 0},              /* zero guard before final NaN guard */
        {{DBL_MAX, 2, 1, -0.0}, 0, 0},              /* zero guard after overflow */
        {{NAN, 2, 1, 1}, 0, 0},                    /* input NaN */
    };
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; i++) {
        const struct Case *test = cases + i;
        Bender original[16];
        for (unsigned j = 0; j < 16; j++) original[j] = bender_wrap_nil();
        for (unsigned j = 0; j < 4; j++) original[j] = bender_wrap_number(test->args[j]);
        Bender a[16], b[16];
        memcpy(a, original, sizeof a);
        memcpy(b, original, sizeof b);
        assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
        assert(run(baseline, a) == test->hit);
        int baseline_flags = fetestexcept(FE_ALL_EXCEPT);
        assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
        assert(run(optimized, b) == test->hit);
        assert(fetestexcept(FE_ALL_EXCEPT) == baseline_flags);
        assert((baseline_flags & (FE_DIVBYZERO | test->flags)) == (FE_DIVBYZERO | test->flags));
        for (unsigned j = 0; j < 16; j++) {
            assert(a[j].u64 == b[j].u64);
            if (!test->hit) assert(b[j].u64 == original[j].u64);
        }
        if (!test->hit) assert(baseline_flags == FE_DIVBYZERO);
    }
}

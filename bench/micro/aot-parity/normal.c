/* AI-authored benchmark-only polar Box–Muller fill. No runtime additions. */
#include <bender.h>
#include <float.h>
#include <math.h>

enum { NORMAL_MAX_ATTEMPTS = 32 };

/* Force the same binary64 boundaries as separate Bender arithmetic,
 * including on excess-precision targets. Build without contraction/fast math. */
static inline double normal_round(double x) {
#if FLT_EVAL_METHOD == 0
    return x;
#else
    volatile double rounded = x;
    return rounded;
#endif
}

static int normal_charge(int cost) {
    /* Poll before any RNG or destination mutation. If the full estimate
     * does not fit, leave at least one VM poll to trip at a Bender boundary.
     * A short grant still permits one bounded event on a small quantum. */
    while (cost && !bender_native_poll_room(cost)) cost /= 2;
    if (!cost) return 0;
    bender_native_poll_consume(cost);
    return 1;
}

static Bender fill_normal_step(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 6);
    BenderArray *dst = bender_getarray(argv, 0);
    BenderRNG *rng = bender_getabstract(argv, 1, &bender_rng_type);
    BenderArray *st = bender_getarray(argv, 2);
    int32_t pos = bender_getnat(argv, 3);
    int32_t end = bender_getnat(argv, 4);
    int32_t budget = bender_getnat(argv, 5);
    if (pos > end || end > dst->count)
        bender_panic("normal-prep: invalid destination range");
    if (budget < 1 || budget > NORMAL_MAX_ATTEMPTS)
        bender_panic("normal-prep: attempt cap must be in [1, 32]");
    if (dst == st || st->count != 2 || !bender_checktype(st->data[0], BENDER_NUMBER) ||
            !bender_checktype(st->data[1], BENDER_NUMBER))
        bender_panic("normal-prep: expected a separate [has-spare, spare] array");
    double flag = bender_unwrap_number(st->data[0]);
    if (flag != 0.0 && flag != 1.0)
        bender_panic("normal-prep: spare flag must be 0 or 1");

    while (pos < end) {
        if (flag) {
            if (!normal_charge(2)) break;
            dst->data[pos++] = st->data[1];
            st->data[0] = bender_wrap_number(0.0);
            flag = 0.0;
            continue;
        }
        /* Every attempt consumes exactly two uniform draws—even rejection.
         * Reserve pessimistically for two RNG calls, the loop edge, and
         * log/sqrt when accepted. Cache consumption has its own poll. */
        if (!budget || !normal_charge(5)) break;
        --budget;
        double u = normal_round(normal_round(2.0 * bender_rng_double(rng)) - 1.0);
        double v = normal_round(normal_round(2.0 * bender_rng_double(rng)) - 1.0);
        double s = normal_round(normal_round(u * u) + normal_round(v * v));
        if (s >= 1.0 || s == 0.0) continue;
        double l = normal_round(log(s));
        double scale = normal_round(sqrt(normal_round(normal_round(-2.0 * l) / s)));
        st->data[0] = bender_wrap_number(1.0);
        st->data[1] = bender_wrap_number(normal_round(v * scale));
        flag = 1.0;
        dst->data[pos++] = bender_wrap_number(normal_round(u * scale));
    }
    return bender_wrap_integer(pos);
}

BENDER_MODULE_ENTRY(BenderTable *env) {
    static const BenderReg cfuns[] = {
        {"fill-step!", fill_normal_step, "(fill-step! dst rng state start end attempted-pairs)"},
        {NULL, NULL, NULL}
    };
    bender_cfuns(env, "micro-normal-prep", cfuns);
}

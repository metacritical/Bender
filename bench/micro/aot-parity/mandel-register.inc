/* AI-authored PC0-only experiment, inserted before original L0 writes.
 * A matching descriptor and exact original executor are prerequisites. */
#if defined(MANDEL_WITNESS_OPT_IN) && defined(BENDER_NO_PGO) && \
    !BENDER_NATIVE_TELEMETRY && \
    !(defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS) && \
    !(defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE) && \
    !defined(BENDER_TTFX_SITE_PROFILE) && !defined(BENDER_OPCODE_HISTOGRAM) && \
    !defined(BENDER_NO_INTERPRETER_INTERRUPT) && \
    defined(BENDER_NATIVE_INLINE_NANBOX) && defined(__APPLE__) && \
    defined(__aarch64__) && defined(__clang__) && \
    FLT_EVAL_METHOD == 0 && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024
/* The magnitude bits alone prove number tag and |coordinate| <= 2 without
 * touching the FP environment on refusal (including a signalling NaN). */
if ((s[0].u64 & UINT64_C(0x7fffffffffffffff)) <= UINT64_C(0x4000000000000000) &&
    (s[1].u64 & UINT64_C(0x7fffffffffffffff)) <= UINT64_C(0x4000000000000000) &&
    bender_native_s4_enter_ok(f, 0)) {
#ifdef MANDEL_WITNESS_ENTER
    MANDEL_WITNESS_ENTER();
#endif
    const double cr = bender_unwrap_number(s[0]), ci = bender_unwrap_number(s[1]);
    double zr = cr, zi = ci, n = 0.0;
    for (;;) {
        if (!(n < 80.0)) {                       /* PC 3–4 */
            s[5] = bender_wrap_false();          /* Other slots from last poll. */
            goto L22;
        }
        double rr = zr * zr;                     /* PC 5 */
        double ii = zi * zi;                     /* PC 6 */
        double norm = rr + ii;                   /* PC 7 */
        if (norm > 4.0) {                        /* PC 8–10 */
            s[2] = bender_wrap_number(zr);
            s[3] = bender_wrap_number(zi);
            s[4] = bender_wrap_number(n);
            s[5] = bender_wrap_true();
            s[6] = bender_wrap_true();
            s[7] = bender_wrap_number(ii);
            s[8] = bender_wrap_number(norm);
            goto L22;
        }
        rr = zr * zr;                            /* PC 11 */
        ii = zi * zi;                            /* PC 12 */
        double t = rr - ii;                      /* PC 13 */
        t = t + cr;                              /* PC 14 */
        double prod = 2.0 * zr;                  /* PC 15–16 */
        prod = prod * zi;                        /* PC 17: (2*zr)*zi, not 2*(zr*zi) */
        zi = prod + ci;                          /* PC 18 */
        zr = t;                                  /* PC 19 */
        n = n + 1.0;                             /* PC 20 */
        s[2] = bender_wrap_number(zr);           /* Publish before EVERY poll. */
        s[3] = bender_wrap_number(zi);
        s[4] = bender_wrap_number(n);
        s[5] = bender_wrap_true();
        s[6] = s[2];
        s[7] = bender_wrap_number(prod);
        s[8] = bender_wrap_integer(2);
        NX_TICK();
        NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(21,BENDER_NATIVE_INTERRUPT);
    }
}
#elif defined(MANDEL_WITNESS_REQUIRE)
#error This build cannot run the Mandelbrot register witness
#endif

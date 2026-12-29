/* AI-authored VM binding for the local-only private ANE prototype. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "linalg_rt.h"
#include "tvec.h"
#include "linalg_ane.h"
#include "tvec_layout.h"
#endif
#if defined(BENDER_APPLE) && defined(__aarch64__) && defined(BENDER_LINALG_ANE) && !defined(BENDER_BOOTSTRAP)
#define LINALG_ANE_BUILT 1
#endif

BENDER_CORE_FN(cfun_linalg_ane_info, "(linalg/ane-info &opt probe?)",
               "Local-only prototype metadata, not ANE hardware attestation. Pass false to skip probing.") {
    bender_arity(argc, 0, 1);
    bool probe = argc == 0 || bender_truthy(argv[0]);
    bool built = false;
    BenderANEInfo info = {0};
    const char *reason = "private ANE prototype was not built for this runtime";
#ifdef LINALG_ANE_BUILT
    built = true;
    BenderANEError error = {0};
    reason = "private API not probed";
    if (probe) {
        if (bender_ane_info(&info, &error) == BENDER_ANE_OK)
            reason = "private API passed ABI checks; hardware execution is not independently verified";
        else
            reason = error.message;
    }
#endif
    BenderKV *st = bender_struct_begin(15);
#define ANE_FIELD(key, val) bender_struct_put(st, bender_ckeywordv(key), (val))
    ANE_FIELD("built", bender_wrap_boolean(built));
    ANE_FIELD("probe-requested", bender_wrap_boolean(built && probe));
    ANE_FIELD("available", bender_wrap_false());
    ANE_FIELD("framework-present", built && probe ? bender_wrap_boolean(info.framework_present) : bender_wrap_nil());
    ANE_FIELD("private-api-compatible", built && probe ? bender_wrap_boolean(info.api_compatible) : bender_wrap_nil());
    ANE_FIELD("hardware", bender_ckeywordv("unknown"));
    ANE_FIELD("storage-dtype", bender_ckeywordv("f32"));
    ANE_FIELD("compute-precision", bender_ckeywordv("fp16"));
    ANE_FIELD("cached-models", bender_wrap_number(info.cached_models));
    ANE_FIELD("model-cache-limit", bender_wrap_number(BENDER_ANE_CACHE_MAX));
    ANE_FIELD("compile-attempts", bender_wrap_number(info.compile_attempts));
    ANE_FIELD("compile-attempt-limit", bender_wrap_number(BENDER_ANE_ATTEMPTS_MAX));
    ANE_FIELD("successful-private-evaluations", bender_wrap_number((double)info.successful_evaluations));
    ANE_FIELD("completed-matmuls", bender_wrap_number((double)info.completed_matmuls));
    ANE_FIELD("reason", bender_cstringv(reason));
#undef ANE_FIELD
    return bender_wrap_struct(bender_struct_end(st));
}

#ifdef LINALG_ANE_BUILT
static size_t linalg_ane_dimension(const Bender *argv, int32_t index) {
    double n = bender_getnumber(argv, index);
    if (!(n >= 1 && n <= BENDER_ANE_DIM_MAX) || (double)(size_t)n != n)
        bender_panic("linalg: ANE dimensions must be integers in [1, 2048]");
    return (size_t)n;
}

static const float *linalg_ane_owned_f32(Bender value, size_t length) {
    void *data;
    int64_t count;
    int f64, foreign_nan;
    if (!bender_tvec_raw(value, &data, &count, &f64, &foreign_nan) || f64 ||
        !((BenderTVec *)bender_unwrap_abstract(value))->block)
        bender_panic("linalg: ANE matmul requires owning f32 typed-vector storage");
    if (count != (int64_t)length || !data)
        bender_panic("linalg: ANE matmul vector lengths must exactly match matrix dimensions");
    return data;
}
#endif

BENDER_CORE_FN(cfun_linalg_ane_matmul, "(linalg/ane-matmul a b m k n)",
               "Local-only prototype: synchronous row-major f32 buffers, fp16 MIL computation, no CPU fallback.") {
    bender_fixarity(argc, 5);
#ifdef LINALG_ANE_BUILT
    size_t m = linalg_ane_dimension(argv, 2), k = linalg_ane_dimension(argv, 3), n = linalg_ane_dimension(argv, 4);
    /* Operand arguments remain VM roots; the bridge cannot call the VM or GC.
     * The sole returned owner is a normal VM f32 vector, not a native handle. */
    (void)linalg_ane_owned_f32(argv[0], m * k);
    (void)linalg_ane_owned_f32(argv[1], k * n);
    void *output;
    Bender result = bender_tvec_new_raw_f32((int64_t)(m * n), &output);
    const float *a = linalg_ane_owned_f32(argv[0], m * k);
    const float *b = linalg_ane_owned_f32(argv[1], k * n);
    BenderANEError error = {0};
    if (bender_ane_matmul(a, m * k, b, k * n, output, m * n, m, k, n, &error) != BENDER_ANE_OK)
        bender_panicf("linalg: ANE [%d]: %s", (int)error.status, error.message);
    return result;
#else
    (void)argv;
    bender_panic("linalg: private ANE prototype was not built for this runtime");
#endif
}

void bender_lib_linalg_ane(BenderTable *env) {
    BenderRegExt cfuns[] = {
        BENDER_CORE_REG("linalg/ane-info", cfun_linalg_ane_info),
        BENDER_CORE_REG("linalg/ane-matmul", cfun_linalg_ane_matmul),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, cfuns);
}

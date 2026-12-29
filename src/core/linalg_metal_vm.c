/* AI-authored VM boundary for synchronous f32 Metal storage and GEMM. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "linalg_rt.h"
#include "linalg_metal.h"
#include "tvec.h"
#endif
#include <inttypes.h>
#include <stdio.h>

#if defined(BENDER_APPLE) && defined(BENDER_LINALG_METAL) && !defined(BENDER_BOOTSTRAP)
#define LINALG_METAL_BUILT 1

/* Ordinary VM-local abstract. There are no VM children to mark and no
 * marshal/unmarshal hooks (even the unsafe threaded marshal path refuses
 * non-threaded abstracts). The finalizer just drops the native reference. */
typedef struct {
    BenderMetalBuffer *native;
    uint64_t vm_id;
    size_t count;
} LinalgMetalOwner;

static int linalg_metal_gc(void *p, size_t size) {
    (void) size;
    bender_metal_release(((LinalgMetalOwner *)p)->native);
    return 0;
}

static const BenderAbstractType linalg_metal_buffer_type = {
    "linalg/metal-buffer", linalg_metal_gc, BENDER_ATEND_GC
};

static LinalgMetalOwner *linalg_metal_new_owner(size_t count) {
    LinalgMetalOwner *p = bender_abstract_begin(&linalg_metal_buffer_type, sizeof(*p));
    p->native = NULL;
    p->vm_id = bender_vm_identity();
    p->count = count;
    bender_abstract_end(p);
    return p;
}

static LinalgMetalOwner *linalg_metal_get_owner(const Bender *argv, int32_t i) {
    LinalgMetalOwner *p = bender_getabstract(argv, i, &linalg_metal_buffer_type);
    if (!p->native || p->vm_id != bender_vm_identity())
        bender_panic("linalg: Metal buffer belongs to a different VM");
    return p;
}

static uint32_t linalg_metal_dim(const Bender *argv, int32_t i) {
    double x = bender_getnumber(argv, i);
    if (!(x >= 0 && x <= UINT32_MAX) || (double)(uint32_t)x != x)
        bender_panic("linalg: Metal dimensions must be nonnegative uint32 integers");
    return (uint32_t) x;
}

static void linalg_metal_check_bytes(uint64_t count) {
    if (count > UINT32_MAX || count > SIZE_MAX / sizeof(float))
        bender_panic("linalg: f32 Metal buffer exceeds addressable bounds");
}

static Bender linalg_metal_finish_owner(LinalgMetalOwner *p, const BenderMetalError *error) {
    if (!p->native) bender_panicf("linalg: %s", error->message);
    bender_gcpressure(p->count ? p->count * sizeof(float) : sizeof(float));
    return bender_wrap_abstract(p);
}
#endif

static Bender linalg_gpu_info(int mps) {
#ifdef LINALG_METAL_BUILT
    BenderMetalError error = {0};
    BenderMetalInfo info;
    if (mps ? bender_mps_info(&info, &error) : bender_metal_info(&info, &error)) {
        char registry[19];
        snprintf(registry, sizeof(registry), "0x%016" PRIx64, info.registry_id);
        BenderKV *st = bender_struct_begin(mps ? 7 : 6);
        bender_struct_put(st, bender_ckeywordv("available"), bender_wrap_true());
        if (mps) bender_struct_put(st, bender_ckeywordv("backend"), bender_ckeywordv("mps-matrix-multiplication"));
        bender_struct_put(st, bender_ckeywordv("name"), bender_cstringv(info.name));
        bender_struct_put(st, bender_ckeywordv("registry-id"), bender_cstringv(registry));
        bender_struct_put(st, bender_ckeywordv("unified-memory"), bender_wrap_boolean(info.unified_memory));
        bender_struct_put(st, bender_ckeywordv("max-buffer-length"), bender_wrap_number((double)info.max_buffer_length));
        bender_struct_put(st, bender_ckeywordv("completed-matmuls"), bender_wrap_number((double)info.completed_matmuls));
        return bender_wrap_struct(bender_struct_end(st));
    }
    const char *reason = error.message;
#else
    const char *reason = mps ? "MPS backend was not built for this runtime"
                             : "Metal backend was not built for this runtime";
#endif
    BenderKV *st = bender_struct_begin(2);
    bender_struct_put(st, bender_ckeywordv("available"), bender_wrap_false());
    bender_struct_put(st, bender_ckeywordv("reason"), bender_cstringv(reason));
    return bender_wrap_struct(bender_struct_end(st));
}

BENDER_CORE_FN(cfun_linalg_metal_info, "(linalg/metal-info)",
               "Internal: capability, system Metal device properties, completed compute commands.") {
    (void) argv;
    bender_fixarity(argc, 0);
    return linalg_gpu_info(0);
}

BENDER_CORE_FN(cfun_linalg_mps_info, "(linalg/mps-info)",
               "Internal: MPS capability, system Metal device properties, completed MPS matrix products.") {
    (void) argv;
    bender_fixarity(argc, 0);
    return linalg_gpu_info(1);
}

BENDER_CORE_FN(cfun_linalg_metal_upload, "(linalg/metal-upload f32-tvec)",
               "Internal: synchronously copy an owning or borrowed f32 vector to a new Metal buffer.") {
    bender_fixarity(argc, 1);
#ifdef LINALG_METAL_BUILT
    void *data;
    int64_t count;
    int f64, foreign_nan;
    if (!bender_tvec_raw(argv[0], &data, &count, &f64, &foreign_nan) || f64)
        bender_panic("linalg: Metal upload requires an f32 typed vector");
    linalg_metal_check_bytes((uint64_t)count);
    LinalgMetalOwner *p = linalg_metal_new_owner((size_t)count);
    BenderMetalError error = {0};
    p->native = bender_metal_upload(data, p->count, &error);
    return linalg_metal_finish_owner(p, &error);
#else
    (void) argv;
    bender_panic("linalg: device :metal is not available in this build");
#endif
}

BENDER_CORE_FN(cfun_linalg_metal_readback, "(linalg/metal-readback buffer)",
               "Internal: synchronously read a Metal buffer into a new owning f32 vector.") {
    bender_fixarity(argc, 1);
#ifdef LINALG_METAL_BUILT
    LinalgMetalOwner *p = linalg_metal_get_owner(argv, 0);
    void *data;
    Bender result = bender_tvec_new_raw_f32((int64_t)p->count, &data);
    BenderMetalError error = {0};
    if (!bender_metal_readback(p->native, data, p->count, &error))
        bender_panicf("linalg: %s", error.message);
    return result;
#else
    (void) argv;
    bender_panic("linalg: device :metal is not available in this build");
#endif
}

BENDER_CORE_FN(cfun_linalg_metal_readback_range, "(linalg/metal-readback-range buffer start count)",
               "Internal: synchronously read an in-bounds f32 range into an owning vector.") {
    bender_fixarity(argc, 3);
#ifdef LINALG_METAL_BUILT
    LinalgMetalOwner *p = linalg_metal_get_owner(argv, 0);
    size_t start = linalg_metal_dim(argv, 1), count = linalg_metal_dim(argv, 2);
    if (start > p->count || count > p->count - start)
        bender_panic("linalg: Metal readback range exceeds the buffer");
    void *data;
    Bender result = bender_tvec_new_raw_f32((int64_t)count, &data);
    BenderMetalError error = {0};
    if (!bender_metal_readback_range(p->native, data, start, count, &error))
        bender_panicf("linalg: %s", error.message);
    return result;
#else
    (void) argv;
    bender_panic("linalg: device :metal is not available in this build");
#endif
}

BENDER_CORE_FN(cfun_linalg_metal_copy_range, "(linalg/metal-copy-range buffer start count)",
               "Internal: synchronously copy an f32 range into a new private Metal buffer.") {
    bender_fixarity(argc, 3);
#ifdef LINALG_METAL_BUILT
    LinalgMetalOwner *p = linalg_metal_get_owner(argv, 0);
    size_t start = linalg_metal_dim(argv, 1), count = linalg_metal_dim(argv, 2);
    if (start > p->count || count > p->count - start)
        bender_panic("linalg: Metal copy range exceeds the buffer");
    LinalgMetalOwner *result = linalg_metal_new_owner(count);
    BenderMetalError error = {0};
    result->native = bender_metal_copy_range(p->native, start, count, &error);
    return linalg_metal_finish_owner(result, &error);
#else
    (void) argv;
    bender_panic("linalg: device :metal is not available in this build");
#endif
}

BENDER_CORE_FN(cfun_linalg_metal_copy_rows, "(linalg/metal-copy-rows buffer start rows cols pitch)",
               "Internal: synchronously pack nonoverlapping f32 rows into private Metal storage.") {
    bender_fixarity(argc, 5);
#ifdef LINALG_METAL_BUILT
    LinalgMetalOwner *p = linalg_metal_get_owner(argv, 0);
    size_t start = linalg_metal_dim(argv, 1), rows = linalg_metal_dim(argv, 2);
    size_t cols = linalg_metal_dim(argv, 3), pitch = linalg_metal_dim(argv, 4);
    if (!rows || rows > BENDER_METAL_COPY_MAX_ROWS || !cols || pitch < cols ||
            start > p->count || cols > p->count - start ||
            rows - 1 > (p->count - start - cols) / pitch)
        bender_panic("linalg: Metal row copy has invalid dimensions or exceeds the buffer");
    LinalgMetalOwner *result = linalg_metal_new_owner(rows * cols);
    BenderMetalError error = {0};
    result->native = bender_metal_copy_rows(p->native, start, rows, cols, pitch, &error);
    return linalg_metal_finish_owner(result, &error);
#else
    (void) argv;
    bender_panic("linalg: device :metal is not available in this build");
#endif
}

static Bender linalg_gpu_matmul(const Bender *argv, int mps) {
#ifdef LINALG_METAL_BUILT
    LinalgMetalOwner *a = linalg_metal_get_owner(argv, 0);
    LinalgMetalOwner *b = linalg_metal_get_owner(argv, 1);
    uint32_t m = linalg_metal_dim(argv, 2), k = linalg_metal_dim(argv, 3), n = linalg_metal_dim(argv, 4);
    uint64_t count = (uint64_t)m * n;
    linalg_metal_check_bytes(count);
    LinalgMetalOwner *c = linalg_metal_new_owner((size_t)count);
    BenderMetalError error = {0};
    c->native = mps ? bender_mps_matmul(a->native, b->native, m, k, n, NULL, &error)
                    : bender_metal_matmul(a->native, b->native, m, k, n, NULL, &error);
    return linalg_metal_finish_owner(c, &error);
#else
    (void) argv;
    bender_panic(mps ? "linalg: device :mps is not available in this build"
                     : "linalg: device :metal is not available in this build");
#endif
}

BENDER_CORE_FN(cfun_linalg_metal_matmul, "(linalg/metal-matmul a b m k n)",
               "Internal: synchronous row-major f32 Metal GEMM into a new Metal buffer.") {
    bender_fixarity(argc, 5);
    return linalg_gpu_matmul(argv, 0);
}

BENDER_CORE_FN(cfun_linalg_mps_matmul, "(linalg/mps-matmul a b m k n)",
               "Internal: synchronous row-major f32 MPSMatrixMultiplication into a new Metal buffer.") {
    bender_fixarity(argc, 5);
    return linalg_gpu_matmul(argv, 1);
}

#ifdef LINALG_METAL_BUILT
typedef struct {
    BenderMpsNormPlan *native;
    uint64_t vm_id, runs;
} LinalgMpsPlanOwner;

static int linalg_mps_plan_gc(void *p, size_t size) {
    (void)size;
    bender_mps_plan_destroy(((LinalgMpsPlanOwner *)p)->native);
    return 0;
}

static const BenderAbstractType linalg_mps_plan_type = {
    "ml/mps-plan", linalg_mps_plan_gc, BENDER_ATEND_GC
};

static LinalgMpsPlanOwner *linalg_mps_plan_get(const Bender *argv) {
    LinalgMpsPlanOwner *p = bender_getabstract(argv, 0, &linalg_mps_plan_type);
    if (!p->native || p->vm_id != bender_vm_identity()) bender_panic("ml: invalid MPSGraph plan owner");
    return p;
}
#endif

BENDER_CORE_FN(cfun_ml_mps_plan_available, "(ml/private-mps-plan-available)",
               "Internal: check hardware and OS prerequisites for MPSGraph plans.") {
    (void)argv;
    bender_fixarity(argc, 0);
#ifdef LINALG_METAL_BUILT
    return bender_wrap_boolean(bender_mps_plan_available());
#else
    return bender_wrap_false();
#endif
}

BENDER_CORE_FN(cfun_ml_mps_plan_compile, "(ml/private-mps-plan-compile rows width epsilon)",
               "Internal: compile a resident MPSGraph normalization and residual executable.") {
    bender_fixarity(argc, 3);
#ifdef LINALG_METAL_BUILT
    uint32_t rows = linalg_metal_dim(argv, 0), width = linalg_metal_dim(argv, 1);
    float eps = (float)bender_getnumber(argv, 2);
    LinalgMpsPlanOwner *p = bender_abstract_begin(&linalg_mps_plan_type, sizeof(*p));
    *p = (LinalgMpsPlanOwner){NULL, bender_vm_identity(), 0};
    bender_abstract_end(p);
    BenderMetalError error = {0};
    p->native = bender_mps_plan_compile(rows, width, eps, &error);
    if (!p->native) bender_panicf("ml: %s", error.message);
    return bender_wrap_abstract(p);
#else
    (void)argv;
    bender_panic("ml: MPSGraph plans were not built for this runtime");
#endif
}

BENDER_CORE_FN(cfun_ml_mps_plan_run, "(ml/private-mps-plan-run plan input residual)",
               "Internal: execute a resident graph and return ordered Metal buffer owners.") {
    bender_fixarity(argc, 3);
#ifdef LINALG_METAL_BUILT
    LinalgMpsPlanOwner *p = linalg_mps_plan_get(argv);
    LinalgMetalOwner *x = linalg_metal_get_owner(argv, 1), *r = linalg_metal_get_owner(argv, 2);
    LinalgMetalOwner *a = linalg_metal_new_owner(x->count), *b = linalg_metal_new_owner(x->count);
    BenderMetalError error = {0};
    if (!bender_mps_plan_run(p->native, x->native, r->native, &a->native, &b->native, &error))
        bender_panicf("ml: %s", error.message);
    p->runs++;
    Bender *pair = bender_tuple_begin(2);
    pair[0] = linalg_metal_finish_owner(a, &error);
    pair[1] = linalg_metal_finish_owner(b, &error);
    return bender_wrap_tuple(bender_tuple_end(pair));
#else
    (void)argv;
    bender_panic("ml: MPSGraph plans were not built for this runtime");
#endif
}

BENDER_CORE_FN(cfun_ml_mps_plan_runs, "(ml/private-mps-plan-runs plan)",
               "Internal: return the number of successfully completed invocations.") {
    bender_fixarity(argc, 1);
#ifdef LINALG_METAL_BUILT
    return bender_wrap_number((double)linalg_mps_plan_get(argv)->runs);
#else
    (void)argv;
    bender_panic("ml: MPSGraph plans were not built for this runtime");
#endif
}

#include "linalg_mps_training_vm.inc"

void bender_lib_linalg_metal(BenderTable *env) {
    BenderRegExt cfuns[] = {
        BENDER_CORE_REG("linalg/metal-info", cfun_linalg_metal_info),
        BENDER_CORE_REG("linalg/metal-upload", cfun_linalg_metal_upload),
        BENDER_CORE_REG("linalg/metal-readback", cfun_linalg_metal_readback),
        BENDER_CORE_REG("linalg/metal-readback-range", cfun_linalg_metal_readback_range),
        BENDER_CORE_REG("linalg/metal-copy-range", cfun_linalg_metal_copy_range),
        BENDER_CORE_REG("linalg/metal-copy-rows", cfun_linalg_metal_copy_rows),
        BENDER_CORE_REG("linalg/metal-matmul", cfun_linalg_metal_matmul),
        BENDER_CORE_REG("linalg/mps-info", cfun_linalg_mps_info),
        BENDER_CORE_REG("linalg/mps-matmul", cfun_linalg_mps_matmul),
        BENDER_CORE_REG("ml/private-mps-plan-available", cfun_ml_mps_plan_available),
        BENDER_CORE_REG("ml/private-mps-plan-compile", cfun_ml_mps_plan_compile),
        BENDER_CORE_REG("ml/private-mps-plan-run", cfun_ml_mps_plan_run),
        BENDER_CORE_REG("ml/private-mps-plan-runs", cfun_ml_mps_plan_runs),
        BENDER_CORE_REG("ml/private-mps-graph-compile", cfun_ml_graph_compile),
        BENDER_CORE_REG("ml/private-mps-graph-run", cfun_ml_graph_run),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, cfuns);
}

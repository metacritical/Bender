/* AI-authored standalone qualification of the Metal and MPS compute bridge. */
#include "../../src/core/linalg_metal.h"
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "line %d: %s failed: %s\n", __LINE__, #cond, error.message); \
        return 1; \
    } \
} while (0)

static int test_readback_range(void) {
    BenderMetalError error = {0};
    /* The upload/readback bridge copies binary32 bytes without FP arithmetic.
     * Include -0, +0, a finite noninteger, and a quiet NaN payload. */
    static const uint32_t input[] = {
        UINT32_C(0x41200000), UINT32_C(0x80000000), UINT32_C(0x00000000),
        UINT32_C(0x3f400000), UINT32_C(0x7fc12345), UINT32_C(0xc0e00000)
    };
    enum { total = sizeof(input) / sizeof(input[0]), interior = total - 2 };
    const uint32_t guard = UINT32_C(0xdeadbeef);
    uint32_t dst[total + 2];
    BenderMetalBuffer *buf = bender_metal_upload(input, total, &error);
    REQUIRE(buf);
    for (size_t i = 0; i < total + 2; ++i) dst[i] = guard;

    REQUIRE(bender_metal_readback_range(buf, dst + 1, 1, interior, &error));
    REQUIRE(!memcmp(dst + 1, input + 1, interior * sizeof(input[0])));
    REQUIRE(dst[0] == guard && dst[interior + 1] == guard);
    for (size_t i = 0; i < total + 2; ++i) dst[i] = guard;
    REQUIRE(bender_metal_readback_range(buf, dst + 1, total - 1, 1, &error));
    REQUIRE(dst[0] == guard && dst[1] == input[total - 1] && dst[2] == guard);
    REQUIRE(bender_metal_readback_range(buf, NULL, total, 0, &error));
    REQUIRE(bender_metal_readback_range(buf, NULL, 0, 0, &error));

    /* Rejected requests must leave the destination unchanged. */
    for (size_t i = 0; i < total + 2; ++i) dst[i] = guard;
    REQUIRE(!bender_metal_readback_range(buf, dst + 1, total, 1, &error));
    REQUIRE(!bender_metal_readback_range(buf, dst + 1, total - 1, 2, &error));
    REQUIRE(!bender_metal_readback_range(buf, NULL, total + 1, 0, &error));
    REQUIRE(!bender_metal_readback_range(buf, dst + 1, SIZE_MAX, 2, &error));
    REQUIRE(!bender_metal_readback_range(buf, dst + 1, 1, SIZE_MAX, &error));
    REQUIRE(!bender_metal_readback_range(buf, NULL, 1, 1, &error));
    REQUIRE(!bender_metal_readback_range(NULL, dst + 1, 0, 1, &error));
    REQUIRE(!bender_metal_readback_range(NULL, NULL, 0, 0, &error));
    REQUIRE(!bender_metal_readback(buf, dst + 1, total - 1, &error));
    REQUIRE(!bender_metal_readback(buf, dst + 1, total + 1, &error));
    REQUIRE(!bender_metal_readback(buf, NULL, 0, &error));
    for (size_t i = 0; i < total + 2; ++i) REQUIRE(dst[i] == guard);

    REQUIRE(bender_metal_readback(buf, dst + 1, total, &error));
    REQUIRE(!memcmp(dst + 1, input, sizeof(input)));
    REQUIRE(dst[0] == guard && dst[total + 1] == guard);
    bender_metal_release(buf);
    return 0;
}

static int test_copy_range(void) {
    BenderMetalError error = {0};
    BenderMetalInfo before, after, mps_before, mps_after;
    REQUIRE(bender_metal_info(&before, &error));
    const int has_mps = bender_mps_info(&mps_before, &error);
    REQUIRE(has_mps || error.capability_missing);

    /* A blit preserves binary32 storage, including signs and NaN payloads. */
    static const uint32_t input[] = {
        UINT32_C(0x41200000), UINT32_C(0x80000000), UINT32_C(0x00000000),
        UINT32_C(0x3f400000), UINT32_C(0x7fc12345), UINT32_C(0xc0e00000)
    };
    enum { total = sizeof(input) / sizeof(input[0]), interior = total - 2 };
    BenderMetalBuffer *buf = bender_metal_upload(input, total, &error);
    REQUIRE(buf);
    REQUIRE(!bender_metal_copy_range(buf, total, 1, &error));
    REQUIRE(!bender_metal_copy_range(buf, total - 1, 2, &error));
    REQUIRE(!bender_metal_copy_range(buf, total + 1, 0, &error));
    REQUIRE(!bender_metal_copy_range(buf, SIZE_MAX, 2, &error));
    REQUIRE(!bender_metal_copy_range(buf, 1, SIZE_MAX, &error));
    REQUIRE(!bender_metal_copy_range(NULL, 0, 0, &error));

    BenderMetalBuffer *copy = bender_metal_copy_range(buf, 1, interior, &error);
    BenderMetalBuffer *empty = bender_metal_copy_range(buf, total, 0, &error);
    REQUIRE(copy && empty && copy != buf && empty != buf && empty != copy);
    bender_metal_release(buf);

    const uint32_t guard = UINT32_C(0xdeadbeef);
    uint32_t out[interior + 2];
    for (size_t i = 0; i < interior + 2; ++i) out[i] = guard;
    REQUIRE(bender_metal_readback(copy, out + 1, interior, &error));
    REQUIRE(!memcmp(out + 1, input + 1, interior * sizeof(input[0])));
    REQUIRE(out[0] == guard && out[interior + 1] == guard);
    uint32_t untouched = guard;
    REQUIRE(bender_metal_readback(empty, NULL, 0, &error));
    REQUIRE(bender_metal_readback(empty, &untouched, 0, &error));
    REQUIRE(!bender_metal_readback(empty, &untouched, 1, &error));
    REQUIRE(untouched == guard);
    bender_metal_release(copy);
    bender_metal_release(empty);

    REQUIRE(bender_metal_info(&after, &error));
    REQUIRE(after.completed_matmuls == before.completed_matmuls);
    if (has_mps) {
        REQUIRE(bender_mps_info(&mps_after, &error));
        REQUIRE(mps_after.completed_matmuls == mps_before.completed_matmuls);
    }
    return 0;
}

static int test_mps(void) {
    BenderMetalInfo mps, metal, after;
    BenderMetalError error = {0};
    if (!bender_mps_info(&mps, &error)) {
        REQUIRE(error.capability_missing);
        printf("MPS SKIP: %s\n", error.message);
        return 0;
    }
    REQUIRE(bender_metal_info(&metal, &error));
    REQUIRE(mps.registry_id == metal.registry_id);
    enum { m = 17, k = 7, n = 13 };
    /* The left matrix describes a packed prefix of the original allocation. */
    float aa[m*k + 3], bb[k*n], cc[m*n];
    for (int i = 0; i < m*k + 3; i++) aa[i] = (i % 23 - 11) / 13.0f;
    for (int i = 0; i < k*n; i++) bb[i] = (i % 11 - 5) / 7.0f;
    BenderMetalBuffer *a = bender_metal_upload(aa, m*k + 3, &error);
    BenderMetalBuffer *b = bender_metal_upload(bb, k*n, &error);
    REQUIRE(a && b);
    BenderMetalCompletion completion;
    REQUIRE(!bender_mps_matmul(a, b, UINT32_MAX, k, n, &completion, &error));
    REQUIRE(completion == BENDER_METAL_NO_COMMAND);
    REQUIRE(!bender_mps_matmul(a, b, m, k + 1, n, &completion, &error));
    REQUIRE(completion == BENDER_METAL_NO_COMMAND);
    BenderMetalBuffer *c = bender_mps_matmul(a, b, m, k, n, &completion, &error);
    REQUIRE(c && completion == BENDER_MPS_COMPUTE_COMPLETED);
    bender_metal_release(a);
    bender_metal_release(b);
    REQUIRE(bender_metal_readback(c, cc, m*n, &error));
    double maximum_error = 0;
    for (int i = 0; i < m; i++) for (int j = 0; j < n; j++) {
        double ref = 0, scale = 0;
        for (int p = 0; p < k; p++) {
            double product = (double)aa[i*k+p] * bb[p*n+j];
            ref += product;
            scale += fabs(product);
        }
        double diff = fabs((double)cc[i*n+j] - ref);
        REQUIRE(diff <= 2 * k * FLT_EPSILON * scale);
        if (maximum_error < diff) maximum_error = diff;
    }
    bender_metal_release(c);
    BenderMetalBuffer *empty = bender_metal_upload(NULL, 0, &error);
    REQUIRE(empty);
    c = bender_mps_matmul(empty, empty, 3, 0, 5, &completion, &error);
    REQUIRE(c && completion == BENDER_METAL_BLIT_COMPLETED);
    REQUIRE(bender_metal_readback(c, cc, 15, &error));
    for (int i = 0; i < 15; i++) REQUIRE(cc[i] == 0 && !signbit(cc[i]));
    bender_metal_release(c);
    REQUIRE(!bender_mps_matmul(empty, empty, UINT32_MAX, 0, UINT32_MAX, &completion, &error));
    REQUIRE(completion == BENDER_METAL_NO_COMMAND);
    c = bender_mps_matmul(empty, empty, 0, 17, 0, &completion, &error);
    REQUIRE(c && completion == BENDER_METAL_NO_COMMAND);
    REQUIRE(bender_metal_readback(c, NULL, 0, &error));
    bender_metal_release(c);
    bender_metal_release(empty);
    REQUIRE(bender_metal_info(&after, &error));
    REQUIRE(after.completed_matmuls == metal.completed_matmuls);
    REQUIRE(bender_mps_info(&after, &error));
    REQUIRE(after.completed_matmuls == mps.completed_matmuls + 1);
    printf("MPSMatrixMultiplication: %s; %dx%d by %dx%d; MTLCommandBufferStatusCompleted; "
           "all %d values match cancellation-aware tolerance; max abs error=%.9g; "
           "MPS counter +1, Metal counter unchanged\n", mps.name, m, k, k, n, m*n, maximum_error);
    return 0;
}

int main(void) {
    BenderMetalInfo info;
    BenderMetalError error = {0};
    if (!bender_metal_info(&info, &error)) {
        if (error.capability_missing) {
            printf("SKIP: %s\n", error.message);
            return 77;
        }
        fprintf(stderr, "FAIL: %s\n", error.message);
        return 1;
    }
    printf("Metal device: %s; registry-id=0x%016" PRIx64 "; unified=%d; max-buffer-length=%zu\n",
           info.name, info.registry_id, info.unified_memory, info.max_buffer_length);
    if (test_readback_range() || test_copy_range()) return 1;
    /* Non-multiple, rectangular extents cross all three tile boundaries.
     * Vary signs and use non-dyadic inputs to exercise rounding/cancellation. */
    enum { m = 17, k = 11, n = 13 };
    float aa[m * k], bb[k * n], cc[m * n], uploaded[m * k];
    for (int i = 0; i < m*k; i++) aa[i] = (i % 23 - 11) / 13.0f;
    for (int i = 0; i < k*n; i++) bb[i] = (i % 11 - 5) / 7.0f;
    BenderMetalBuffer *a = bender_metal_upload(aa, m*k, &error);
    BenderMetalBuffer *b = bender_metal_upload(bb, k*n, &error);
    REQUIRE(a && b);
    REQUIRE(bender_metal_readback(a, uploaded, m*k, &error));
    for (int i = 0; i < m*k; i++) REQUIRE(uploaded[i] == aa[i]);
    REQUIRE(!bender_metal_readback(a, uploaded, m*k-1, &error));
    REQUIRE(!bender_metal_upload(aa, SIZE_MAX, &error));
    BenderMetalCompletion completion;
    REQUIRE(!bender_metal_matmul(a, b, UINT32_MAX, k, n, &completion, &error));
    REQUIRE(completion == BENDER_METAL_NO_COMMAND);
    BenderMetalBuffer *c = bender_metal_matmul(a, b, m, k, n, &completion, &error);
    REQUIRE(c && completion == BENDER_METAL_COMPUTE_COMPLETED);
    bender_metal_release(a);
    bender_metal_release(b);
    REQUIRE(bender_metal_readback(c, cc, m*n, &error));
    double maximum_error = 0;
    for (int i = 0; i < m; i++) for (int j = 0; j < n; j++) {
        double ref = 0, scale = 0;
        for (int p = 0; p < k; p++) {
            double product = (double)aa[i*k+p] * bb[p*n+j];
            ref += product;
            scale += fabs(product);
        }
        double diff = fabs((double)cc[i*n+j] - ref);
        if (diff > maximum_error) maximum_error = diff;
        REQUIRE(diff <= 2 * k * FLT_EPSILON * scale);
    }
    printf("Metal GEMM: MTLCommandBufferStatusCompleted, all %d values match cancellation-aware tolerance; max abs error=%.9g\n",
           m*n, maximum_error);
    bender_metal_release(c);
    BenderMetalBuffer *empty = bender_metal_upload(NULL, 0, &error);
    REQUIRE(empty && bender_metal_readback(empty, NULL, 0, &error));
    c = bender_metal_matmul(empty, empty, 3, 0, 5, &completion, &error);
    REQUIRE(c && completion == BENDER_METAL_BLIT_COMPLETED);
    REQUIRE(bender_metal_readback(c, cc, 15, &error));
    for (int i = 0; i < 15; i++) REQUIRE(cc[i] == 0 && !signbit(cc[i]));
    bender_metal_release(c);
    REQUIRE(!bender_metal_matmul(empty, empty, UINT32_MAX, 0, UINT32_MAX, &completion, &error));
    REQUIRE(completion == BENDER_METAL_NO_COMMAND);
    c = bender_metal_matmul(empty, empty, 0, 17, 0, &completion, &error);
    REQUIRE(c && completion == BENDER_METAL_NO_COMMAND);
    REQUIRE(bender_metal_readback(c, NULL, 0, &error));
    bender_metal_release(c);
    bender_metal_release(empty);
    puts("Metal upload/readback, bounds, zero dimensions and ownership: PASS");
    return test_mps();
}

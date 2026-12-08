/* AI-authored standalone qualification of the actual Metal compute bridge. */
#include "../../src/core/linalg_metal.h"
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "line %d: %s failed: %s\n", __LINE__, #cond, error.message); \
        return 1; \
    } \
} while (0)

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
    return 0;
}

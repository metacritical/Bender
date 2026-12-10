/* AI-authored test-only hooks for synchronous Metal copies and transfers.
 * Count successful bridge calls while using the real device and bridge. */
#include "linalg_metal.h"

static unsigned uploads, readbacks;
static size_t read_elements;
static unsigned empty_ranges;
static unsigned copy_calls;
static size_t copy_elements;

static BenderMetalBuffer *count_upload(const void *src, size_t count, BenderMetalError *error) {
    BenderMetalBuffer *buf = bender_metal_upload(src, count, error);
    if (buf) ++uploads;
    return buf;
}

static int count_readback(const BenderMetalBuffer *buf, void *dst, size_t count, BenderMetalError *error) {
    int ok = bender_metal_readback(buf, dst, count, error);
    if (ok) { ++readbacks; read_elements += count; }
    return ok;
}

static int count_range(const BenderMetalBuffer *buf, void *dst, size_t start, size_t count,
                       BenderMetalError *error) {
    int ok = bender_metal_readback_range(buf, dst, start, count, error);
    if (ok) {
        if (count) { ++readbacks; read_elements += count; }
        else ++empty_ranges;
    }
    return ok;
}

static BenderMetalBuffer *count_copy(const BenderMetalBuffer *buf, size_t start, size_t count,
                                     BenderMetalError *error) {
    BenderMetalBuffer *copy = bender_metal_copy_range(buf, start, count, error);
    if (copy) { ++copy_calls; copy_elements += count; }
    return copy;
}

static BenderMetalBuffer *count_rows(const BenderMetalBuffer *buf, size_t start,
                                     size_t rows, size_t cols, size_t pitch, BenderMetalError *error) {
    BenderMetalBuffer *copy = bender_metal_copy_rows(buf, start, rows, cols, pitch, error);
    if (copy) { ++copy_calls; copy_elements += rows * cols; }
    return copy;
}

#define bender_metal_copy_rows count_rows
#define bender_metal_copy_range count_copy
#define bender_metal_readback_range count_range
#define bender_metal_upload count_upload
#define bender_metal_readback count_readback
#include VJP_AMALGAMATION
#undef bender_metal_copy_rows
#undef bender_metal_copy_range
#undef bender_metal_readback_range
#undef bender_metal_upload
#undef bender_metal_readback

static Bender transfer_counts(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    Bender pair[] = {bender_wrap_number(readbacks), bender_wrap_number(uploads)};
    return bender_wrap_tuple(bender_tuple_n(pair, 2));
}

static Bender range_counts(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    Bender pair[] = {bender_wrap_number((double)read_elements), bender_wrap_number(empty_ranges)};
    return bender_wrap_tuple(bender_tuple_n(pair, 2));
}

static Bender copy_counts(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    Bender pair[] = {bender_wrap_number(copy_calls), bender_wrap_number((double)copy_elements)};
    return bender_wrap_tuple(bender_tuple_n(pair, 2));
}

int main(void) {
    if (bender_init()) return 1;
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    bender_def(env, "fixture-transfer-counts", bender_wrap_cfunction(transfer_counts), NULL);
    bender_def(env, "fixture-range-counts", bender_wrap_cfunction(range_counts), NULL);
    bender_def(env, "fixture-copy-counts", bender_wrap_cfunction(copy_counts), NULL);
    int status = bender_dostring(env, "(dofile \"test/fixtures/linalg-vjp-transfers.ben\")",
                                "gpu-vjp-transfer-driver", NULL);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return status != 0;
}

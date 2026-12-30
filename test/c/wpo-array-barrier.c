/* AI-authored probe for array-store barriers across an AOT/runtime link. */
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <bender.h>

#define BENDER_WPO_UNBOXED_PROBE
#define BENDER_WPO_ARRAY_TRANSFER_PROBE
#include "native.c"

static BenderArray *array_of(int count, const double *elements) {
    BenderArray *array = bender_array(count);
    for (int i = 0; i < count; ++i)
        bender_array_push(array, bender_wrap_number(elements[i]));
    bender_gcroot(bender_wrap_array(array));
    return array;
}

enum ArrayCase { WRITE, TRANSFER, SIGNED_WRITE };

static uint64_t run_case(BenderFunction *fn, enum ArrayCase kind) {
    const int transfer = kind == TRANSFER;
    const double output[] = {1, 9, -1};
    const double input[] = {3, 2, 7};
    const double expected[] = {2, kind == SIGNED_WRITE ? 10 : 3};
    const int count = transfer ? 3 : 2;
    BenderArray *dst = array_of(count, output);
    BenderArray *src = array_of(count, input);
    Bender args[] = {bender_wrap_array(dst), bender_wrap_array(src),
                     bender_wrap_integer(0), bender_wrap_integer(count)};
    BenderFiber *fiber = bender_fiber(fn, 64, transfer ? 4 : kind == SIGNED_WRITE ? 1 : 2, args);
    assert(fiber);
    bender_gcroot(bender_wrap_fiber(fiber));

    const uint64_t before = bender_native_stat(BENDER_NATIVE_STAT_BARRIER_CALLS);
    Bender result;
    assert(bender_continue(fiber, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
    const uint64_t barriers = bender_native_stat(BENDER_NATIVE_STAT_BARRIER_CALLS) - before;
    const double answer = transfer ? 3 : kind == SIGNED_WRITE ? 12 : 0.5;
    assert(bender_u64(result) == bender_u64(bender_wrap_number(answer)));
    assert(dst->count == count && src->count == count);
    for (int i = 0; i < count; ++i) {
        assert(bender_u64(dst->data[i]) ==
               bender_u64(bender_wrap_number(transfer ? input[i] : expected[i])));
        assert(bender_u64(src->data[i]) == bender_u64(bender_wrap_number(input[i])));
    }
    bender_gcunroot(bender_wrap_fiber(fiber));
    bender_gcunroot(bender_wrap_array(src));
    bender_gcunroot(bender_wrap_array(dst));
    return barriers;
}

static Bender load_fixture(BenderTable *env, const char *path) {
    FILE *file = fopen(path, "rb");
    assert(file && !fseek(file, 0, SEEK_END));
    const long size = ftell(file);
    assert(size > 0 && size <= INT32_MAX && !fseek(file, 0, SEEK_SET));
    uint8_t *bytes = malloc((size_t)size);
    assert(bytes && fread(bytes, 1, (size_t)size, file) == (size_t)size);
    assert(!fclose(file));
    Bender functions;
    assert(!bender_dobytes(env, bytes, (int32_t)size, path, &functions));
    free(bytes);
    assert(bender_checktype(functions, BENDER_TUPLE));
    return functions;
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    const Bender functions = load_fixture(env, argv[1]);
    bender_gcroot(functions);
    const Bender *defs = bender_unwrap_tuple(functions);
    assert(bender_tuple_length(defs) == 5);
    BenderFunction *caller = bender_unwrap_function(defs[0]);
    BenderFunction *leaf = bender_unwrap_function(defs[1]);
    BenderFunction *transfer = bender_unwrap_function(defs[2]);
    BenderFunction *signed_caller = bender_unwrap_function(defs[3]);
    BenderFunction *signed_leaf = bender_unwrap_function(defs[4]);

    /* No descriptors are registered for the VM controls. Snapshot the
     * counter around just the invocation, excluding fixture/array setup. */
    bender_native_work_counters(1);
    const uint64_t vm_write = run_case(caller, WRITE);
    const uint64_t vm_transfer = run_case(transfer, TRANSFER);
    const uint64_t vm_i32 = run_case(signed_caller, SIGNED_WRITE);
    assert(!nx_wpo_write_hits && !nx_transferred && !nx_wpo_i32_hits);

    assert(bender_native_register(caller, &WRITE_CALLER_CODE));
    assert(bender_native_register(leaf, &WRITE_LEAF_CODE));
    assert(bender_native_register(transfer, &TRANSFER_CODE));
    assert(bender_native_register(signed_caller, &I32_CALLER_CODE));
    assert(bender_native_register(signed_leaf, &I32_LEAF_CODE));
    const uint64_t aot_write = run_case(caller, WRITE);
    const uint64_t aot_transfer = run_case(transfer, TRANSFER);
    assert(!nx_wpo_i32_hits);
    printf("write %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",
           vm_write, aot_write, nx_wpo_write_hits);
    printf("transfer %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",
           vm_transfer, aot_transfer, nx_transferred);
    const uint64_t aot_i32 = run_case(signed_caller, SIGNED_WRITE);
    printf("i32 %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",
           vm_i32, aot_i32, nx_wpo_i32_hits);
    bender_gcunroot(functions);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}

/* AI-authored linked differential for array reuse and floating-point status. */
#include <assert.h>
#include <fenv.h>
#include "native.c"

static int run(BenderFunction *fn, int native, int offset) {
    if (native) assert(bender_native_register(fn, &ARRAY_REUSE_CODE));
    BenderArray *src = bender_array(3);
    BenderArray *dst = bender_array(2);
    BenderArray *out = bender_array(2);
    bender_array_push(src, bender_wrap_number(2.0));
    bender_array_push(src, bender_wrap_number(-0.0));
    bender_array_push(src, bender_wrap_number(1.0));
    for (int i = 0; i < 2; ++i) {
        bender_array_push(dst, bender_wrap_number(-1.0));
        bender_array_push(out, bender_wrap_number(-1.0));
    }
    Bender args[] = {bender_wrap_array(dst), bender_wrap_array(src),
                     bender_wrap_array(out), bender_wrap_integer(2)};
    BenderFiber *fiber = bender_fiber(fn, 64, 4, args);
    assert(fiber);

    /* Two headers can describe overlapping ranges with different starts.
     * Borrow the storage only for these two in-bounds stores; restore the
     * owning header before allowing collection. */
    int lock = bender_gclock();
    Bender *owned = dst->data;
    int32_t capacity = dst->capacity;
    if (offset >= 0) {
        dst->data = src->data + offset;
        dst->capacity = 2;
    }
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_INVALID));
    Bender result;
    BenderSignal signal = bender_continue(fiber, bender_wrap_nil(), &result);
    int status = fetestexcept(FE_ALL_EXCEPT);
    dst->data = owned;
    dst->capacity = capacity;
    bender_gcunlock(lock);
    assert(signal == BENDER_SIGNAL_OK);
    assert(bender_u64(result) == bender_u64(bender_wrap_integer(2)));
    if (offset >= 0) {
        assert(bender_unwrap_number(src->data[offset]) == 6);
        assert(bender_unwrap_number(src->data[offset + 1]) == (offset ? 10 : 4));
        assert(bender_unwrap_number(out->data[0]) == (offset ? 0.5 : 1.0 / 6.0));
        assert(bender_unwrap_number(out->data[1]) == (offset ? 1.0 / 6.0 : 0.25));
        assert((status & FE_INVALID) && !(status & FE_DIVBYZERO));
        return status;
    }
    assert(bender_u64(src->data[1]) == UINT64_C(0x8000000000000000));
    assert(bender_u64(out->data[0]) == bender_u64(bender_wrap_number(0.5)));
    assert(bender_u64(out->data[1]) == UINT64_C(0xfff0000000000000));
    assert((status & (FE_INVALID | FE_DIVBYZERO)) == (FE_INVALID | FE_DIVBYZERO));
    return status;
}

int main(int argc, char **argv) {
    assert((argc == 2 || argc == 3) && !bender_init());
    int offset = argc == 3 ? argv[2][0] - '0' : -1;
    assert(offset >= -1 && offset <= 1);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    assert(!bender_dostring(env, argv[1], "wpo-array-reuse", NULL));
    Bender binding;
    assert(bender_resolve(env, bender_csymbol("reuse-scan"), &binding));
    BenderFunction *fn = bender_unwrap_function(binding);
    assert(!fn->def->native_code);
    int expected = run(fn, 0, offset);
    assert(run(fn, 1, offset) == expected);
    bender_deinit();
    return 0;
}

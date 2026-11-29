/* AI-authored raw-payload safety test. Compiles against the amalgamation so
 * this can inject otherwise unreachable foreign bits into the private data. */
#include "../../build/c/bender.c"
#include <assert.h>
#include <stdio.h>
int main(void) {
    bender_init();
    BenderTVec *v = tv_new(TV_F64, 1);
    const uint64_t inputs[] = {UINT64_C(0x7ff0000000000001), UINT64_C(0xfff9000000000001), UINT64_C(0xfffa000000000001), UINT64_C(0x3ff0000000000000)};
    for (size_t i = 0; i < sizeof(inputs)/sizeof(*inputs); i++) {
        memcpy(v->data, &inputs[i], 8);
        Bender x = tv_load(v, 0, 0), fast;
        assert(bender_tvec_fast_get(bender_wrap_abstract(v), bender_wrap_integer(0), &fast));
        assert(!memcmp(&x, &fast, sizeof x));
        assert(bender_checktype(x, BENDER_NUMBER));
#ifdef BENDER_NANBOX_64
        uint64_t expected = i == 1 || i == 2 ? UINT64_C(0x7ff8000000000000) : inputs[i];
        assert(x.u64 == expected);
#endif
    }
    BenderTVec *f = tv_new(TV_F32, 1);
    uint32_t raw = UINT32_C(0x7fc12345); memcpy(f->data, &raw, 4);
    assert(bender_checktype(tv_load(f, 0, 0), BENDER_NUMBER));
    bender_deinit(); puts("AI-authored tvec NaN payload fixture passed");
    return 0;
}

/* AI-authored: compare signed zero with and without the registered strip. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <float.h>
#include <inttypes.h>
#include <stdio.h>
#include NATIVE_EXECUTOR_C

#include "native-int-ranges-support.h"
#ifdef BENDER_TEST_INT_RANGES_SUPPORTED
static int check(BenderTable *env, const char *name, const char *source,
                 const BenderNativeCode *code, const unsigned long *exits,
                 const unsigned long *spec_entries) {
    Bender value;
    assert(!bender_dostring(env, source, name, &value));
    bender_gcroot(value);
    BenderFunction *fn = bender_unwrap_function(value);

    const int inputs[] = {-3, 3};
    for (size_t i = 0; i < sizeof(inputs) / sizeof(*inputs); ++i) {
        uint64_t bits[2];
        for (int native = 0; native < 2; ++native) {
            fn->def->native_code = NULL;
            if (native) assert(bender_native_register(fn, code));
            BenderArray *out = bender_array(2);
            bender_array_push(out, bender_wrap_nil());
            bender_array_push(out, bender_wrap_nil());
            Bender args[] = {bender_wrap_integer(inputs[i]), bender_wrap_array(out), bender_wrap_integer(2)};
            bender_gcroot(args[1]);
            Bender ret;
            const unsigned long before = *exits;
            const unsigned long spec_before = spec_entries ? *spec_entries : 0;
            assert(bender_pcall(fn, 3, args, &ret, NULL) == BENDER_SIGNAL_OK);
            assert(*exits == before + native);
            assert(!spec_entries || *spec_entries == spec_before + native);
            assert(out->count == 2);
            for (int j = 0; j < out->count; ++j) {
                assert(bender_checktype(out->data[j], BENDER_NUMBER));
                if (j == 0) bits[native] = out->data[j].u64;
                else assert(out->data[j].u64 == bits[native]);
            }
            bender_gcunroot(args[1]);
        }
        assert(bits[0] == bender_wrap_number(inputs[i] < 0 ? -0.0 : 0.0).u64);
        if (bits[1] != bits[0]) {
            fprintf(stderr, "%s branch x=%d: interpreter bits=%016" PRIx64
                            ", native bits=%016" PRIx64 "\n", name, inputs[i], bits[0], bits[1]);
            return 1;
        }
    }
    bender_gcunroot(value);
    printf("PASS %s successors: native strip preserves both zero signs\n", name);
    return 0;
}

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    const int status = check(env, "coincident", coincident_source, &nx_999_code,
                             &nxls_nx_999_1_probe_[1], NULL) ||
                       check(env, "distinct", distinct_source, &nx_998_code,
                             &nxls_nx_998_1_probe_[1], &nxls_nx_998_1_spec_probe_[0]);
    bender_deinit();
    return status;
}
#else
int main(void) {
    puts("SKIP coincident successor: general loop strips are not supported");
    return 0;
}
#endif

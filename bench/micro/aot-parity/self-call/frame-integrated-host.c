/* AI-authored untimed host for both the unmodified and audited archive. */
#include "state.h"
#include "native_fib_frame.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef FIB_FRAME_AUDIT
void fib_frame_proof(BenderFunction *, BenderFunction *, const char *);
#endif

/* The pinned descriptor is a known symbol; a generated one is static in the
 * image's native.c, so only its presence is checked here. */
#ifdef FIB_GEN_DESC
#define FIB_ATTACHED(f, on) ((on) ? (f)->def->native_code != NULL : (f)->def->native_code == NULL)
#else
#define FIB_ATTACHED(f, on) ((f)->def->native_code == ((on) ? &bender_native_fib_frame_code : NULL))
#endif

static BenderFunction *binding(BenderTable *env, const char *name) {
    Bender value = bender_table_get(env, bender_ckeywordv(name));
    assert(bender_checktype(value, BENDER_FUNCTION));
    return bender_unwrap_function(value);
}

int fib_frame_integrated_host(BenderTable *env, int argc, char **argv) {
    BenderFunction *f = binding(env, "frame-tier-fib");
    assert(argc >= 2 && bender_vm.native_continuation && !bender_vm.profile_table);
    assert(f->def->native_code == NULL);
    int enabled = bender_native_try_attach(f->def);
    assert(enabled == !!strcmp(argv[1], "control"));
    assert(FIB_ATTACHED(f, enabled));
    printf("{\"descriptor_attached\":%s}\n", enabled ? "true" : "false");
    if (!strcmp(argv[1], "vector") || !strcmp(argv[1], "control")) {
        assert(argc == 3);
        FILE *vector = fopen(argv[2], "wb");
        assert(vector);
        for (int n = 0; n <= 20; ++n) {
            Bender arg = bender_wrap_number(n), result;
            BenderFiber *worker = bender_fiber(f, 64, 1, &arg);
            assert(worker);
            bender_gcroot(bender_wrap_fiber(worker));
            BenderSignal sig;
            do {
                sig = bender_continue(worker, bender_wrap_nil(), &result);
            } while (sig == BENDER_SIGNAL_INTERRUPT);
            assert(sig == BENDER_SIGNAL_OK);
            uint64_t bits = bender_u64(result);
            for (int j = 0; j < 8; ++j) assert(fputc((int)((bits >> (8 * j)) & 255), vector) != EOF);
            bender_gcunroot(bender_wrap_fiber(worker));
        }
        assert(!fclose(vector));
        assert(FIB_ATTACHED(f, enabled));
#ifdef FIB_FRAME_AUDIT
    } else if (!strcmp(argv[1], "proof")) {
        assert(argc == 3 && enabled);
        fib_frame_proof(f, binding(env, "frame-tier-peer"), argv[2]);
#endif
    } else {
        return 2;
    }
    return 0;
}

/* AI-authored amalgam fixture (verifier safety, review M1): a code-cache
 * CLEANUP decode of a cached closure whose funcdef cannot be resolved must
 * not panic. Discarded lane payloads are decoded with the channel lock held
 * (ev.c bender_chan_deinit and the refused-push paths), only to drop their
 * claims. An unresolvable REF (a miss after the producer retired, or a stale
 * generation) decodes to unmarshal_placeholder_def(): no bytecode, no
 * environments. The LB_FUNCTION environment-count check must therefore
 * exempt that placeholder, as unmarshal_one_fiber already does for frames.
 *
 * The fixture builds the exact wire records a producer emits
 *   LB_FUNCTION len LB_FUNCDEF_CACHE_REF gen id envs bclen <env>
 * and decodes them against a cache this VM neither produces nor consumes.
 * cc -O0 -Isrc/include -Isrc/conf test/c/test-cc-cleanup-placeholder.c \
 *   -lm -lpthread -ldl -o build/test-cc-cleanup-placeholder
 */
#include "../../build/c/bender.c"
#include <assert.h>

static int decode_case(const char *name, BenderCodeCache *cc, int32_t gen) {
    /* One closure, one captured environment (off-stack, one value: 5). */
    uint8_t bytes[] = {
        LB_FUNCTION, 1,
        LB_FUNCDEF_CACHE_REF, (uint8_t) gen, 0 /* id */, 1 /* envs */, 2 /* bclen */,
        0 /* env offset: off stack */, 1 /* env length */, 5 /* the value */
    };
    BenderTryState tstate;
    BenderSignal sig = bender_try(&tstate);
    if (sig == BENDER_SIGNAL_OK) {
        bender_unmarshal_cc_next = cc;
        bender_unmarshal_cc_cleanup = 1;
        Bender out = bender_unmarshal(bytes, sizeof(bytes),
                                      BENDER_MARSHAL_UNSAFE | BENDER_MARSHAL_DECREF,
                                      NULL, NULL);
        bender_restore(&tstate);
        int is_fn = bender_checktype(out, BENDER_FUNCTION);
        int placeholder = is_fn && NULL == bender_unwrap_function(out)->def->bytecode;
        printf("%s: decoded function=%d placeholder=%d\n", name, is_fn, placeholder);
        fflush(stdout);
        bender_collect();
        return is_fn && placeholder;
    }
    bender_restore(&tstate);
    printf("%s: PANIC %s\n", name, bender_checktype(tstate.payload, BENDER_STRING)
           ? (const char *) bender_unwrap_string(tstate.payload) : "(non-string)");
    fflush(stdout);
    return 0;
}

int main(void) {
    assert(!bender_init());
    /* A cache this VM neither produces (producer_vm is not this VM) nor
     * consumes (never bound): every REF against it misses. */
    BenderCodeCache *cc = calloc(1, sizeof(BenderCodeCache));
    assert(cc);
    cc->generation = 7;
    cc->lane_id = 1;
    int ok = 1;
    ok &= decode_case("ref-miss", cc, 7);
    ok &= decode_case("stale-generation", cc, 8);
    free(cc);
    bender_deinit();
    printf("cc-cleanup-placeholder=%s\n", ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}

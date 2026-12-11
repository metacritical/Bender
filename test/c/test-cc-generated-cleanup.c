/* AI-authored benign code-cache lifecycle compatibility. Every image comes
 * from the normal marshal producer: no synthetic or modified wire records.
 * Ordinary DEFINE, acknowledged REF, producer retirement then cleanup decode.
 * Placeholder results are inspected for ownership only, never executed. */
#include CC_GENERATED_AMALGAMATION
#include <assert.h>

static Bender decode_cleanup(BenderCodeCache *cc, BenderBuffer *image) {
    bender_unmarshal_cc_next = cc;
    bender_unmarshal_cc_cleanup = 1;
    return bender_unmarshal(image->data, image->count,
                           BENDER_MARSHAL_UNSAFE | BENDER_MARSHAL_DECREF, NULL, NULL);
}
static void encode(BenderCodeCache *cc, BenderBuffer *image, Bender value) {
    image->count = 0;
    bender_marshal_cc_next = cc;
    bender_marshal(image, value, NULL, BENDER_MARSHAL_UNSAFE);
}
int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender closure;
    assert(!bender_dostring(env, "((fn [x] (fn [] x)) 42)", "generated-cache-cleanup", &closure));
    bender_gcroot(closure);
    BenderBuffer *image = bender_buffer(0);
    bender_gcroot(bender_wrap_buffer(image));
    BenderCodeCache *cc = bender_calloc(1, sizeof(*cc));
    assert(cc);
    cc->generation = 7;
    cc->lane_id = 1;
    cc->producer_vm = &bender_vm;
    bender_atomic_store_release(&cc->producer_live, 1);
    encode(cc, image, closure);
    assert(cc->pcount == 1 && cc->pdefs[0] == bender_unwrap_function(closure)->def);
    Bender defined = decode_cleanup(cc, image);
    bender_gcroot(defined);
    assert(bender_unwrap_function(defined)->def->bytecode);
    assert(bender_unwrap_function(defined)->def->environments_length == 1);
    /* Model the normal install acknowledgement with its published cache bit. */
    bender_atomic_store_release(&cc->acks[0], 1);
    encode(cc, image, closure);
    Bender referenced = decode_cleanup(cc, image);
    bender_gcroot(referenced);
    assert(bender_unwrap_function(referenced)->def == bender_unwrap_function(closure)->def);
    bender_cc_producer_retire(cc);
    Bender discarded = decode_cleanup(cc, image);
    bender_gcroot(discarded);
    assert(!bender_unwrap_function(discarded)->def->bytecode);
    bender_collect();
    bender_code_cache_free(cc);
    bender_deinit();
    puts("AI-authored producer-generated DEFINE/REF/retired cleanup: passed");
    return 0;
}

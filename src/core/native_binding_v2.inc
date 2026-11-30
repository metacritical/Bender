/* AI-authored immutable binding replay. Included after registry record types. */
#ifdef BENDER_NATIVE_EXECUTORS
const BenderNativeCodeV2 *bender_native_v2_binding_code(const BenderNativeBindingV2 *r) {
    return r ? &r->code : NULL;
}
uint64_t bender_native_v2_binding_id(const BenderNativeBindingV2 *r) {
    return r ? r->id : 0;
}
int bender_native_v2_binding_matches(const BenderNativeBindingV2 *r, BenderFuncDef *d) {
#ifdef BENDER_NATIVE_V2_MUTATE_ALLOC
    void *volatile allocation = malloc(1);
    free(allocation);
#endif
#ifdef BENDER_NATIVE_V2_MUTATE_COLLECT
    bender_collect();
#endif
#ifdef BENDER_NATIVE_V2_MUTATE_CALLBACK
    bender_call(NULL, 0, NULL);
#endif
#ifdef BENDER_NATIVE_V2_MUTATE_CACHE
    return r && d;
#endif
#ifdef BENDER_NATIVE_V2_MUTATE_LOCK
    nv2_acquire(); nv2_release();
#endif
    /* Immutable words already passed the full verifier. Replay exact live
     * structure and live symbolmap only: neither path allocates or locks. */
    return r && d && !d->native_code && d->environments_length >= 0 &&
        (uint32_t)d->environments_length == r->code.environments_length &&
        bender_native_matches_proven_words(d, &r->proof);
}
#endif

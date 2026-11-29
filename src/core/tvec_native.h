/* AI-authored native support. Included by tvec.c after authoritative probes.
 * Status zero means no mutation and no exception: retry the original VM PC.
 * No raw pointer or unboxed value escapes these calls. */
BENDER_API int bender_tvec_native_get(Bender x, Bender key, Bender *out) {
    return bender_tvec_fast_get(x, key, out);
}
BENDER_API int bender_tvec_native_put(Bender x, Bender key, Bender value) {
    return bender_tvec_fast_put(x, key, value);
}
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
BENDER_API int bender_tvec_native_put_probe(Bender x, Bender key, Bender value,
        BenderNativeCommitHook commit, void *context) {
    if (!bender_tvec_fast_put(x, key, value)) return 0;
    if (commit) commit(context);
    return 1;
}
#endif
BENDER_API int bender_tvec_native_length(Bender x, Bender *out) {
    return bender_tvec_fast_length(x, out);
}

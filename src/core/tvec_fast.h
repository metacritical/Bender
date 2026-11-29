/* AI-authored VM probes, sharing the authoritative conversion routines.
 * Included only by tvec.c, after tv_try_store. A failed probe never mutates.
 * The test-only compile switch removes all probes without a runtime branch. */
#ifdef BENDER_TEST_TVEC_SLOW
#define TV_FAST_DISABLED 1
#else
#define TV_FAST_DISABLED 0
#endif
static BenderTVec *tv_fast_receiver(Bender x) {
    if (TV_FAST_DISABLED || !bender_checkabstract(x, &tv_type)) return NULL;
    return bender_unwrap_abstract(x);
}
static int tv_fast_index(BenderTVec *v, Bender key, int64_t *i) {
    if (!bender_checktype(key, BENDER_NUMBER)) return 0;
    double d = bender_unwrap_number(key);
    if (!bender_checkint64range(d) || d < 0 || d >= (double)v->length) return 0;
    *i = (int64_t)d;
    return 1;
}
int bender_tvec_fast_get(Bender x, Bender key, Bender *out) {
    BenderTVec *v = tv_fast_receiver(x);
    int64_t i;
    if (!v || !tv_fast_index(v, key, &i)) return 0;
    /* tv_load can raise for wide values. Refuse before the VM commit. */
    if (v->kind == TV_U64 && ((uint64_t *)v->data)[i] > UINT64_C(9007199254740992)) return 0;
    if (v->kind == TV_S64) {
        int64_t s = ((int64_t *)v->data)[i];
        if (s < -INT64_C(9007199254740992) || s > INT64_C(9007199254740992)) return 0;
    }
    *out = tv_load(v, i, 0);
    return 1;
}
int bender_tvec_fast_put(Bender x, Bender key, Bender value) {
    BenderTVec *v = tv_fast_receiver(x);
    int64_t i;
    if (!v || !tv_fast_index(v, key, &i)) return 0;
    /* Test-only mutation seam: deliberately lose the fractional-store check. */
#ifdef BENDER_TEST_TVEC_MUTANT
    if (v->kind < TV_F32 && bender_checktype(value, BENDER_NUMBER))
        value = bender_wrap_number(trunc(bender_unwrap_number(value)));
#endif
    return tv_try_store(v, i, value) == NULL;
}
int bender_tvec_fast_length(Bender x, Bender *out) {
    BenderTVec *v = tv_fast_receiver(x);
    if (!v) return 0;
    *out = bender_wrap_number((double)v->length);
    return 1;
}

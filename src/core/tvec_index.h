/* AI-authored extraction of the shared exact integer index predicate.
 * Refusal precedes payload access. */
TV_INLINE int tv_fast_index(BenderTVec *v, Bender key, int64_t *i) {
    if (!bender_checktype(key, BENDER_NUMBER)) return 0;
    double d = bender_unwrap_number(key);
    if (!bender_checkint64range(d) || d < 0) return 0;
#ifndef BENDER_TEST_TVEC_INLINE_BOUNDS_MUTANT
    if (d >= (double)v->length) return 0;
#endif
    *i = (int64_t)d;
    return 1;
}

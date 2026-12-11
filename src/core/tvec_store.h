/* AI-authored extraction of authoritative store conversions, shared with native C (via num_kind.h). */
TV_INLINE const char *tv_store_error(int status) {
    switch (status) {
        case NUM_KIND_OK: return NULL;
        case NUM_KIND_EXPECTED_NUMBER: return "tvec: expected number";
        case NUM_KIND_EXPECTED_EXACT_INTEGER: return "tvec: expected exact integer";
        case NUM_KIND_EXPECTED_INTEGER: return "tvec: expected integer";
        default: return "tvec: integer out of range";
    }
}
TV_INLINE const char *tv_try_store_integer(BenderTVec *v, int64_t i, uint64_t u, int neg) {
    return tv_store_error(num_kind_store_integer(v->kind, v->data, i, u, neg));
}
TV_INLINE const char *tv_try_store(BenderTVec *v, int64_t i, Bender x) {
    return tv_store_error(num_kind_store(v->kind, v->data, i, x));
}

/* AI-authored shared native/VM probes. No allocation or payload residency.
 * TV_INLINE_RECEIVER is supplied by the embedding translation unit. */
TV_INLINE int tv_inline_get_receiver(BenderTVec *v, Bender key, Bender *out) {
    int64_t i;
    if (!v || !tv_fast_index(v, key, &i)) return 0;
    return tv_try_load(v, i, out);
}
TV_INLINE int tv_inline_get(Bender x, Bender key, Bender *out) {
    return tv_inline_get_receiver(TV_INLINE_RECEIVER(x), key, out);
}
#undef TV_INLINE_RECEIVER

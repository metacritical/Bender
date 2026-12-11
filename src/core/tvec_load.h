/* AI-authored shared non-allocating load semantics. Wide refusal is not a panic (num_kind.h). */
TV_INLINE int tv_try_load(BenderTVec *v, int64_t i, Bender *out) {
    return num_kind_load(v->kind, v->data, i, out);
}

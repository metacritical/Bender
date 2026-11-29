/* AI-authored shared non-allocating load semantics. Wide refusal is not a panic. */
TV_INLINE int tv_try_load(BenderTVec *v, int64_t i, Bender *out) {
    switch (v->kind) {
#define TV_INLINE_LOAD(K,T) case K: *out = bender_wrap_number(((T *)v->data)[i]); return 1;
        TV_INLINE_LOAD(TV_U8,uint8_t) TV_INLINE_LOAD(TV_S8,int8_t)
        TV_INLINE_LOAD(TV_U16,uint16_t) TV_INLINE_LOAD(TV_S16,int16_t)
        TV_INLINE_LOAD(TV_U32,uint32_t) TV_INLINE_LOAD(TV_S32,int32_t)
#undef TV_INLINE_LOAD
        case TV_U64: {
            uint64_t n = ((uint64_t *)v->data)[i];
            if (n > UINT64_C(9007199254740992)) return 0;
            *out = bender_wrap_number((double)n); return 1;
        }
        case TV_S64: {
            int64_t n = ((int64_t *)v->data)[i];
            if (n < -INT64_C(9007199254740992) || n > INT64_C(9007199254740992)) return 0;
            *out = bender_wrap_number((double)n); return 1;
        }
        case TV_F32: *out = bender_wrap_number_safe((double)((float *)v->data)[i]); return 1;
        case TV_F64: *out = bender_wrap_number_safe(((double *)v->data)[i]); return 1;
        default: return 0;
    }
}

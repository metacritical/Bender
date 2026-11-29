/* AI-authored extraction of authoritative store conversions, shared with native C. */
TV_INLINE const char *tv_try_store_integer(BenderTVec *v, int64_t i, uint64_t u, int neg) {
    unsigned bits = 8u * tv_sizes[v->kind];
    int sign = v->kind & 1;
    uint64_t limit = sign ? (UINT64_C(1) << (bits - 1)) : (bits == 64 ? UINT64_MAX : (UINT64_C(1) << bits) - 1);
    if ((!sign && neg) || u > (sign && !neg ? limit - 1 : limit)) return "tvec: integer out of range";
    uint64_t raw = neg ? (uint64_t)0 - u : u;
    switch (v->kind) {
#define STORE(K,T) case K: ((T *)v->data)[i] = (T)raw; break;
        STORE(TV_U8,uint8_t) STORE(TV_S8,int8_t) STORE(TV_U16,uint16_t) STORE(TV_S16,int16_t)
        STORE(TV_U32,uint32_t) STORE(TV_S32,int32_t) STORE(TV_U64,uint64_t) STORE(TV_S64,int64_t)
#undef STORE
    }
    return NULL;
}
TV_INLINE const char *tv_try_store(BenderTVec *v, int64_t i, Bender x) {
    if (v->kind >= TV_F32) {
        if (!bender_checktype(x, BENDER_NUMBER)) return "tvec: expected number";
        double d = bender_unwrap_number(x);
        if (v->kind == TV_F32) {
            /* IEEE binary32 round-to-nearest overflow threshold. */
            double limit = ldexp(1.0, 128) - ldexp(1.0, 103);
            if (d >= limit) ((float *)v->data)[i] = INFINITY;
            else if (d <= -limit) ((float *)v->data)[i] = -INFINITY;
            else if (d > FLT_MAX) ((float *)v->data)[i] = FLT_MAX;
            else if (d < -FLT_MAX) ((float *)v->data)[i] = -FLT_MAX;
            else ((float *)v->data)[i] = (float)d;
        } else ((double *)v->data)[i] = d;
        return NULL;
    }
    uint64_t u = 0; int neg = 0;
    if (bender_checktype(x, BENDER_NUMBER)) {
        double d = bender_unwrap_number(x);
#ifdef BENDER_TEST_TVEC_INLINE_FRACTION_MUTANT
        d = trunc(d);
#endif
        if (!bender_checkint64range(d)) return "tvec: expected exact integer";
        int64_t s = (int64_t)d; neg = s < 0; u = neg ? (uint64_t)(-(s + 1)) + 1 : (uint64_t)s;
#ifdef BENDER_INT_TYPES
    } else if (bender_is_int(x) == BENDER_INT_U64) {
        u = *(uint64_t *)bender_unwrap_abstract(x);
    } else if (bender_is_int(x) == BENDER_INT_S64) {
        int64_t s = *(int64_t *)bender_unwrap_abstract(x); neg = s < 0;
        u = neg ? (uint64_t)(-(s + 1)) + 1 : (uint64_t)s;
#endif
    } else return "tvec: expected integer";
    return tv_try_store_integer(v, i, u, neg);
}

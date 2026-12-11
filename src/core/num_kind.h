/* AI-authored kind-generic numeric conversions (tvec, records; embedded in
 * native C). Kinds are TV_* (tvec_layout.h first); element is
 * ((T *)base)[index]. Status codes let callers word their own errors. */
#ifndef BENDER_NUM_KIND_H
#define BENDER_NUM_KIND_H
enum {
    NUM_KIND_OK = 0,
    NUM_KIND_EXPECTED_NUMBER,
    NUM_KIND_EXPECTED_EXACT_INTEGER,
    NUM_KIND_EXPECTED_INTEGER,
    NUM_KIND_OUT_OF_RANGE
};
TV_INLINE int num_kind_store_integer(int kind, void *base, int64_t index, uint64_t u, int neg) {
    unsigned bits = 8u * tv_sizes[kind];
    int sign = kind & 1;
    uint64_t limit = sign ? (UINT64_C(1) << (bits - 1)) : (bits == 64 ? UINT64_MAX : (UINT64_C(1) << bits) - 1);
    if ((!sign && neg) || u > (sign && !neg ? limit - 1 : limit)) return NUM_KIND_OUT_OF_RANGE;
    uint64_t raw = neg ? (uint64_t)0 - u : u;
    switch (kind) {
#define STORE(K,T) case K: ((T *)base)[index] = (T)raw; break;
        STORE(TV_U8,uint8_t) STORE(TV_S8,int8_t) STORE(TV_U16,uint16_t) STORE(TV_S16,int16_t)
        STORE(TV_U32,uint32_t) STORE(TV_S32,int32_t) STORE(TV_U64,uint64_t) STORE(TV_S64,int64_t)
#undef STORE
    }
    return NUM_KIND_OK;
}
TV_INLINE int num_kind_store(int kind, void *base, int64_t index, Bender x) {
    if (kind >= TV_F32) {
        if (!bender_checktype(x, BENDER_NUMBER)) return NUM_KIND_EXPECTED_NUMBER;
        double d = bender_unwrap_number(x);
        if (kind == TV_F32) {
            /* IEEE binary32 round-to-nearest overflow threshold. */
            double limit = ldexp(1.0, 128) - ldexp(1.0, 103);
            if (d >= limit) ((float *)base)[index] = INFINITY;
            else if (d <= -limit) ((float *)base)[index] = -INFINITY;
            else if (d > FLT_MAX) ((float *)base)[index] = FLT_MAX;
            else if (d < -FLT_MAX) ((float *)base)[index] = -FLT_MAX;
            else ((float *)base)[index] = (float)d;
        } else ((double *)base)[index] = d;
        return NUM_KIND_OK;
    }
    uint64_t u = 0; int neg = 0;
    if (bender_checktype(x, BENDER_NUMBER)) {
        double d = bender_unwrap_number(x);
#ifdef BENDER_TEST_TVEC_INLINE_FRACTION_MUTANT
        d = trunc(d);
#endif
        if (!bender_checkint64range(d)) return NUM_KIND_EXPECTED_EXACT_INTEGER;
        int64_t s = (int64_t)d; neg = s < 0; u = neg ? (uint64_t)(-(s + 1)) + 1 : (uint64_t)s;
#ifdef BENDER_INT_TYPES
    } else if (bender_is_int(x) == BENDER_INT_U64) {
        u = *(uint64_t *)bender_unwrap_abstract(x);
    } else if (bender_is_int(x) == BENDER_INT_S64) {
        int64_t s = *(int64_t *)bender_unwrap_abstract(x); neg = s < 0;
        u = neg ? (uint64_t)(-(s + 1)) + 1 : (uint64_t)s;
#endif
    } else return NUM_KIND_EXPECTED_INTEGER;
    return num_kind_store_integer(kind, base, index, u, neg);
}
TV_INLINE int num_kind_load(int kind, const void *base, int64_t index, Bender *out) {
    switch (kind) {
#define NUM_KIND_LOAD(K,T) case K: *out = bender_wrap_number(((const T *)base)[index]); return 1;
        NUM_KIND_LOAD(TV_U8,uint8_t) NUM_KIND_LOAD(TV_S8,int8_t)
        NUM_KIND_LOAD(TV_U16,uint16_t) NUM_KIND_LOAD(TV_S16,int16_t)
        NUM_KIND_LOAD(TV_U32,uint32_t) NUM_KIND_LOAD(TV_S32,int32_t)
#undef NUM_KIND_LOAD
        case TV_U64: {
            uint64_t n = ((const uint64_t *)base)[index];
            if (n > UINT64_C(9007199254740992)) return 0;
            *out = bender_wrap_number((double)n); return 1;
        }
        case TV_S64: {
            int64_t n = ((const int64_t *)base)[index];
            if (n < -INT64_C(9007199254740992) || n > INT64_C(9007199254740992)) return 0;
            *out = bender_wrap_number((double)n); return 1;
        }
        case TV_F32: *out = bender_wrap_number_safe((double)((const float *)base)[index]); return 1;
        case TV_F64: *out = bender_wrap_number_safe(((const double *)base)[index]); return 1;
        default: return 0;
    }
}
#endif

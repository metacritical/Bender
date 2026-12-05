/* AI-authored internal library extension; included after the storage primitives.
 * Generated docstrings report tvec.c as their source because this is an include. */
static int64_t tv_bound(BenderTVec *v, int argc, Bender *argv, int slot, int64_t fallback) {
    if (slot >= argc || bender_checktype(argv[slot], BENDER_NIL)) return fallback;
    int64_t i = tv_integer(argv[slot]);
    if (i < 0) i += v->length + 1;
    if (i < 0 || i > v->length) bender_panic("tvec: slice index out of range");
    return i;
}
BENDER_CORE_FN(tv_cslice,"(tvec/slice v &opt start end)","Copy using array/slice bounds: -1 means length; nil uses defaults; reversed bounds give an empty vector.") {
    bender_arity(argc, 1, 3);
    BenderTVec *v = TV(0);
    int64_t a = tv_bound(v, argc, argv, 1, 0);
    int64_t b = tv_bound(v, argc, argv, 2, v->length);
    if (b < a) b = a;
    BenderTVec *r = tv_new(v->kind, b - a);
    size_t z = tv_sizes[v->kind];
    memcpy(r->data, (char *)v->data + (size_t)a * z, (size_t)(b - a) * z);
    tv_foreign_inherit(r, v);
    return bender_wrap_abstract(r);
}
BENDER_CORE_FN(tv_creverse,"(tvec/reverse! v)","Reverse in place and return v.") {
    bender_fixarity(argc, 1);
    BenderTVec *v = TV(0);
    size_t z = tv_sizes[v->kind];
    char tmp[8];
    for (int64_t a = 0, b = v->length - 1; a < b; a++, b--) {
        char *p = (char *)v->data + (size_t)a * z;
        char *q = (char *)v->data + (size_t)b * z;
        memcpy(tmp, p, z);
        memcpy(p, q, z);
        memcpy(q, tmp, z);
    }
    return argv[0];
}
static int tv_cmp(const void *a, const void *b, int k) {
    switch (k) {
#define CMP(K,T) case K: { \
        T x, y; \
        memcpy(&x, a, sizeof x); \
        memcpy(&y, b, sizeof y); \
        return (x > y) - (x < y); \
    }
        CMP(TV_U8,uint8_t)
        CMP(TV_S8,int8_t)
        CMP(TV_U16,uint16_t)
        CMP(TV_S16,int16_t)
        CMP(TV_U32,uint32_t)
        CMP(TV_S32,int32_t)
        CMP(TV_U64,uint64_t)
        CMP(TV_S64,int64_t)
#undef CMP
        default: {
            double x, y;
            if (k == TV_F32) {
                float p, q;
                memcpy(&p, a, 4);
                memcpy(&q, b, 4);
                x = p;
                y = q;
            } else {
                memcpy(&x, a, 8);
                memcpy(&y, b, 8);
            }
            if (isnan(x)) return isnan(y) ? 0 : 1;
            if (isnan(y)) return -1;
            return (x > y) - (x < y);
        }
    }
}
static void tv_merge_runs(char *dst, const char *src, int kind, int64_t n, int64_t width) {
    size_t z = tv_sizes[kind];
    for (int64_t a = 0; a < n; a += 2 * width) {
        int64_t middle = a + width < n ? a + width : n;
        int64_t end = a + 2 * width < n ? a + 2 * width : n;
        int64_t i = a, j = middle;
        for (int64_t out = a; out < end; out++) {
            /* Prefer the left run on ties to preserve zeros and NaN order. */
            int left = i < middle && (j >= end || tv_cmp(src + (size_t)i * z, src + (size_t)j * z, kind) <= 0);
            int64_t from = left ? i++ : j++;
            memcpy(dst + (size_t)out * z, src + (size_t)from * z, z);
        }
    }
}
BENDER_CORE_FN(tv_csort,"(tvec/sort! v)","Stable ascending numeric sort in place, NaNs last and equal signed zeros in original order. Return v.") {
    bender_fixarity(argc, 1);
    BenderTVec *v = TV(0);
    BenderTVec *scratch = tv_new(v->kind, v->length);
    char *src = v->data, *dst = scratch->data;
    for (int64_t width = 1; width < v->length; width *= 2) {
        tv_merge_runs(dst, src, v->kind, v->length, width);
        char *tmp = src;
        src = dst;
        dst = tmp;
    }
    if (src != v->data) memcpy(v->data, src, (size_t)v->length * tv_sizes[v->kind]);
    return argv[0];
}
BENDER_CORE_FN(tv_cindex,"(tvec/index-of v x &opt start)","Find the first converted equal element from start (slice-style bounds, default 0). Unconvertible x returns nil, not an error. NaN never matches; signed zeros compare equal.") {
    bender_arity(argc, 2, 3);
    BenderTVec *v = TV(0);
    int64_t a = tv_bound(v, argc, argv, 2, 0);
    union { uint64_t u; double d; float f; } raw;
    BenderTVec temporary = *v;
    temporary.data = &raw;
    if (tv_try_store(&temporary, 0, argv[1])) return bender_wrap_nil();
    size_t z = tv_sizes[v->kind];
    for (int64_t i = a; i < v->length; i++) {
        if (v->kind == TV_F32) {
            if (((float *)v->data)[i] != raw.f) continue;
        } else if (v->kind == TV_F64) {
            if (((double *)v->data)[i] != raw.d) continue;
        } else if (memcmp((char *)v->data + (size_t)i * z, &raw, z)) continue;
        return bender_wrap_number((double)i);
    }
    return bender_wrap_nil();
}
BENDER_CORE_FN(tv_ctuple,"(tvec/to-tuple v)","Copy to a tuple using tvec/get rules; large 64-bit values raise.") {
    bender_fixarity(argc, 1);
    BenderTVec *v = TV(0);
    if (v->length > INT32_MAX) bender_panic("tvec/to-tuple: too long");
    Bender *tuple = bender_tuple_begin((int32_t)v->length);
    for (int64_t i = 0; i < v->length; i++) tuple[i] = tv_load(v, i, 0);
    return bender_wrap_tuple(bender_tuple_end(tuple));
}
/* Integer conversions never pass through numbers or optional integer boxes. */
static void tv_convert_integer(BenderTVec *dst, BenderTVec *src, int64_t i) {
    uint64_t magnitude = 0;
    int negative = 0;
    switch (src->kind) {
#define UNSIGNED(K,T) case K: magnitude = ((T *)src->data)[i]; break;
#define SIGNED(K,T) case K: { \
        int64_t value = ((T *)src->data)[i]; \
        negative = value < 0; \
        magnitude = negative ? (uint64_t)(-(value + 1)) + 1 : (uint64_t)value; \
        break; \
    }
        UNSIGNED(TV_U8,uint8_t)
        UNSIGNED(TV_U16,uint16_t)
        UNSIGNED(TV_U32,uint32_t)
        UNSIGNED(TV_U64,uint64_t)
        SIGNED(TV_S8,int8_t)
        SIGNED(TV_S16,int16_t)
        SIGNED(TV_S32,int32_t)
        SIGNED(TV_S64,int64_t)
#undef UNSIGNED
#undef SIGNED
    }
    const char *error = tv_try_store_integer(dst, i, magnitude, negative);
    if (error) bender_panic(error);
}
static BenderTVec *tv_convert(BenderTVec *v, int k) {
    BenderTVec *r = tv_new(k, v->length);
    if (k == v->kind) {
        memcpy(r->data, v->data, (size_t)v->length * tv_sizes[k]);
        tv_foreign_inherit(r, v);
    } else {
        for (int64_t i = 0; i < v->length; i++) {
            if (v->kind < TV_F32 && k < TV_F32) tv_convert_integer(r, v, i);
            else tv_store(r, i, tv_load(v, i, 0));
        }
    }
    return r;
}
BENDER_CORE_FN(tv_cconvert,"(tvec/convert v kind)","Copy using store rules, raising on invalid conversions; floats round as stores do. Integer-to-float requires magnitude <= 2^53.") {
    bender_fixarity(argc, 2);
    return bender_wrap_abstract(tv_convert(TV(0), tv_kind(argv[1])));
}
static void tv_bytes_copy(void *dst, const void *src, size_t n, size_t z) {
    const uint16_t one = 1;
    if (*(const uint8_t *)&one) {
        memcpy(dst, src, n * z);
    } else {
        /* Each element, not the entire vector, is little endian on the wire. */
        for (size_t i = 0; i < n; i++) {
            for (size_t j = 0; j < z; j++) ((uint8_t *)dst)[i * z + j] = ((const uint8_t *)src)[i * z + z - 1 - j];
        }
    }
}
BENDER_CORE_FN(tv_cbuffer,"(tvec/to-buffer v)","Copy raw element bits to a little-endian buffer.") {
    bender_fixarity(argc, 1);
    BenderTVec *v = TV(0);
    size_t z = tv_sizes[v->kind];
    if ((uint64_t)v->length > INT32_MAX / z) bender_panic("tvec/to-buffer: too long");
    int32_t n = (int32_t)((size_t)v->length * z);
    BenderBuffer *b = bender_buffer(n);
    tv_bytes_copy(b->data, v->data, (size_t)v->length, z);
    b->count = n;
    return bender_wrap_buffer(b);
}
BENDER_CORE_FN(tv_cfrombuffer,"(tvec/from-buffer kind buf)","Copy raw little-endian buffer bytes. Length must be a multiple of element size.") {
    bender_fixarity(argc, 2);
    int k = tv_kind(argv[0]);
    BenderBuffer *b = bender_getbuffer(argv, 1);
    size_t z = tv_sizes[k];
    if ((size_t)b->count % z) bender_panic("tvec/from-buffer: invalid byte length");
    BenderTVec *v = tv_new(k, b->count / z);
    tv_bytes_copy(v->data, b->data, (size_t)v->length, z);
    tv_foreign_note(v);
    return bender_wrap_abstract(v);
}
static Bender tv_constructor(int argc, Bender *argv, int kind) {
    bender_arity(argc, 1, 2);
    if (bender_checktype(argv[0], BENDER_NUMBER)) {
        Bender args[3] = {bender_ckeywordv(tv_names[kind]), argv[0], argc == 2 ? argv[1] : bender_wrap_number(0)};
        return tv_cnew(argc + 1, args);
    }
    bender_fixarity(argc, 1);
    Bender args[2] = {bender_ckeywordv(tv_names[kind]), argv[0]};
    return tv_cfrom(2, args);
}
#define TV_CTOR(NAME,K,DOC) \
BENDER_CORE_FN(NAME,"(" DOC " size-or-collection &opt init)","Create a fixed-size " DOC " from a size (zero-filled), array, tuple or tvec, or size and init. byte-array uses signed s8 elements.") { \
    return tv_constructor(argc, argv, K); \
}
TV_CTOR(tv_double,TV_F64,"double-array")
TV_CTOR(tv_float,TV_F32,"float-array")
TV_CTOR(tv_long,TV_S64,"long-array")
TV_CTOR(tv_int,TV_S32,"int-array")
TV_CTOR(tv_short,TV_S16,"short-array")
TV_CTOR(tv_byte,TV_S8,"byte-array")
#undef TV_CTOR

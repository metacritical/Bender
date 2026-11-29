/* AI-authored GC-opaque fixed-size numeric vectors. */
#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "util.h"
#include "tvec.h"
#endif
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <float.h>
#include <stdio.h>
#if defined(_WIN32)
#include <windows.h>
#elif !defined(BENDER_NO_MMAP) && (defined(__unix__) || defined(__APPLE__))
#include <sys/mman.h>
#if defined(MAP_ANONYMOUS)
#define TV_MMAP_ANON MAP_ANONYMOUS
#elif defined(MAP_ANON)
#define TV_MMAP_ANON MAP_ANON
#endif
#endif

/* The block is separately owned so later views can share it without GC edges. */
typedef struct BenderTVecBlock {
    size_t refs, bytes;
    void *base;
    int mapped;
} BenderTVecBlock;
typedef struct BenderTVec {
    void *data;
    int64_t length;
    uint8_t kind;
    BenderTVecBlock *block;
} BenderTVec;
enum { TV_U8, TV_S8, TV_U16, TV_S16, TV_U32, TV_S32, TV_U64, TV_S64, TV_F32, TV_F64 };
static const char *const tv_names[] = {"u8","s8","u16","s16","u32","s32","u64","s64","f32","f64"};
static const uint8_t tv_sizes[] = {1,1,2,2,4,4,8,8,4,8};
static const BenderAbstractType tv_type;

static int tv_gc(void *p, size_t len) {
    BenderTVec *v = p; BenderTVecBlock *b = v->block; (void)len;
    if (b && !--b->refs) {
        if (b->mapped) {
#if defined(_WIN32)
            VirtualFree(b->base, 0, MEM_RELEASE);
#elif defined(TV_MMAP_ANON)
            munmap(b->base, b->bytes);
#endif
        } else bender_free(b->base);
        bender_free(b);
    }
    return 0;
}
static int tv_kind(Bender x) {
    if (!bender_checktype(x, BENDER_KEYWORD)) bender_panic("tvec: expected kind keyword");
    const char *s = (const char *)bender_unwrap_keyword(x);
    for (int i = 0; i < 10; i++) if (!strcmp(s, tv_names[i])) return i;
    static const struct {const char *name; int kind;} aliases[] = {
        {"i8",TV_S8},{"uint8",TV_U8},{"int8",TV_S8},
        {"i16",TV_S16},{"uint16",TV_U16},{"int16",TV_S16},
        {"i32",TV_S32},{"int",TV_S32},{"uint32",TV_U32},{"int32",TV_S32},
        {"i64",TV_S64},{"long",TV_S64},{"uint64",TV_U64},{"int64",TV_S64},
        {"float",TV_F32},{"double",TV_F64}
    };
    for (size_t i = 0; i < sizeof(aliases)/sizeof(*aliases); i++) if (!strcmp(s, aliases[i].name)) return aliases[i].kind;
    bender_panic("tvec: unknown kind"); return 0;
}
static int64_t tv_integer(Bender x) {
    if (!bender_checktype(x, BENDER_NUMBER)) bender_panic("tvec: expected integer number");
    double d = bender_unwrap_number(x);
    if (!bender_checkint64range(d)) bender_panic("tvec: expected exact integer number");
    return (int64_t)d;
}
static int64_t tv_index(BenderTVec *v, Bender key) {
    int64_t i = tv_integer(key);
    if (i < 0 || i >= v->length) bender_panicf("tvec: index %v out of bounds", key);
    return i;
}
static BenderTVec *tv_new(int kind, int64_t n) {
    if (n < 0 || (uint64_t)n >= UINT64_C(9007199254740992) || (uint64_t)n > (SIZE_MAX - 64) / tv_sizes[kind]) bender_panic("tvec: invalid length");
    size_t bytes = (size_t)n * tv_sizes[kind];
    BenderTVec *v = bender_abstract(&tv_type, sizeof(*v));
    v->block = NULL;
    BenderTVecBlock *b = bender_calloc(1, sizeof(*b));
    if (!b) bender_panic("tvec: cannot allocate block");
    b->refs = 1; b->bytes = bytes;
    if (bytes >= 256 * 1024) {
#if defined(_WIN32)
        b->base = VirtualAlloc(NULL, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        b->mapped = b->base != NULL;
#elif defined(TV_MMAP_ANON)
        b->base = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | TV_MMAP_ANON, -1, 0);
        if (b->base == MAP_FAILED) b->base = NULL; else b->mapped = 1;
#endif
    }
#if !defined(_WIN32) && !defined(TV_MMAP_ANON)
    if (!b->base) b->base = bender_calloc(1, bytes + 63);
#else
    if (bytes < 256 * 1024) b->base = bender_calloc(1, bytes + 63);
#endif
    if (!b->base) { bender_free(b); bender_panicf("tvec: cannot allocate %u bytes", (uint64_t)bytes); }
    v->block = b; v->data = (void *)(((uintptr_t)b->base + 63) & ~(uintptr_t)63);
    v->length = n; v->kind = (uint8_t)kind;
    bender_gcpressure(bytes);
    return v;
}
#ifdef BENDER_INT_TYPES
#define TV_WIDE_ADVICE "; use tvec/get64"
#else
#define TV_WIDE_ADVICE "; cannot represent exactly as a number"
#endif
static Bender tv_load(BenderTVec *v, int64_t i, int boxed) {
#ifdef BENDER_INT_TYPES
    if (boxed && v->kind < TV_U64) {
        switch (v->kind) {
#define BOX(K,T,F) case K: return F(((T *)v->data)[i]);
            BOX(TV_U8,uint8_t,bender_wrap_u64) BOX(TV_S8,int8_t,bender_wrap_s64)
            BOX(TV_U16,uint16_t,bender_wrap_u64) BOX(TV_S16,int16_t,bender_wrap_s64)
            BOX(TV_U32,uint32_t,bender_wrap_u64) BOX(TV_S32,int32_t,bender_wrap_s64)
#undef BOX
        }
    }
#endif
    switch (v->kind) {
#define LOAD(K,T) case K: return bender_wrap_number(((T *)v->data)[i]);
        LOAD(TV_U8,uint8_t) LOAD(TV_S8,int8_t) LOAD(TV_U16,uint16_t) LOAD(TV_S16,int16_t)
        LOAD(TV_U32,uint32_t) LOAD(TV_S32,int32_t)
#undef LOAD
        case TV_U64: { uint64_t x = ((uint64_t *)v->data)[i];
#ifdef BENDER_INT_TYPES
            if (boxed) return bender_wrap_u64(x);
#else
            (void)boxed;
#endif
            if (x > UINT64_C(9007199254740992)) bender_panic("tvec: u64 exceeds 2^53" TV_WIDE_ADVICE);
            return bender_wrap_number((double)x); }
        case TV_S64: { int64_t x = ((int64_t *)v->data)[i];
#ifdef BENDER_INT_TYPES
            if (boxed) return bender_wrap_s64(x);
#endif
            if (x < -INT64_C(9007199254740992) || x > INT64_C(9007199254740992)) bender_panic("tvec: s64 exceeds 2^53" TV_WIDE_ADVICE);
            return bender_wrap_number((double)x); }
        case TV_F32: return bender_wrap_number_safe((double)((float *)v->data)[i]);
        default: return bender_wrap_number_safe(((double *)v->data)[i]);
    }
}
/* Shared magnitude/sign checks also work without optional integer boxes. */
static const char *tv_try_store_integer(BenderTVec *v, int64_t i, uint64_t u, int neg) {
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
static const char *tv_try_store(BenderTVec *v, int64_t i, Bender x) {
    if (v->kind >= TV_F32) {
        if (!bender_checktype(x, BENDER_NUMBER)) return "tvec: expected number";
        double d = bender_unwrap_number(x);
        if (v->kind == TV_F32) {
            /* IEEE binary32 round-to-nearest overflow threshold: FLT_MAX + half ulp. */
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
static void tv_store(BenderTVec *v, int64_t i, Bender x) {
    const char *error = tv_try_store(v, i, x);
    if (error) bender_panic(error);
}
static int tv_get(void *p, Bender key, Bender *out) {
    BenderTVec *v = p;
    if (!bender_checktype(key, BENDER_NUMBER)) return 0;
    double d = bender_unwrap_number(key);
    if (!bender_checkint64range(d) || d < 0 || d >= (double)v->length) return 0;
    *out = tv_load(v, (int64_t)d, 0); return 1;
}
static void tv_put(void *p, Bender key, Bender value) { BenderTVec *v = p; tv_store(v, tv_index(v,key), value); }
static size_t tv_length(void *p, size_t len) { (void)len; return (size_t)((BenderTVec *)p)->length; }
static Bender tv_next(void *p, Bender key) {
    BenderTVec *v = p; int64_t i = 0;
    if (!bender_checktype(key, BENDER_NIL)) {
        if (!bender_checktype(key, BENDER_NUMBER)) return bender_wrap_nil();
        double d = bender_unwrap_number(key);
        if (!bender_checkint64range(d)) return bender_wrap_nil();
        i = (int64_t)d + 1;
    }
    return i >= 0 && i < v->length ? bender_wrap_number((double)i) : bender_wrap_nil();
}
static Bender tv_call(void *p, int32_t argc, Bender *argv) { bender_fixarity(argc,1); BenderTVec *v=p; return tv_load(v,tv_index(v,argv[0]),0); }
static void tv_print(void *p, BenderBuffer *buf) {
    BenderTVec *v=p; char s[96]; snprintf(s,sizeof(s),"<tvec :%s %lld>",tv_names[v->kind],(long long)v->length); bender_buffer_push_cstring(buf,s);
}
static const BenderAbstractType tv_type = {"core/tvec",tv_gc,NULL,tv_get,tv_put,NULL,NULL,tv_print,NULL,NULL,tv_next,tv_call,tv_length,BENDER_ATEND_LENGTH};
#define TV(v) ((BenderTVec *)bender_getabstract(argv,v,&tv_type))
BENDER_CORE_FN(tv_cnew,"(tvec/new kind n &opt fill)","Create a fixed-size typed vector.") {
    bender_arity(argc,2,3); int k=tv_kind(argv[0]); int64_t n=tv_integer(argv[1]); BenderTVec *v=tv_new(k,n);
    if (argc == 3) {
        union { uint8_t u8; int8_t s8; uint16_t u16; int16_t s16; uint32_t u32; int32_t s32; uint64_t u64; int64_t s64; float f32; double f64; } scratch;
        BenderTVec dummy = *v; dummy.data = &scratch;
        tv_store(&dummy, 0, argv[2]);
        size_t z = tv_sizes[k];
        for (int64_t i = 0; i < n; i++) memcpy((char *)v->data + (size_t)i * z, &scratch, z);
    }
    return bender_wrap_abstract(v);
}
BENDER_CORE_FN(tv_ckind,"(tvec/kind v)","Return the canonical element kind.") { bender_fixarity(argc,1); return bender_ckeywordv(tv_names[TV(0)->kind]); }
BENDER_CORE_FN(tv_clength,"(tvec/length v)","Return the vector length.") { bender_fixarity(argc,1); return bender_wrap_number((double)TV(0)->length); }
BENDER_CORE_FN(tv_cget,"(tvec/get v i)","Read an element; 64-bit integers outside [-2^53, 2^53] raise; use tvec/get64 when int types are enabled.") { bender_fixarity(argc,2); BenderTVec *v=TV(0); return tv_load(v,tv_index(v,argv[1]),0); }
BENDER_CORE_FN(tv_cget64,"(tvec/get64 v i)","Read an integer as a signed or unsigned 64-bit box; raises for floats or when int types are disabled.") {
#ifndef BENDER_INT_TYPES
    (void)argv; bender_fixarity(argc,2); bender_panic("tvec/get64: int types unavailable");
#else
    bender_fixarity(argc,2); BenderTVec *v=TV(0); if(v->kind >= TV_F32) bender_panic("tvec/get64: expected integer kind"); return tv_load(v,tv_index(v,argv[1]),1);
#endif
}
BENDER_CORE_FN(tv_cset,"(tvec/set v i x)","Write an element.") { bender_fixarity(argc,3); BenderTVec *v=TV(0); tv_store(v,tv_index(v,argv[1]),argv[2]); return argv[0]; }
BENDER_CORE_FN(tv_cfill,"(tvec/fill v x &opt start end)","Fill a range.") {
    bender_arity(argc,2,4); BenderTVec *v=TV(0); int64_t a=argc>2?tv_integer(argv[2]):0, b=argc>3?tv_integer(argv[3]):v->length;
    if(a<0 || b<a || b>v->length) bender_panic("tvec/fill: invalid bounds");
    union { uint8_t u8; int8_t s8; uint16_t u16; int16_t s16; uint32_t u32; int32_t s32; uint64_t u64; int64_t s64; float f32; double f64; } scratch;
    BenderTVec dummy = *v; dummy.data = &scratch;
    tv_store(&dummy, 0, argv[1]);
    size_t z = tv_sizes[v->kind];
    for (int64_t i = a; i < b; i++) memcpy((char *)v->data + (size_t)i * z, &scratch, z);
    return argv[0];
}
BENDER_CORE_FN(tv_ccopy,"(tvec/copy dst dpos src spos n)","Copy elements with overlap support.") {
    bender_fixarity(argc,5); BenderTVec *d=TV(0), *s=TV(2); int64_t di=tv_integer(argv[1]), si=tv_integer(argv[3]), n=tv_integer(argv[4]);
    if(d->kind!=s->kind || di<0 || si<0 || n<0 || di>d->length || si>s->length || n>d->length-di || n>s->length-si) bender_panic("tvec/copy: incompatible kind or invalid bounds");
    size_t z=tv_sizes[d->kind]; memmove((char *)d->data+(size_t)di*z,(char *)s->data+(size_t)si*z,(size_t)n*z); return argv[0];
}
static BenderTVec *tv_convert(BenderTVec *v,int k);
BENDER_CORE_FN(tv_cfrom,"(tvec/from kind xs)","Copy an array, tuple or typed vector using store conversion rules.") {
    bender_fixarity(argc,2); int k=tv_kind(argv[0]);
    if(bender_checkabstract(argv[1],&tv_type)) return bender_wrap_abstract(tv_convert(TV(1),k));
    BenderView a=bender_getindexed(argv,1); BenderTVec *v=tv_new(k,a.len);
    for(int32_t i=0;i<a.len;i++) tv_store(v,i,a.items[i]); return bender_wrap_abstract(v);
}
BENDER_CORE_FN(tv_carray,"(tvec/to-array v)","Copy elements into an array.") {
    bender_fixarity(argc,1); BenderTVec *v=TV(0); if(v->length>INT32_MAX) bender_panic("tvec/to-array: vector too long");
    BenderArray *a=bender_array((int32_t)v->length); for(int64_t i=0;i<v->length;i++) bender_array_push(a,tv_load(v,i,0)); return bender_wrap_array(a);
}
#include "tvec_lib.h"
void bender_lib_tvec(BenderTable *env) {
    BenderRegExt r[]={BENDER_CORE_REG("tvec/new",tv_cnew),BENDER_CORE_REG("tvec/kind",tv_ckind),BENDER_CORE_REG("tvec/length",tv_clength),BENDER_CORE_REG("tvec/get",tv_cget),BENDER_CORE_REG("tvec/get64",tv_cget64),BENDER_CORE_REG("tvec/set",tv_cset),BENDER_CORE_REG("tvec/fill",tv_cfill),BENDER_CORE_REG("tvec/copy",tv_ccopy),BENDER_CORE_REG("tvec/from",tv_cfrom),BENDER_CORE_REG("tvec/to-array",tv_carray),BENDER_CORE_REG("tvec/slice",tv_cslice),BENDER_CORE_REG("tvec/reverse!",tv_creverse),BENDER_CORE_REG("tvec/sort!",tv_csort),BENDER_CORE_REG("tvec/index-of",tv_cindex),BENDER_CORE_REG("tvec/to-tuple",tv_ctuple),BENDER_CORE_REG("tvec/convert",tv_cconvert),BENDER_CORE_REG("tvec/to-buffer",tv_cbuffer),BENDER_CORE_REG("tvec/from-buffer",tv_cfrombuffer),BENDER_CORE_REG("double-array",tv_double),BENDER_CORE_REG("float-array",tv_float),BENDER_CORE_REG("long-array",tv_long),BENDER_CORE_REG("int-array",tv_int),BENDER_CORE_REG("short-array",tv_short),BENDER_CORE_REG("byte-array",tv_byte),BENDER_REG_END};
    bender_core_cfuns_ext(env,NULL,r); bender_register_abstract_type(&tv_type);
}

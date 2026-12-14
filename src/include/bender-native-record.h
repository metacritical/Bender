/* AI-authored (records step 9; docs/internals/records-step9-design.md
 * sections 1.3 and 2.2): the record support that generated native code
 * includes. A record field site with a constant keyword gets a static site
 * table (SST): up to four (guard word, offset, kind) entries, one per record
 * type of the program that has the field. Each guard word is bound once at
 * image init (bender_record_native_bind, from native_init, before any native
 * code is reachable) and compared at run time against the object's own GC
 * header word, masked to the record type id and the memory type. Nothing is
 * written at run time, and a redefinition can only cause a miss.
 *
 * The mask keeps the type id (bits 16..31) and the memory type
 * (BENDER_GC_TYPE_MASK) only, so YOUNG, DISABLED, ISOLATED, the epoch and the
 * G1 Step 5 bits (OLD, REMEMBERED, AGED) never change a guard. An ordinary
 * abstract's guard word is 0, and the refused word UINT32_MAX has bits 5..15
 * set, which the mask always clears: an unbound entry matches nothing.
 *
 * Part of the native ABI: it builds on the GC header layout of
 * BENDER_NATIVE_ALLOC_ABI 2 (bender-native-alloc.h), and the literal checks
 * below refuse a header layout this text was not written for. */
#ifndef BENDER_NATIVE_RECORD_H_defined
#define BENDER_NATIVE_RECORD_H_defined
#include <bender.h>
#include <bender-native-alloc.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#if BENDER_NATIVE_ALLOC_ABI != 2u
#error "bender-native-record.h: written for BENDER_NATIVE_ALLOC_ABI 2"
#endif
#if BENDER_GC_TYPE_MASK != 0x1F || BENDER_RECORD_MEMTYPE != 14
#error "bender-native-record.h: GC type mask or record memory type changed"
#endif

#define BENDER_RECORD_GUARD_MASK (0xFFFF0000u | (uint32_t) BENDER_GC_TYPE_MASK)
#define BENDER_RECORD_GUARD_NONE UINT32_MAX

/* A site-table entry hit. Test hook (mutant build, test-native-record): with
 * BENDER_TEST_RECORD_SST_FORCE every guard passes, which must fail the
 * fixture. */
#ifdef BENDER_TEST_RECORD_SST_FORCE
#define BENDER_RECORD_SST_HIT(g, w) ((void) (g), (void) (w), 1)
#else
#define BENDER_RECORD_SST_HIT(g, w) ((g) == (w))
#endif

/* The masked header word of an abstract payload: (id << 16) | 14 for a
 * record, 0 for an ordinary abstract. */
static BENDER_HDR_INLINE uint32_t bender_record_guard(const void *payload) {
    return (uint32_t) bender_abstract_guard_word(payload) & BENDER_RECORD_GUARD_MASK;
}

/* Bind a record type (module, name, field names and kinds; kinds as
 * record.h: 0..9 the typed-vector kinds, 10 :value) once at image init.
 * Interns it (idempotent: the thunk's later record/define gets the same
 * type), checks the runtime layout against the compile-time offsets and
 * payload size, and returns (id << 16) | BENDER_RECORD_MEMTYPE with the
 * descriptor in *desc_out and whether it is a malloc-large record in
 * *large_out. Returns BENDER_RECORD_GUARD_NONE with *desc_out NULL on any
 * layout mismatch, interning failure, or a BENDER_TEST_RECORD_SLOW
 * runtime. */
BENDER_API uint32_t bender_record_native_bind(const char *module, const char *name,
        int32_t nfields, const char *const *field_names, const uint8_t *kinds,
        const uint32_t *expect_offsets, uint32_t expect_size,
        const void **desc_out, int32_t *large_out);

/* The descriptor behind a record type object, or NULL (not a record type,
 * or a BENDER_TEST_RECORD_SLOW runtime). Never raises. */
BENDER_API const void *bender_record_native_type_desc(Bender callee);

/* Dynamic positional construction (record_fast.c): admission (NULL: exit to
 * the VM, which raises) and the VM's own constructor. */
BENDER_API const void *bender_record_native_ctor_admit(Bender callee, int32_t argc,
        const Bender *argv);
BENDER_API Bender bender_record_native_ctor_new(const void *desc, int32_t argc,
        const Bender *argv);

/* The write barrier after a :value store into the record at `payload`
 * (record_fast.h's bender_record_barrier, so the BENDER_TEST_RECORD_NO_BARRIER
 * mutant drops it here too). */
BENDER_API void bender_record_native_barrier(void *payload, Bender value);

/* A :value store of a traced value at payload + off: 0 with nothing changed
 * while a strict heap is live (the generic path stores at a committed PC and
 * may panic there), else the store and its barrier, 1. */
BENDER_API int bender_record_native_store_ref(void *payload, uint32_t off, Bender value);

/* A :value field store at a bound site. Untraced values need no barrier
 * (the immediate-elide policy of bender_native_array_put_inline). */
static BENDER_HDR_INLINE int bender_record_native_store_value(void *payload, uint32_t off,
        Bender value) {
#if !defined(BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE) || !BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
    BenderType t = bender_type(value);
    if (t == BENDER_NUMBER || t == BENDER_NIL || t == BENDER_BOOLEAN ||
            t == BENDER_CFUNCTION || t == BENDER_POINTER) {
        memcpy((char *) payload + off, &value, sizeof(Bender));
        return 1;
    }
#endif
    return bender_record_native_store_ref(payload, off, value);
}

/* The same keyword (identity: keywords are interned). A site's keyword is
 * bound and GC-rooted once by native_init. */
static BENDER_HDR_INLINE int bender_record_native_same_key(Bender key, Bender bound) {
#if defined(BENDER_NANBOX_64) || defined(BENDER_NANBOX_32)
    return key.u64 == bound.u64;
#else
    return bender_checktype(key, BENDER_KEYWORD) && bender_checktype(bound, BENDER_KEYWORD) &&
           key.as.pointer == bound.as.pointer;
#endif
}

/* bender_wrap_number_safe's bits for a double read from a record field, as
 * a double (a NaN whose pattern would decode as another type becomes the
 * canonical NaN; everything else keeps its bits). */
static BENDER_HDR_INLINE double bender_record_native_f64_safe(double x) {
#ifdef BENDER_NANBOX_64
    uint64_t u;
    memcpy(&u, &x, sizeof u);
    if ((u & UINT64_C(0x7FF0000000000000)) == UINT64_C(0x7FF0000000000000) &&
            (u & UINT64_C(0x0007800000000000)) != 0) {
        u = UINT64_C(0x7FF8000000000000);
        memcpy(&x, &u, sizeof u);
    }
    return x;
#else
    return bender_unwrap_number(bender_wrap_number_safe(x));
#endif
}

/* The boxed value of a :f64 field, exactly num_kind_load's. */
static BENDER_HDR_INLINE Bender bender_record_native_load_f64(const void *slot) {
#ifdef BENDER_NANBOX_64
    Bender r;
    memcpy(&r.u64, slot, sizeof r.u64);
    if ((r.u64 & UINT64_C(0x7FF0000000000000)) == UINT64_C(0x7FF0000000000000) &&
            (r.u64 & UINT64_C(0x0007800000000000)) != 0)
        r.u64 = UINT64_C(0x7FF8000000000000);
    return r;
#else
    double x;
    memcpy(&x, slot, sizeof x);
    return bender_wrap_number_safe(x);
#endif
}

#ifdef __cplusplus
}
#endif
#endif

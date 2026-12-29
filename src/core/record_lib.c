/* AI-authored: the record language surface in C (docs/internals/
 * records-design.md sections 2 and 8): record/define (behind the
 * `defrecord` macro in boot.ben), record?, record/type and record/fields.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "state.h"
#include "record.h"
#endif

#include <string.h>

/* Accept a type name given as a string, symbol or keyword. */
static void record_name_arg(Bender x, const uint8_t **s, int32_t *len, const char *what) {
    if (!bender_bytes_view(x, s, len) || bender_checktype(x, BENDER_BUFFER))
        bender_panicf("record/define: %s must be a string or symbol, got %v", what, x);
}

BENDER_CORE_FN(cfun_record_define,
               "(record/define name fields &opt module)",
               "Intern a record type and return its type object, canonical in this VM. "
               "`fields` is a bracket tuple as written in `defrecord`: each field is a "
               "symbol, optionally followed by a kind keyword (:value, the default, or "
               "one of :u8 :s8 :u16 :s16 :u32 :s32 :u64 :s64 :f32 :f64). Types are "
               "identified structurally by module, name, field names and kinds: "
               "redefining an identical record returns the same type. Prefer the "
               "`defrecord` macro.") {
    bender_arity(argc, 2, 3);
    const uint8_t *name, *module = (const uint8_t *) "";
    int32_t name_len, module_len = 0;
    record_name_arg(argv[0], &name, &name_len, "name");
    if (argc > 2 && !bender_checktype(argv[2], BENDER_NIL))
        record_name_arg(argv[2], &module, &module_len, "module");
    BenderView spec = bender_getindexed(argv, 1);
    if (spec.len > 2 * BENDER_RECORD_MAX_FIELDS)
        bender_panic("record/define: too many fields");
    int32_t cap = spec.len > 0 ? spec.len : 1;
    const char **names = bender_smalloc(sizeof(char *) * (size_t) cap);
    size_t *lens = bender_smalloc(sizeof(size_t) * (size_t) cap);
    uint8_t *kinds = bender_smalloc((size_t) cap);
    int32_t n = 0;
    for (int32_t i = 0; i < spec.len; i++) {
        Bender f = spec.items[i];
        if (!bender_checktype(f, BENDER_SYMBOL)) {
            bender_sfree(names); bender_sfree(lens); bender_sfree(kinds);
            bender_panicf("record/define %v: expected a field name symbol, got %v",
                          argv[0], f);
        }
        const uint8_t *fs = bender_unwrap_symbol(f);
        names[n] = (const char *) fs;
        lens[n] = (size_t) bender_string_length(fs);
        kinds[n] = BENDER_RECORD_KIND_VALUE;
        if (i + 1 < spec.len && bender_checktype(spec.items[i + 1], BENDER_KEYWORD)) {
            const uint8_t *ks = bender_unwrap_keyword(spec.items[i + 1]);
            int k = bender_record_kind_from_name(ks, bender_string_length(ks));
            if (k < 0) {
                bender_sfree(names); bender_sfree(lens); bender_sfree(kinds);
                bender_panicf("record/define: unknown field kind %v for field %v", spec.items[i + 1], f);
            }
            kinds[n] = (uint8_t) k;
            i++;
        }
        n++;
    }
    const char *err = NULL;
    const BenderRecordType *d = bender_record_intern((const char *) module, (size_t) module_len,
                                (const char *) name, (size_t) name_len, n,
                                names, lens, kinds, &err);
    bender_sfree(names);
    bender_sfree(lens);
    bender_sfree(kinds);
    if (!d) bender_panicf("record/define %v: %s", argv[0], err);
    return bender_record_type_value(d);
}

BENDER_CORE_FN(cfun_record_p,
               "(record? x)",
               "Check if x is a record (an instance of a type made by `defrecord`). "
               "Records are also abstract values, so `abstract?` is true for them.") {
    bender_fixarity(argc, 1);
    return bender_wrap_boolean(bender_record_check(argv[0]));
}

BENDER_CORE_FN(cfun_record_type,
               "(record/type x)",
               "Return the record type object of record x, or nil if x is not a record. "
               "Type objects are canonical per VM, so they compare with `=`.") {
    bender_fixarity(argc, 1);
    if (!bender_record_check(argv[0])) return bender_wrap_nil();
    return bender_record_type_value(bender_record_desc(bender_unwrap_abstract(argv[0])));
}

static const BenderRecordType *record_or_type(Bender x, const char *who) {
    if (bender_record_check(x)) return bender_record_desc(bender_unwrap_abstract(x));
    const BenderRecordType *d = bender_record_type_unwrap(x);
    if (!d) bender_panicf("%s: expected a record or record type, got %v", who, x);
    return d;
}

BENDER_CORE_FN(cfun_record_fields,
               "(record/fields x)",
               "Return the field names of record or record type x as a tuple of "
               "keywords, in declaration order.") {
    bender_fixarity(argc, 1);
    return bender_record_type_fields(record_or_type(argv[0], "record/fields"));
}

BENDER_CORE_FN(cfun_record_kinds,
               "(record/kinds x)",
               "Return the field kinds of record or record type x as a tuple of "
               "keywords (:value, :u8 ... :f64), in declaration order.") {
    bender_fixarity(argc, 1);
    const BenderRecordType *d = record_or_type(argv[0], "record/kinds");
    Bender *t = bender_tuple_begin(d->nfields);
    for (int32_t i = 0; i < d->nfields; i++)
        t[i] = bender_ckeywordv(bender_record_kind_name(d->kinds[i]));
    return bender_wrap_tuple(bender_tuple_end(t));
}

BENDER_CORE_FN(cfun_record_numeric_eq,
               "(record/numeric= x y)",
               "Check that records x and y have the same record type and equal numeric "
               "fields: integer fields by exact value (64-bit fields too, beyond 2^53), "
               "float fields as numbers (NaN is unequal, signed zeros are equal). "
               ":value fields are not compared. `deep=` uses this.") {
    bender_fixarity(argc, 2);
    if (!bender_record_check(argv[0]) || !bender_record_check(argv[1])) return bender_wrap_false();
    const void *a = bender_unwrap_abstract(argv[0]);
    const void *b = bender_unwrap_abstract(argv[1]);
    const BenderRecordType *d = bender_record_desc(a);
    if (d != bender_record_desc(b)) return bender_wrap_false();
    for (int32_t i = 0; i < d->nfields; i++) {
        const char *pa = (const char *) a + d->offsets[i];
        const char *pb = (const char *) b + d->offsets[i];
        switch (d->kinds[i]) {
            case BENDER_RECORD_KIND_VALUE:
                break;
            case 8: { /* f32 */
                float x, y;
                memcpy(&x, pa, 4);
                memcpy(&y, pb, 4);
                if (!(x == y)) return bender_wrap_false();
                break;
            }
            case 9: { /* f64 */
                double x, y;
                memcpy(&x, pa, 8);
                memcpy(&y, pb, 8);
                if (!(x == y)) return bender_wrap_false();
                break;
            }
            default: { /* integers: equal values have equal bytes */
                static const uint8_t sizes[8] = {1, 1, 2, 2, 4, 4, 8, 8};
                if (memcmp(pa, pb, sizes[d->kinds[i]])) return bender_wrap_false();
                break;
            }
        }
    }
    return bender_wrap_true();
}

void bender_lib_record(BenderTable *env) {
    BenderRegExt cfuns[] = {
        BENDER_CORE_REG("record/define", cfun_record_define),
        BENDER_CORE_REG("record?", cfun_record_p),
        BENDER_CORE_REG("record/type", cfun_record_type),
        BENDER_CORE_REG("record/fields", cfun_record_fields),
        BENDER_CORE_REG("record/kinds", cfun_record_kinds),
        BENDER_CORE_REG("record/numeric=", cfun_record_numeric_eq),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, cfuns);
    /* Marshal: records travel under "core/record" (marsh.c), type objects
     * under "core/record-type" (record_marshal.c). */
    bender_register_abstract_type(&bender_record_wire_type);
    bender_register_abstract_type(&bender_record_type_type);
}

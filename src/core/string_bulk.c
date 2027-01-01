/* Byte translation and bounded counts of overlapping string slices.
 * AI-authored by OpenAI GPT-6.3 Astra. SPDX-License-Identifier: MIT */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "native_slice_hit.h"
#endif

BENDER_CORE_FN(cfun_string_translate,
              "(string/translate from to text)",
              "Translate bytes of string `text` simultaneously using corresponding bytes "
              "of the strings `from` and `to`. If `to` is shorter, delete remaining "
              "`from` bytes. A longer `to` is an error. The last mapping wins. Returns a new string.") {
    bender_fixarity(argc, 3);
    BenderString from = bender_getstring(argv, 0);
    BenderString to = bender_getstring(argv, 1);
    BenderString text = bender_getstring(argv, 2);
    int32_t n = bender_string_length(text);
    int32_t nf = bender_string_length(from);
    int32_t nt = bender_string_length(to);
    if (nt > nf) bender_panic("replacement alphabet longer than source alphabet");
    uint8_t map[256], keep[256];
    for (int i = 0; i < 256; i++) {
        map[i] = (uint8_t)i;
        keep[i] = 1;
    }
    for (int32_t i = 0; i < nt; i++) map[from[i]] = to[i];
    for (int32_t i = nt; i < nf; i++) keep[from[i]] = 0;
    if (nf == nt) {
        uint8_t *out = bender_string_begin(n);
        for (int32_t i = 0; i < n; i++) out[i] = map[text[i]];
        return bender_wrap_string(bender_string_end(out));
    }
    int32_t len = 0;
    for (int32_t i = 0; i < n; i++) len += keep[text[i]];
    uint8_t *out = bender_string_begin(len);
    for (int32_t i = 0, j = 0; i < n; i++) {
        if (keep[text[i]]) out[j++] = map[text[i]];
    }
    return bender_wrap_string(bender_string_end(out));
}

/* Probe with borrowed bytes. Only owned strings can match; a tombstone
 * cannot end the search. Never retain a bucket across an insertion. */
BENDER_API BenderKV *bender_string_window_hit(BenderTable *t, const uint8_t *bytes, int32_t width) {
    if (!t->count) return NULL;
    int32_t hash = bender_string_calchash(bytes, width);
    int32_t index = bender_maphash(t->capacity, hash);
    for (int32_t left = t->capacity; left > 0; left--) {
        BenderKV *kv = t->data + index;
        if (bender_checktype(kv->key, BENDER_NIL)) {
            if (bender_checktype(kv->value, BENDER_NIL)) break;
        } else if (bender_checktype(kv->key, BENDER_STRING) &&
                   bender_string_equalconst(bender_unwrap_string(kv->key), bytes, width, hash)) {
            return kv;
        }
        if (++index == t->capacity) index = 0;
    }
    return NULL;
}

BENDER_CORE_FN(cfun_table_count_windows,
              "(table/count-windows tab text width start count)",
              "Increment own string-key counts in `tab` for `count` consecutive, overlapping "
              "byte windows of `text` beginning at `start`. Missing keys start at zero. "
              "Returns `tab`. Requires a string, width 1..256 and count 0..4096. "
              "A nonnumeric count raises after any preceding increments.") {
    bender_fixarity(argc, 5);
    BenderTable *tab = bender_gettable(argv, 0);
    BenderString text = bender_getstring(argv, 1);
    int32_t width = bender_getnat(argv, 2);
    int32_t start = bender_getnat(argv, 3);
    int32_t count = bender_getnat(argv, 4);
    int32_t len = bender_string_length(text);
    if (width < 1 || width > 256 || count > 4096 ||
            start > len || (count && count - 1 > len - start - width))
        bender_panic("invalid byte window range");
    for (int32_t i = 0; i < count; i++) {
        const uint8_t *bytes = text + start + i;
        BenderKV *hit = bender_string_window_hit(tab, bytes, width);
        if (hit) {
            if (!bender_checktype(hit->value, BENDER_NUMBER))
                bender_panic("expected numeric window count");
            /* Neither the old key nor its lifetime changes. A number
             * introduces no new GC edge, including on an old table. */
            hit->value = bender_wrap_number_safe(bender_unwrap_number(hit->value) + 1.0);
        } else {
            bender_table_put(tab, bender_stringv(bytes, width), bender_wrap_integer(1));
        }
    }
    return argv[0];
}

void bender_lib_string_bulk(BenderTable *env) {
    BenderRegExt bulk_cfuns[] = {
        BENDER_CORE_REG("string/translate", cfun_string_translate),
        BENDER_CORE_REG("table/count-windows", cfun_table_count_windows),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, bulk_cfuns);
}

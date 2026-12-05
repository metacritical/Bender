/*
* Copyright (c) 2026 Calvin Rose
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to
* deal in the Software without restriction, including without limitation the
* rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
* sell copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
* IN THE SOFTWARE.
*/


/* AI-authored: sign-exact value identity. bender_equals (and therefore
 * every value-keyed table) treats -0.0 as equal to 0, also inside tuples
 * and structs, so a cache keyed by value would hand back [-0.0 0] for
 * [0 -0.0]. Constant-pool sharing (emit.c) and marshal reference sharing
 * (marsh.c) refine equality with the helpers below. One recursive pass
 * mirrors bender_equals exactly and additionally reports zero-sign
 * differences; pointer-equal sub-structure is never walked, so shared
 * DAGs cost O(1) per shared child. */

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "util.h"
#include <math.h>
#endif

#define SIGNED_CMP_MAX_DEPTH 64

/* 0: !bender_equals(x, y). 1: equal, zero signs included.
 * 2: bender_equals(x, y) but some zero sign differs (also reported when
 *    nesting exceeds the depth cap: never "same" without proof). */
static int signed_cmp(Bender x, Bender y, int depth) {
    if (bender_type(x) != bender_type(y)) return 0;
    switch (bender_type(x)) {
        default:
            return bender_equals(x, y) ? 1 : 0;
        case BENDER_NUMBER: {
            double a = bender_unwrap_number(x), b = bender_unwrap_number(y);
            if (!(a == b)) return 0;
            return !signbit(a) == !signbit(b) ? 1 : 2;
        }
        case BENDER_TUPLE: {
            const Bender *t1 = bender_unwrap_tuple(x);
            const Bender *t2 = bender_unwrap_tuple(y);
            if (t1 == t2) return 1;
            if (BENDER_TUPLE_FLAG_BRACKETCTOR & (bender_tuple_flag(t1) ^ bender_tuple_flag(t2))) return 0;
            if (bender_tuple_hash(t1) != bender_tuple_hash(t2)) return 0;
            int32_t n = bender_tuple_length(t1);
            if (n != bender_tuple_length(t2)) return 0;
            if (depth > SIGNED_CMP_MAX_DEPTH) return bender_equals(x, y) ? 2 : 0;
            int r = 1;
            for (int32_t i = 0; i < n; i++) {
                int c = signed_cmp(t1[i], t2[i], depth + 1);
                if (c == 0) return 0;
                if (c == 2) r = 2;
            }
            return r;
        }
        case BENDER_STRUCT: {
            const BenderKV *s1 = bender_unwrap_struct(x);
            const BenderKV *s2 = bender_unwrap_struct(y);
            if (s1 == s2) return 1;
            if (bender_struct_hash(s1) != bender_struct_hash(s2)) return 0;
            if (bender_struct_length(s1) != bender_struct_length(s2)) return 0;
            const BenderKV *p1 = bender_struct_proto(s1);
            const BenderKV *p2 = bender_struct_proto(s2);
            if (!p1 != !p2) return 0;
            if (depth > SIGNED_CMP_MAX_DEPTH) return bender_equals(x, y) ? 2 : 0;
            /* bender_equals walks equal-length structs slot by slot. */
            int32_t cap = bender_struct_capacity(s1);
            if (cap != bender_struct_capacity(s2)) return bender_equals(x, y) ? 2 : 0;
            int r = 1;
            for (int32_t i = 0; i < cap; i++) {
                int c = signed_cmp(s1[i].key, s2[i].key, depth + 1);
                if (c == 0) return 0;
                if (c == 2) r = 2;
                c = signed_cmp(s1[i].value, s2[i].value, depth + 1);
                if (c == 0) return 0;
                if (c == 2) r = 2;
            }
            if (p1) {
                int c = signed_cmp(bender_wrap_struct(p1), bender_wrap_struct(p2), depth + 1);
                if (c == 0) return 0;
                if (c == 2) r = 2;
            }
            return r;
        }
    }
}

int bender_signed_same(Bender x, Bender y) {
    return signed_cmp(x, y, 0) == 1;
}

/* Probe a value-keyed table (bender_dict_find's sequence) for a key equal
 * to the tuple or struct x. Returns its bucket or NULL; *same is set to 1
 * when that key is also sign-exact (or the same object). A value-keyed
 * table never holds two bender_equals keys, so the first equal key is the
 * only one. One comparison pass per candidate, as bender_table_get. */
const BenderKV *bender_signed_table_find(const BenderTable *t, Bender x, int *same) {
    *same = 0;
    int32_t cap = t->capacity;
    if (cap <= 0 || NULL == t->data) return NULL;
    int32_t index = bender_maphash(cap, bender_hash(x));
    for (int32_t n = 0; n < cap; n++) {
        const BenderKV *kv = t->data + ((index + n) & (cap - 1));
        if (bender_checktype(kv->key, BENDER_NIL)) {
            if (bender_checktype(kv->value, BENDER_NIL)) return NULL;
            continue;
        }
        int c = bender_bitwise_same(kv->key, x) ? 1 : signed_cmp(kv->key, x, 0);
        if (c) {
            *same = (c == 1);
            return kv;
        }
    }
    return NULL;
}

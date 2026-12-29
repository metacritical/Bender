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
 * [0 -0.0]. Constant-pool sharing (emit.c) and marshal reference and
 * registry sharing (marsh.c) refine equality with the helpers below.
 *
 * One pass mirrors bender_equals (same per-node checks, same order, same
 * slot-by-slot struct walk) and additionally reports zero-sign
 * differences. Like bender_equals it is iterative: an explicit stack, not
 * C recursion, so it is exact at any nesting depth. Pointer-equal
 * sub-structure is never walked, so shared DAGs cost O(1) per shared
 * child, and the walk stops at the first value difference. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include <math.h>
#include <string.h>
#endif

/* One container being walked: a tuple (elems != NULL, n = length) or a
 * struct (elems == NULL, n = 2 * capacity: even items keys, odd values;
 * the prototypes are compared when the slots are exhausted). */
typedef struct {
    const Bender *e1, *e2;
    const BenderKV *s1, *s2;
    int32_t i, n;
} SignedFrame;

#define SIGNED_INLINE_FRAMES 32

typedef struct {
    SignedFrame *frames;
    int32_t top, cap;
    SignedFrame inline_frames[SIGNED_INLINE_FRAMES];
} SignedStack;

static SignedFrame *signed_push(SignedStack *s) {
    if (s->top == s->cap) {
        int32_t ncap = s->cap * 2;
        SignedFrame *n;
        /* Scratch memory: reclaimed by the collector if a user abstract
         * compare (inside bender_equals) panics mid-walk. */
        if (s->frames == s->inline_frames) {
            n = bender_smalloc(sizeof(SignedFrame) * (size_t) ncap);
            memcpy(n, s->frames, sizeof(SignedFrame) * (size_t) s->top);
        } else {
            n = bender_srealloc(s->frames, sizeof(SignedFrame) * (size_t) ncap);
        }
        s->frames = n;
        s->cap = ncap;
    }
    return &s->frames[s->top++];
}

/* 0: !bender_equals(x, y). 1: equal, zero signs included.
 * 2: bender_equals(x, y) but some zero sign differs. */
static int signed_cmp(Bender x, Bender y) {
    SignedStack s;
    s.frames = s.inline_frames;
    s.top = 0;
    s.cap = SIGNED_INLINE_FRAMES;
    int r = 1;
    for (;;) {
        /* Compare the current pair (x, y). */
        if (bender_type(x) != bender_type(y)) {
            r = 0;
            goto done;
        }
        switch (bender_type(x)) {
            default:
                if (!bender_equals(x, y)) {
                    r = 0;
                    goto done;
                }
                break;
            case BENDER_NUMBER: {
                double a = bender_unwrap_number(x), b = bender_unwrap_number(y);
                if (!(a == b)) {
                    r = 0;
                    goto done;
                }
                if (!signbit(a) != !signbit(b)) r = 2;
                break;
            }
            case BENDER_TUPLE: {
                const Bender *t1 = bender_unwrap_tuple(x);
                const Bender *t2 = bender_unwrap_tuple(y);
                if (t1 == t2) break;
                if ((BENDER_TUPLE_FLAG_BRACKETCTOR & (bender_tuple_flag(t1) ^ bender_tuple_flag(t2))) ||
                        bender_tuple_hash(t1) != bender_tuple_hash(t2) ||
                        bender_tuple_length(t1) != bender_tuple_length(t2)) {
                    r = 0;
                    goto done;
                }
                if (bender_tuple_length(t1) == 0) break;
                SignedFrame *f = signed_push(&s);
                f->e1 = t1;
                f->e2 = t2;
                f->s1 = f->s2 = NULL;
                f->i = 0;
                f->n = bender_tuple_length(t1);
                break;
            }
            case BENDER_STRUCT: {
                const BenderKV *s1 = bender_unwrap_struct(x);
                const BenderKV *s2 = bender_unwrap_struct(y);
                if (s1 == s2) break;
                if (bender_struct_hash(s1) != bender_struct_hash(s2) ||
                        bender_struct_length(s1) != bender_struct_length(s2) ||
                        !bender_struct_proto(s1) != !bender_struct_proto(s2)) {
                    r = 0;
                    goto done;
                }
                if (bender_struct_capacity(s1) != bender_struct_capacity(s2)) {
                    /* Not reachable for structs built by bender_struct_end
                     * (capacity follows length). No slot-by-slot walk is
                     * possible: defer to bender_equals and never claim
                     * "same" without proof. */
                    if (!bender_equals(x, y)) {
                        r = 0;
                        goto done;
                    }
                    r = 2;
                    break;
                }
                SignedFrame *f = signed_push(&s);
                f->e1 = f->e2 = NULL;
                f->s1 = s1;
                f->s2 = s2;
                f->i = 0;
                f->n = 2 * bender_struct_capacity(s1);
                break;
            }
        }
        /* Advance to the next pair. */
        for (;;) {
            if (s.top == 0) goto done;
            SignedFrame *f = &s.frames[s.top - 1];
            if (f->i < f->n) {
                int32_t i = f->i++;
                if (f->e1) {
                    x = f->e1[i];
                    y = f->e2[i];
                } else {
                    const BenderKV *k1 = f->s1 + (i >> 1);
                    const BenderKV *k2 = f->s2 + (i >> 1);
                    x = (i & 1) ? k1->value : k1->key;
                    y = (i & 1) ? k2->value : k2->key;
                }
                break;
            }
            s.top--;
            if (!f->e1) {
                const BenderKV *p1 = bender_struct_proto(f->s1);
                const BenderKV *p2 = bender_struct_proto(f->s2);
                if (p1) {
                    x = bender_wrap_struct(p1);
                    y = bender_wrap_struct(p2);
                    break;
                }
            }
        }
    }
done:
    if (s.frames != s.inline_frames) bender_sfree(s.frames);
    return r;
}

int bender_signed_same(Bender x, Bender y) {
    return signed_cmp(x, y) == 1;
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
        int c = bender_bitwise_same(kv->key, x) ? 1 : signed_cmp(kv->key, x);
        if (c) {
            *same = (c == 1);
            return kv;
        }
    }
    return NULL;
}

/* bender_table_get(t, x) finds x under the first equal key along the
 * prototype chain. Is that key sign-exact with x? 1 when there is no hit,
 * so callers only test it after a hit. */
int bender_signed_table_hit_same(BenderTable *t, Bender x) {
    for (int i = BENDER_MAX_PROTO_DEPTH; t && i; t = t->proto, --i) {
        BenderKV *bucket = bender_table_find(t, x);
        if (NULL != bucket && !bender_checktype(bucket->key, BENDER_NIL))
            return bender_bitwise_same(bucket->key, x) || signed_cmp(bucket->key, x) == 1;
    }
    return 1;
}

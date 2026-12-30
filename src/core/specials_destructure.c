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

/* AI-authored module split: destructuring of binding forms (tuples, arrays,
 * structs and tables, & rest, :keys/:or defaults) shared by var, def and fn
 * parameters. Moved verbatim from src/core/specials.c (behavior-preserving
 * refactor); see docs/internals/compiler-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "util.h"
#include "vector.h"
#include "emit.h"
#include "state.h"
#endif

/* Perform destructuring. Be careful to
 * keep the order registers are freed.
 * Returns if the slot 'right' can be freed. */
/* Byte-compare two string-like keys (symbol/keyword/string), so `:or`
 * defaults keyed by symbol `a` match keyword lookups for `:a`. */
static int destructure_key_bytes_equal(Bender a, Bender b) {
    const uint8_t *ab = NULL, *bb = NULL;
    int32_t alen = 0, blen = 0;
    switch (bender_type(a)) {
        case BENDER_SYMBOL:
            ab = bender_unwrap_symbol(a);
            break;
        case BENDER_KEYWORD:
            ab = bender_unwrap_keyword(a);
            break;
        case BENDER_STRING:
            ab = bender_unwrap_string(a);
            break;
        default:
            return 0;
    }
    switch (bender_type(b)) {
        case BENDER_SYMBOL:
            bb = bender_unwrap_symbol(b);
            break;
        case BENDER_KEYWORD:
            bb = bender_unwrap_keyword(b);
            break;
        case BENDER_STRING:
            bb = bender_unwrap_string(b);
            break;
        default:
            return 0;
    }
    alen = bender_string_length(ab);
    blen = bender_string_length(bb);
    if (alen != blen) return 0;
    return !memcmp(ab, bb, (size_t) alen);
}
BENDERC_PRIVATE int destructure(BenderCompiler *c,
                       Bender left,
                       BenderSlot right,
                       int (*leaf)(BenderCompiler *c,
                                   const uint8_t *sym,
                                   BenderSlot s,
                                   BenderTable *attr),
                       BenderTable *attr) {
    if (c->recursion_guard <= 0) {
        benderc_error(c, bender_cstring("C stack recursed too deeply"));
        return 1;
    }
    switch (bender_type(left)) {
        default:
            benderc_error(c, bender_formatc("unexpected type in destructuring, got %v", left));
            return 1;
        case BENDER_SYMBOL:
            /* Leaf, assign right to left */
            return leaf(c, bender_unwrap_symbol(left), right, attr);
        case BENDER_TUPLE:
        case BENDER_ARRAY: {
            int32_t len = 0;
            const Bender *values = NULL;
            bender_indexed_view(left, &values, &len);
            for (int32_t i = 0; i < len; i++) {
                BenderSlot nextright = benderc_farslot(c);
                Bender subval = values[i];

                if (bender_checktype(subval, BENDER_SYMBOL) && !bender_cstrcmp(bender_unwrap_symbol(subval), "&")) {
                    if (i + 1 >= len) {
                        benderc_cerror(c, "expected symbol following '& in destructuring pattern");
                        return 1;
                    }

                    if (i + 2 < len) {
                        int32_t num_extra = len - i - 1;
                        Bender *extra = bender_tuple_begin(num_extra);
                        bender_tuple_flag(extra) |= BENDER_TUPLE_FLAG_BRACKETCTOR;

                        for (int32_t j = 0; j < num_extra; ++j) {
                            extra[j] = values[j + i + 1];
                        }

                        benderc_error(c, bender_formatc("expected a single symbol follow '& in destructuring pattern, found %q", bender_wrap_tuple(bender_tuple_end(extra))));
                        return 1;
                    }

                    if (!bender_checktype(values[i + 1], BENDER_SYMBOL)) {
                        benderc_error(c, bender_formatc("expected symbol following '& in destructuring pattern, found %q", values[i + 1]));
                        return 1;
                    }

                    BenderSlot argi = benderc_farslot(c);
                    BenderSlot arg  = benderc_farslot(c);
                    BenderSlot len  = benderc_farslot(c);

                    benderc_emit_si(c, JOP_LOAD_INTEGER, argi, i, 0);
                    benderc_emit_ss(c, JOP_LENGTH, len, right, 0);

                    /* loop condition - reuse arg slot for the condition result */
                    int32_t label_loop_start = benderc_emit_sss(c, JOP_LESS_THAN, arg, argi, len, 0);
                    int32_t label_loop_cond_jump = benderc_emit_si(c, JOP_JUMP_IF_NOT, arg, 0, 0);

                    /* loop body */
                    benderc_emit_sss(c, JOP_GET, arg, right, argi, 0);
                    benderc_emit_s(c, JOP_PUSH, arg, 0);
                    benderc_emit_ssi(c, JOP_ADD_IMMEDIATE, argi, argi, 1, 0);

                    /* loop - jump back to the start of the loop */
                    int32_t label_loop_loop = bender_v_count(c->buffer);
                    benderc_emit(c, JOP_JUMP);
                    int32_t label_loop_exit = bender_v_count(c->buffer);

                    /* avoid shifting negative numbers */
                    check_16bit_jump(c, label_loop_cond_jump, label_loop_exit);
                    check_24bit_jump(c, label_loop_start, label_loop_loop);
                    c->buffer[label_loop_cond_jump] |= (uint32_t)(label_loop_exit - label_loop_cond_jump) << 16;
                    c->buffer[label_loop_loop] |= (uint32_t)(label_loop_start - label_loop_loop) << 8;

                    benderc_freeslot(c, argi);
                    benderc_freeslot(c, arg);
                    benderc_freeslot(c, len);

                    benderc_emit_s(c, JOP_MAKE_TUPLE, nextright, 1);

                    leaf(c, bender_unwrap_symbol(values[i + 1]), nextright, attr);
                    benderc_freeslot(c, nextright);
                    break;
                }

                int32_t pc;
                if (i < 0x100) {
                    pc = benderc_emit_ssu(c, JOP_GET_INDEX, nextright, right, (uint8_t) i, 1);
                } else {
                    BenderSlot k = benderc_cslot(bender_wrap_integer(i));
                    pc = benderc_emit_sss(c, JOP_IN, nextright, right, k, 1);
                }
                if (c->ssa_sink)
                    nextright.ssa_value = benderc_ssa_destructure_index(c, right, i, pc);
                c->recursion_guard--;
                if (destructure(c, subval, nextright, leaf, attr))
                    benderc_freeslot(c, nextright);
                c->recursion_guard++;
            }
        }
        return 1;
        case BENDER_TABLE:
        case BENDER_STRUCT: {
            const BenderKV *kvs = NULL;
            int32_t cap = 0, len = 0;
            bender_dictionary_view(left, &kvs, &len, &cap);
            /* Clojure-style `:or {key default}`: first pass collects
             * the defaults dict (literal values only — patterns are
             * data, so defaults cannot be computed). A non-dict `:or`
             * value falls through to a normal key binding. */
            const BenderKV *orkvs = NULL;
            int32_t orlen = 0, orcap = 0;
            /* Clojure-style `:as`: with a sequential `:keys` entry present
             * `:as sym` binds the whole value. Without `:keys`, `:as`
             * keeps its legacy meaning (bind `(get m :as)`), which the
             * `import*` calling convention depends on. */
            int has_keys_entry = 0;
            {
                int32_t oi;
                for (oi = 0; oi < cap; oi++) {
                    if (bender_checktype(kvs[oi].key, BENDER_KEYWORD) &&
                            !bender_cstrcmp(bender_unwrap_keyword(kvs[oi].key), "keys") &&
                            (bender_checktype(kvs[oi].value, BENDER_TUPLE) ||
                             bender_checktype(kvs[oi].value, BENDER_ARRAY)))
                        has_keys_entry = 1;
                    if (bender_checktype(kvs[oi].key, BENDER_KEYWORD) &&
                            !bender_cstrcmp(bender_unwrap_keyword(kvs[oi].key), "or") &&
                            (bender_checktype(kvs[oi].value, BENDER_TABLE) ||
                             bender_checktype(kvs[oi].value, BENDER_STRUCT))) {
                        {
                            Bender vv = kvs[oi].value;
                        }
                        bender_dictionary_view(kvs[oi].value, &orkvs, &orlen, &orcap);
                        break;
                    }
                }
            }
            for (int32_t i = 0; i < cap; i++) {
                if (bender_checktype(kvs[i].key, BENDER_NIL)) continue;
                /* The `:or` defaults entry was consumed in the first
                 * pass; never bind it as a key. */
                if (NULL != orkvs &&
                        bender_checktype(kvs[i].key, BENDER_KEYWORD) &&
                        !bender_cstrcmp(bender_unwrap_keyword(kvs[i].key), "or"))
                    continue;
                /* `:keys [a b]` shorthand: symbol S binds S from keyword
                 * :S; keyword :K binds its symbol form from :K. A
                 * non-sequential `:keys` value is a normal binding. */
                if (bender_checktype(kvs[i].key, BENDER_KEYWORD) &&
                        !bender_cstrcmp(bender_unwrap_keyword(kvs[i].key), "keys") &&
                        (bender_checktype(kvs[i].value, BENDER_TUPLE) ||
                         bender_checktype(kvs[i].value, BENDER_ARRAY))) {
                    const Bender *names = NULL;
                    int32_t nlen = 0;
                    int32_t ni;
                    bender_indexed_view(kvs[i].value, &names, &nlen);
                    for (ni = 0; ni < nlen; ni++) {
                        const uint8_t *nb = NULL;
                        const uint8_t *kb = NULL;
                        Bender key;
                        if (bender_checktype(names[ni], BENDER_SYMBOL)) {
                            nb = bender_unwrap_symbol(names[ni]);
                            kb = nb;
                        } else if (bender_checktype(names[ni], BENDER_KEYWORD)) {
                            kb = bender_unwrap_keyword(names[ni]);
                            nb = kb;
                        } else {
                            benderc_error(c, bender_formatc("expected symbol or keyword in :keys vector, got %v", names[ni]));
                            return 1;
                        }
                        key = bender_keywordv(kb, bender_string_length(kb));
                        {
                            Bender bindpat = bender_wrap_symbol(bender_symbol(nb, bender_string_length(nb)));
                            BenderSlot nextright = benderc_farslot(c);
                            BenderSlot k = benderc_value(benderc_fopts_default(c), key);
                            Bender dflt = bender_wrap_nil();
                            int has_dflt = 0;
                            int32_t oj;
                            for (oj = 0; oj < orcap; oj++) {
                                if (bender_checktype(orkvs[oj].key, BENDER_NIL)) continue;
                                if (destructure_key_bytes_equal(orkvs[oj].key, key)) {
                                    dflt = orkvs[oj].value;
                                    has_dflt = 1;
                                    break;
                                }
                            }
                            benderc_emit_sss(c, JOP_IN, nextright, right, k, 1);
                            if (has_dflt) {
                                int32_t lab = benderc_emit_si(c, JOP_JUMP_IF_NOT_NIL, nextright, 0, 0);
                                BenderSlot d = benderc_value(benderc_fopts_default(c), dflt);
                                benderc_copy(c, nextright, d);
                                {
                                    int32_t cur = bender_v_count(c->buffer);
                                    check_16bit_jump(c, lab, cur);
                                    c->buffer[lab] |= (uint32_t)(cur - lab) << 16;
                                }
                            }
                            c->recursion_guard--;
                            if (destructure(c, bindpat, nextright, leaf, attr))
                                benderc_freeslot(c, nextright);
                            c->recursion_guard++;
                        }
                    }
                    continue;
                }
                if (has_keys_entry && bender_checktype(kvs[i].key, BENDER_KEYWORD) &&
                        !bender_cstrcmp(bender_unwrap_keyword(kvs[i].key), "as")) {
                    BenderSlot whole = benderc_farslot(c);
                    benderc_copy(c, whole, right);
                    c->recursion_guard--;
                    if (destructure(c, kvs[i].value, whole, leaf, attr))
                        benderc_freeslot(c, whole);
                    c->recursion_guard++;
                    continue;
                }
                {
                    BenderSlot nextright = benderc_farslot(c);
                    BenderSlot k = benderc_value(benderc_fopts_default(c), kvs[i].key);
                    Bender dflt = bender_wrap_nil();
                    int has_dflt = 0;
                    int32_t oj;
                    for (oj = 0; oj < orcap; oj++) {
                        if (bender_checktype(orkvs[oj].key, BENDER_NIL)) continue;
                        if (destructure_key_bytes_equal(orkvs[oj].key, kvs[i].key)) {
                            dflt = orkvs[oj].value;
                            has_dflt = 1;
                            break;
                        }
                    }
                    benderc_emit_sss(c, JOP_IN, nextright, right, k, 1);
                    if (has_dflt) {
                        int32_t lab = benderc_emit_si(c, JOP_JUMP_IF_NOT_NIL, nextright, 0, 0);
                        BenderSlot d = benderc_value(benderc_fopts_default(c), dflt);
                        benderc_copy(c, nextright, d);
                        {
                            int32_t cur = bender_v_count(c->buffer);
                            check_16bit_jump(c, lab, cur);
                            c->buffer[lab] |= (uint32_t)(cur - lab) << 16;
                        }
                    }
                    c->recursion_guard--;
                    if (destructure(c, kvs[i].value, nextright, leaf, attr))
                        benderc_freeslot(c, nextright);
                    c->recursion_guard++;
                }
            }
        }
        return 1;
    }
}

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

static int bad_16bit_jump(int32_t lab1, int32_t lab2) {
    if (lab2 - lab1 > INT16_MAX) return 1;
    if (lab2 - lab1 < INT16_MIN) return 1;
    return 0;
}

BENDERC_PRIVATE void check_16bit_jump(BenderCompiler *c, int32_t lab1, int32_t lab2) {
    if (bad_16bit_jump(lab1, lab2)) {
        benderc_cerror(c, "bad 16-bit jump, too large");
    }
}

static int bad_24bit_jump(int32_t lab1, int32_t lab2) {
    if (lab2 - lab1 > 0xFFFFFF) return 1;
    if (lab2 - lab1 < -0x1000000) return 1;
    return 0;
}

BENDERC_PRIVATE void check_24bit_jump(BenderCompiler *c, int32_t lab1, int32_t lab2) {
    if (bad_24bit_jump(lab1, lab2)) {
        benderc_cerror(c, "bad 24-bit jump, too large");
    }
}

BENDERC_PRIVATE BenderSlot benderc_quote(BenderFopts opts, int32_t argn, const Bender *argv) {
    if (argn != 1) {
        benderc_cerror(opts.compiler, "expected 1 argument to quote");
        return benderc_cslot(bender_wrap_nil());
    }
    return benderc_cslot(argv[0]);
}

BENDERC_PRIVATE BenderSlot benderc_splice(BenderFopts opts, int32_t argn, const Bender *argv) {
    BenderSlot ret;
    if (!(opts.flags & BENDER_FOPTS_ACCEPT_SPLICE)) {
        benderc_cerror(opts.compiler, "splice can only be used in function parameters and data constructors, it has no effect here");
        return benderc_cslot(bender_wrap_nil());
    }
    if (argn != 1) {
        benderc_cerror(opts.compiler, "expected 1 argument to splice");
        return benderc_cslot(bender_wrap_nil());
    }
    ret = benderc_value(opts, argv[0]);
    ret.flags |= BENDER_SLOT_SPLICED;
    return ret;
}

static BenderSlot qq_slots(BenderFopts opts, BenderSlot *slots, int makeop) {
    BenderCompiler *c = opts.compiler;
    BenderSlot target = benderc_gettarget(opts);
    /* Quasiquote emits a runtime constructor even for constant elements.
     * Capture the exact opcode flavor without routing through literal folding.
     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
    if (c->ssa_sink) {
        if (makeop == JOP_MAKE_TUPLE || makeop == JOP_MAKE_BRACKET_TUPLE)
            target.ssa_value = benderc_ssa_tuple_build(c, slots, makeop == JOP_MAKE_BRACKET_TUPLE);
        else
            benderc_ssa_refuse(c, "constructor");
    }
    benderc_pushslots(c, slots);
    benderc_freeslots(c, slots);
    benderc_emit_s(c, makeop, target, 1);
    return target;
}

static BenderSlot quasiquote(BenderFopts opts, Bender x, int depth, int level) {
    if (depth == 0) {
        benderc_cerror(opts.compiler, "quasiquote too deeply nested");
        return benderc_cslot(bender_wrap_nil());
    }
    BenderSlot *slots = NULL;
    BenderFopts subopts = opts;
    subopts.flags &= ~BENDER_FOPTS_HINT;
    switch (bender_type(x)) {
        default: {
            BenderSlot literal = benderc_cslot(x);
            if (opts.compiler->ssa_sink) literal.ssa_value = benderc_ssa_constant(opts.compiler, x, NULL);
            return literal;
        }
        case BENDER_TUPLE: {
            int32_t i, len;
            const Bender *tup = bender_unwrap_tuple(x);
            len = bender_tuple_length(tup);
            if (len > 1 && bender_checktype(tup[0], BENDER_SYMBOL)) {
                const uint8_t *head = bender_unwrap_symbol(tup[0]);
                if (!bender_cstrcmp(head, "unquote")) {
                    if (level == 0) {
                        BenderFopts subopts = benderc_fopts_default(opts.compiler);
                        subopts.flags |= BENDER_FOPTS_ACCEPT_SPLICE;
                        return benderc_value(subopts, tup[1]);
                    } else {
                        level--;
                    }
                } else if (!bender_cstrcmp(head, "quasiquote")) {
                    level++;
                }
            }
            for (i = 0; i < len; i++)
                bender_v_push(slots, quasiquote(subopts, tup[i], depth - 1, level));
            return qq_slots(opts, slots, (bender_tuple_flag(tup) & BENDER_TUPLE_FLAG_BRACKETCTOR)
                            ? JOP_MAKE_BRACKET_TUPLE
                            : JOP_MAKE_TUPLE);
        }
        case BENDER_ARRAY: {
            int32_t i;
            BenderArray *array = bender_unwrap_array(x);
            for (i = 0; i < array->count; i++)
                bender_v_push(slots, quasiquote(subopts, array->data[i], depth - 1, level));
            return qq_slots(opts, slots, JOP_MAKE_ARRAY);
        }
        case BENDER_TABLE:
        case BENDER_STRUCT: {
            const BenderKV *kv = NULL, *kvs = NULL;
            int32_t len, cap = 0;
            bender_dictionary_view(x, &kvs, &len, &cap);
            while ((kv = bender_dictionary_next(kvs, cap, kv))) {
                BenderSlot key = quasiquote(subopts, kv->key, depth - 1, level);
                BenderSlot value =  quasiquote(subopts, kv->value, depth - 1, level);
                key.flags &= ~BENDER_SLOT_SPLICED;
                value.flags &= ~BENDER_SLOT_SPLICED;
                bender_v_push(slots, key);
                bender_v_push(slots, value);
            }
            return qq_slots(opts, slots,
                            bender_checktype(x, BENDER_TABLE) ? JOP_MAKE_TABLE : JOP_MAKE_STRUCT);
        }
    }
}

BENDERC_PRIVATE BenderSlot benderc_quasiquote(BenderFopts opts, int32_t argn, const Bender *argv) {
    if (argn != 1) {
        benderc_cerror(opts.compiler, "expected 1 argument to quasiquote");
        return benderc_cslot(bender_wrap_nil());
    }
    return quasiquote(opts, argv[0], opts.compiler->recursion_guard, 0);
}

BENDERC_PRIVATE BenderSlot benderc_unquote(BenderFopts opts, int32_t argn, const Bender *argv) {
    (void) argn;
    (void) argv;
    benderc_cerror(opts.compiler, "cannot use unquote here");
    return benderc_cslot(bender_wrap_nil());
}

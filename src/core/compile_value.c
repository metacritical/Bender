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

/* AI-authored module split: the form compiler: data constructors (constant
 * folding, tuple scratch arrays for FFI aliases, table and buffer
 * constructors), macro expansion and the benderc_value dispatcher. Moved
 * verbatim from src/core/compile.c (behavior-preserving refactor); see
 * docs/internals/compiler-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "emit.h"
#include "vector.h"
#include "util.h"
#include "state.h"
#include "regalloc.h"
#include "superops.h"
#endif

static BenderSlot benderc_maker(BenderFopts opts, BenderSlot *slots, int op) {
    BenderCompiler *c = opts.compiler;
    BenderSlot retslot;
    int capture_tuple = c->ssa_sink && op == JOP_MAKE_TUPLE;
    int capture_array = c->ssa_sink && op == JOP_MAKE_ARRAY;
    int capture_table = c->ssa_sink && op == JOP_MAKE_TABLE;
    int32_t ssa_value = 0;

    /* Check if this structure is composed entirely of constants */
    int can_inline = 1;
    for (int32_t i = 0; i < bender_v_count(slots); i++) {
        if (!(slots[i].flags & BENDER_SLOT_CONSTANT) ||
                (slots[i].flags & BENDER_SLOT_SPLICED)) {
            can_inline = 0;
            break;
        }
    }

    /* A folded literal starts out in a C slot, outside the traced constant
     * table. A sibling expression can allocate or expand a macro before the
     * emitter consumes this slot. */
    if (can_inline && (op == JOP_MAKE_STRUCT)) {
        BenderKV *st = bender_struct_begin(bender_v_count(slots) / 2);
        for (int32_t i = 0; i < bender_v_count(slots); i += 2) {
            Bender k = slots[i].constant;
            Bender v = slots[i + 1].constant;
            bender_struct_put(st, k, v);
        }
        retslot = benderc_cslot(bender_wrap_struct(bender_struct_end(st)));
        benderc_pin(c, retslot.constant);
        benderc_freeslots(c, slots);
    } else if (can_inline && (op == JOP_MAKE_TUPLE)) {
        Bender *tup = bender_tuple_begin(bender_v_count(slots));
        for (int32_t i = 0; i < bender_v_count(slots); i++) {
            tup[i] = slots[i].constant;
        }
        retslot = benderc_cslot(bender_wrap_tuple(bender_tuple_end(tup)));
        benderc_pin(c, retslot.constant);
        benderc_freeslots(c, slots);
        /* The VM reuses the folded constant. Classify the whole tuple so
         * nested opaque payloads stay in bytecode instead of entering SSA.
         * AI-authored by OpenAI GPT-6.2 Sol Fast. */
        if (capture_tuple) ssa_value = benderc_ssa_constant(c, retslot.constant, NULL);
    } else {
        if (capture_tuple) {
            /* Ordinary bracket expressions emit MAKE_TUPLE. Preserve the
             * pair analysis and share the checked variable-length operand
             * list with runtime quasiquote for other arities.
             * AI-authored by OpenAI GPT-6.3 Astra. */
            if (bender_v_count(slots) == 2) ssa_value = benderc_ssa_pair(c, slots);
            else ssa_value = benderc_ssa_tuple_build(c, slots, 0);
        }
        if (capture_array) ssa_value = benderc_ssa_array(c, slots);
        benderc_pushslots(c, slots);
        /* Keep the emitted key/value order and let the push emitter check
         * deferred cell loads before recording the allocation at MAKE_TABLE.
         * AI-authored by OpenAI GPT-6.2 Sol Fast. */
        if (capture_table) ssa_value = benderc_ssa_table(c, slots);
        benderc_freeslots(c, slots);
        retslot = benderc_gettarget(opts);
        benderc_emit_s(c, op, retslot, 1);
    }

    if (capture_tuple || capture_array || capture_table) retslot.ssa_value = ssa_value;
    return retslot;
}

static BenderSlot benderc_array(BenderFopts opts, Bender x) {
    BenderCompiler *c = opts.compiler;
    BenderArray *a = bender_unwrap_array(x);
    return benderc_maker(opts,
                        benderc_toslots(c, a->data, a->count),
                        JOP_MAKE_ARRAY);
}

static BenderSlot benderc_tuple(BenderFopts opts, Bender x) {
    BenderCompiler *c = opts.compiler;
    const Bender *t = bender_unwrap_tuple(x);
    return benderc_maker(opts,
                        benderc_toslots(c, t, bender_tuple_length(t)),
                        JOP_MAKE_TUPLE);
}

/* Is this function one of the FFI aliases generated by
 * ffi/defbind-alias? The marker is set when the alias is compiled, so
 * the check is exact and cannot be fooled by a redefinition of the
 * binding: a redefined function is a different value with a different
 * FuncDef. */
static int benderc_is_alias_function(Bender x) {
    if (!bender_checktype(x, BENDER_FUNCTION)) return 0;
    return (bender_unwrap_function(x)->def->flags & BENDER_FUNCDEF_FLAG_FFI_ALIAS_DECL) != 0;
}

/* Can evaluating x re-enter the same alias call while a scratch tuple
 * is being populated? Only symbols and literal tuple constructors made
 * of scratch-safe forms are inert; anything else is a call or a
 * constructor that may evaluate a call. */
static int benderc_scratch_safe(Bender x) {
    switch (bender_type(x)) {
        case BENDER_SYMBOL:
            return 1;
        case BENDER_TUPLE: {
            const Bender *t = bender_unwrap_tuple(x);
            int32_t len = bender_tuple_length(t);
            if (!(bender_tuple_flag(t) & BENDER_TUPLE_FLAG_BRACKETCTOR))
                return 0;
            for (int32_t i = 0; i < len; i++)
                if (!benderc_scratch_safe(t[i]))
                    return 0;
            return 1;
        }
        case BENDER_ARRAY:
        case BENDER_TABLE:
        case BENDER_STRUCT:
            return 0;
        default:
            return 1;
    }
}

/* Compile a tuple literal into a mutable scratch array reused by this
 * call site's stack frame. The array is only handed to an FFI alias,
 * which reads it synchronously; it is never exposed to Bender code. */
static BenderSlot benderc_tuple_scratch(BenderFopts opts, Bender x) {
    BenderCompiler *c = opts.compiler;
    if (c->ssa_sink) benderc_ssa_refuse(c, "constructor");
    const Bender *t = bender_unwrap_tuple(x);
    int32_t len = bender_tuple_length(t);
    /* Reserve a slot above every register used so far in this scope.
     * No already-emitted instruction can write it, and the allocator
     * will not hand it out again, so the scratch array survives every
     * execution of this call site in the current frame -- including
     * loop iterations, where a recycled temporary slot would be
     * clobbered by earlier instructions in the loop body. */
    int32_t scratch = c->scope->ra.max + 1;
    if (scratch > 0xFFFF) {
        return benderc_maker(opts, benderc_toslots(c, t, len), JOP_MAKE_TUPLE);
    }
    benderc_regalloc_touch(&c->scope->ra, scratch);
    if (scratch > c->scope->ra.max)
        c->scope->ra.max = scratch;
    BenderSlot *slots = benderc_toslots(c, t, len);
    int spliced = 0;
    for (int32_t i = 0; i < len; i++) {
        if (slots[i].flags & BENDER_SLOT_SPLICED) {
            spliced = 1;
            break;
        }
    }
    if (spliced) {
        /* Rare shape keeps the normal tuple path. The reserved scratch
         * slot is simply unused. */
        return benderc_maker(opts, slots, JOP_MAKE_TUPLE);
    }
    benderc_pushslots(c, slots);
    benderc_freeslots(c, slots);
    BenderSlot ret = benderc_gettarget(opts);
    BenderSlot scratch_slot;
    scratch_slot.constant = bender_wrap_nil();
    scratch_slot.envindex = -1;
    scratch_slot.flags = 0;
    scratch_slot.index = scratch;
    scratch_slot.ssa_value = 0;
    /* The two-slot emitter keeps the near/far destination rules in one
     * place: a destination above 255 goes through a near temporary and
     * is moved back, while the scratch operand uses the full 16-bit E
     * field. */
    benderc_emit_ss(c, JOP_MAKE_SCRATCH_TUPLE, ret, scratch_slot, 1);
    return ret;
}

/* Compile call arguments, replacing tuple literals passed directly to
 * an FFI alias with per-frame scratch arrays when it is safe. */
static BenderSlot *benderc_toslots_alias(
    BenderCompiler *c,
    const Bender *vals,
    int32_t len,
    int alias) {
    BenderSlot *ret = NULL;
    for (int32_t i = 0; i < len; i++) {
        Bender v = vals[i];
        BenderFopts subopts = benderc_fopts_default(c);
        subopts.flags |= BENDER_FOPTS_ACCEPT_SPLICE;
        if (alias &&
                bender_checktype(v, BENDER_TUPLE) &&
                (bender_tuple_flag(bender_unwrap_tuple(v)) & BENDER_TUPLE_FLAG_BRACKETCTOR)) {
            int safe = 1;
            for (int32_t j = i + 1; j < len; j++) {
                if (!benderc_scratch_safe(vals[j])) {
                    safe = 0;
                    break;
                }
            }
            if (safe) {
                bender_v_push(ret, benderc_tuple_scratch(subopts, v));
                continue;
            }
        }
        bender_v_push(ret, benderc_value(subopts, v));
    }
    return ret;
}

static BenderSlot benderc_tablector(BenderFopts opts, Bender x, int op) {
    BenderCompiler *c = opts.compiler;
    return benderc_maker(opts,
                        benderc_toslotskv(c, x),
                        op);
}

static BenderSlot benderc_bufferctor(BenderFopts opts, Bender x) {
    BenderCompiler *c = opts.compiler;
    BenderBuffer *b = bender_unwrap_buffer(x);
    Bender onearg = bender_stringv(b->data, b->count);
    return benderc_maker(opts,
                        benderc_toslots(c, &onearg, 1),
                        JOP_MAKE_BUFFER);
}

/* Expand a macro one time. Also get the special form compiler if we
 * find that instead. */
BENDERC_PRIVATE int macroexpand1(
    BenderCompiler *c,
    Bender x,
    Bender *out,
    const BenderSpecial **spec) {
    if (!bender_checktype(x, BENDER_TUPLE))
        return 0;
    const Bender *form = bender_unwrap_tuple(x);
    if (bender_tuple_length(form) == 0)
        return 0;
    /* Source map - only set when we get a tuple */
    if (bender_tuple_sm_line(form) >= 0) {
        c->current_mapping.line = bender_tuple_sm_line(form);
        c->current_mapping.column = bender_tuple_sm_column(form);
    }
    /* Bracketed tuples are not specials or macros! */
    if (bender_tuple_flag(form) & BENDER_TUPLE_FLAG_BRACKETCTOR)
        return 0;
    if (!bender_checktype(form[0], BENDER_SYMBOL))
        return 0;
    const uint8_t *name = bender_unwrap_symbol(form[0]);
    const BenderSpecial *s = benderc_special(name);
    if (s && (s->compile != benderc_recur || !benderc_recur_shadowed(c, name))) {
        *spec = s;
        return 0;
    }
    Bender macroval;
    BenderBindingType btype = bender_resolve(c->env, name, &macroval);
    if (!(btype == BENDER_BINDING_MACRO || btype == BENDER_BINDING_DYNAMIC_MACRO) ||
            !bender_checktype(macroval, BENDER_FUNCTION))
        return 0;

    /* Evaluate macro */
    BenderFunction *macro = bender_unwrap_function(macroval);
    int32_t arity = bender_tuple_length(form) - 1;
    BenderFiber *fiberp = bender_fiber(macro, 64, arity, form + 1);
    if (NULL == fiberp) {
        int32_t minar = macro->def->min_arity;
        int32_t maxar = macro->def->max_arity;
        const uint8_t *es = NULL;
        if (minar >= 0 && arity < minar)
            es = bender_formatc("macro arity mismatch, expected at least %d, got %d", minar, arity);
        if (maxar >= 0 && arity > maxar)
            es = bender_formatc("macro arity mismatch, expected at most %d, got %d", maxar, arity);
        c->result.macrofiber = NULL;
        benderc_error(c, es);
        return 0;
    }
    /* Set env */
    fiberp->env = c->env;
    int lock = bender_gclock();
    Bender mf_kw = bender_ckeywordv("macro-form");
    bender_table_put(c->env, mf_kw, x);
    Bender ml_kw = bender_ckeywordv("macro-lints");
    if (c->lints) {
        bender_table_put(c->env, ml_kw, bender_wrap_array(c->lints));
    }
    Bender tempOut;
    /* Root the macro fiber explicitly: bender_continue only roots it when a
     * root fiber is already running, but host-driven compiles (no fiber)
     * would otherwise leave it exposed to collections mid-expansion. */
    bender_gcroot(bender_wrap_fiber(fiberp));
    BenderSignal status;
    /* M4b-2: quantum-INTERRUPT is transparent here (compile must
     * complete) — resume again. Quiesce still unwinds. */
    do {
        status = bender_continue(fiberp, bender_wrap_nil(), &tempOut);
    } while (status == BENDER_SIGNAL_INTERRUPT && bender_vm.quantum &&
            !bender_vm_quiesce_pending());
    bender_gcunroot(bender_wrap_fiber(fiberp));
    bender_table_put(c->env, mf_kw, bender_wrap_nil());
    bender_table_put(c->env, ml_kw, bender_wrap_nil());
    bender_gcunlock(lock);
    if (status != BENDER_SIGNAL_OK) {
        const uint8_t *es = bender_formatc("(macro) %V", tempOut);
        c->result.macrofiber = fiberp;
        benderc_error(c, es);
        return 0;
    } else {
        /* The expansion is consumed element-by-element by the emitter
         * across further nested allocations (and collections). Pin it for
         * the rest of the compilation; nothing else references it yet. */
        benderc_pin(c, tempOut);
        *out = tempOut;
    }

    return 1;
}

/* Compile a single value */
BenderSlot benderc_value(BenderFopts opts, Bender x) {
    BenderSlot ret;
    BenderCompiler *c = opts.compiler;
    BenderSourceMapping last_mapping = c->current_mapping;
    c->recursion_guard--;

    /* Guard against previous errors and unbounded recursion */
    if (c->result.status == BENDER_COMPILE_ERROR) return benderc_cslot(bender_wrap_nil());
    if (c->recursion_guard <= 0) {
        benderc_cerror(c, "recursed too deeply");
        return benderc_cslot(bender_wrap_nil());
    }

    /* Macro expand. Also gets possible special form and
     * refines source mapping cursor if possible. */
    const BenderSpecial *spec = NULL;
    int macroi = BENDER_MAX_MACRO_EXPAND;
    while (macroi &&
            c->result.status != BENDER_COMPILE_ERROR &&
            macroexpand1(c, x, &x, &spec))
        macroi--;
    if (macroi == 0) {
        benderc_cerror(c, "recursed too deeply in macro expansion");
        return benderc_cslot(bender_wrap_nil());
    }

    /* Special forms */
    if (spec) {
        const Bender *tup = bender_unwrap_tuple(x);
        if (c->ssa_sink && spec->compile != benderc_if && spec->compile != benderc_do &&
                spec->compile != benderc_upscope && spec->compile != benderc_def &&
                spec->compile != benderc_fn && spec->compile != benderc_quote &&
                spec->compile != benderc_quasiquote && spec->compile != benderc_while &&
                spec->compile != benderc_var && spec->compile != benderc_varset &&
                spec->compile != benderc_break)
            benderc_ssa_refuse(c, "special-form");
        ret = spec->compile(opts, bender_tuple_length(tup) - 1, tup + 1);
        if (c->ssa_sink && c->result.status == BENDER_COMPILE_OK &&
                (spec->compile == benderc_quote || (bender_tuple_length(tup) == 1 &&
                 (spec->compile == benderc_do || spec->compile == benderc_upscope))))
            ret.ssa_value = benderc_ssa_constant(c, ret.constant, NULL);
    } else {
        switch (bender_type(x)) {
            case BENDER_TUPLE: {
                BenderFopts subopts = benderc_fopts_default(c);
                const Bender *tup = bender_unwrap_tuple(x);
                /* Empty tuple is tuple literal */
                if (bender_tuple_length(tup) == 0) {
                    ret = benderc_cslot(bender_wrap_tuple(bender_tuple_n(NULL, 0)));
                    benderc_pin(c, ret.constant);
                    if (c->ssa_sink) ret.ssa_value = benderc_ssa_constant(c, ret.constant, NULL);
                } else if (bender_tuple_flag(tup) & BENDER_TUPLE_FLAG_BRACKETCTOR) { /* [] tuples are not function call */
                    ret = benderc_tuple(opts, x);
                } else {
                    /* Function calls. Alias calls can reuse scratch
                     * arrays for tuple literals instead of allocating
                     * one tuple per call. */
                    BenderSlot head = benderc_value(subopts, tup[0]);
                    int alias = (head.flags & BENDER_SLOT_CONSTANT) &&
                                benderc_is_alias_function(head.constant);
                    ret = benderc_call(opts,
                                      benderc_toslots_alias(c, tup + 1, bender_tuple_length(tup) - 1, alias),
                                      head,
                                      tup);
                    if (c->ssa_sink && !ret.ssa_value) benderc_ssa_refuse(c, "call");
                    benderc_freeslot(c, head);
                }
                ret.flags &= ~BENDER_SLOT_SPLICED;
            }
            break;
            /* Data Constructors */
            case BENDER_SYMBOL:
                ret = benderc_resolve(c, bender_unwrap_symbol(x), BENDERC_WPO_READ);
                break;
            case BENDER_ARRAY:
                ret = benderc_array(opts, x);
                break;
            case BENDER_STRUCT:
                if (c->ssa_sink) benderc_ssa_refuse(c, "constructor");
                ret = benderc_tablector(opts, x, JOP_MAKE_STRUCT);
                break;
            case BENDER_TABLE:
                ret = benderc_tablector(opts, x, JOP_MAKE_TABLE);
                break;
            case BENDER_BUFFER:
                if (c->ssa_sink) benderc_ssa_refuse(c, "constructor");
                ret = benderc_bufferctor(opts, x);
                break;
            default: {
                int32_t value = c->ssa_sink ? benderc_ssa_constant(c, x, NULL) : 0;
                ret = benderc_cslot(x);
                ret.ssa_value = value;
                break;
            }
        }
    }

    if (c->result.status == BENDER_COMPILE_ERROR)
        return benderc_cslot(bender_wrap_nil());
    if (opts.flags & BENDER_FOPTS_TAIL)
        ret = benderc_return(c, ret);
    if (opts.flags & BENDER_FOPTS_HINT) {
        int32_t value = ret.ssa_value;
        benderc_copy(c, opts.hint, ret);
        ret = opts.hint;
        ret.ssa_value = value;
    }
    c->current_mapping = last_mapping;
    c->recursion_guard++;
    return ret;
}

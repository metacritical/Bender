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

/* AI-authored module split: the fn special (closure compilation: parameter
 * lists, destructured and named arguments, arity, the closure instruction).
 * Moved verbatim from src/core/specials.c (behavior-preserving refactor);
 * see docs/internals/compiler-module-map.md. */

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

static void benderc_fn_param(BenderCompiler *c, const uint8_t *sym, int32_t index) {
    int32_t binding = 0;
    int32_t value = c->ssa_sink ? benderc_ssa_name(c, sym, index, 0, &binding) : 0;
    BenderSlot slot = benderc_farslot(c);
    slot.ssa_value = value;
    benderc_nameslot(c, sym, slot, 0, binding);
}

BENDERC_PRIVATE BenderSlot benderc_fn(BenderFopts opts, int32_t argn, const Bender *argv) {
    BenderCompiler *c = opts.compiler;
    BenderFuncDef *def;
    BenderSlot ret;
    Bender head;
    BenderScope fnscope;
    int32_t paramcount, argi, parami, arity, min_arity = 0, max_arity, defindex, i;
    BenderFopts subopts = benderc_fopts_default(c);
    const Bender *params;
    const char *errmsg = NULL;

    /* AI-authored multi-arity: `(fn [name] ([a] ...) ([a b] ...))` has a
     * parenthesized clause where the parameter vector would be, whose first
     * element is a bracketed parameter vector. Rewrite it to a call of the
     * `fn/multi` macro (src/clj/core.ben), which builds the arity dispatcher
     * out of ordinary single-arity fns. Checked before any scope is opened,
     * so ordinary fn forms compile exactly as before. */
    if (argn >= 1) {
        int32_t at = (bender_checktype(argv[0], BENDER_SYMBOL) || bender_checktype(argv[0], BENDER_KEYWORD)) ? 1 : 0;
        if (at < argn && bender_checktype(argv[at], BENDER_TUPLE)) {
            const Bender *clause = bender_unwrap_tuple(argv[at]);
            int multi = argn - at >= 2; /* a lone `([a b] ...)` is a parameter list */
            /* Every form from the parameter position on must be a
             * parenthesized clause led by a bracketed vector; macros
             * (defn) build ordinary parameter lists as bracket tuples, so
             * a destructuring first parameter is never misread. */
            for (int32_t j = at; multi && j < argn; j++) {
                const Bender *cl;
                if (!bender_checktype(argv[j], BENDER_TUPLE)) { multi = 0; break; }
                cl = bender_unwrap_tuple(argv[j]);
                multi = bender_tuple_length(cl) >= 1 &&
                        !(bender_tuple_flag(cl) & BENDER_TUPLE_FLAG_BRACKETCTOR) &&
                        bender_checktype(cl[0], BENDER_TUPLE) &&
                        (bender_tuple_flag(bender_unwrap_tuple(cl[0])) & BENDER_TUPLE_FLAG_BRACKETCTOR);
            }
            (void) clause;
            if (multi) {
                Bender *form = bender_tuple_begin(2 + argn - at);
                form[0] = bender_csymbolv("fn/multi");
                form[1] = at ? argv[0] : bender_wrap_nil();
                for (int32_t j = at; j < argn; j++)
                    form[2 + j - at] = argv[j];
                return benderc_value(opts, bender_wrap_tuple(bender_tuple_end(form)));
            }
        }
    }

    /* Function flags */
    int vararg = 0;
    int structarg = 0;
    int allow_extra = 0;
    int selfref = 0;
    int hasname = 0;
    int seenamp = 0;
    int seenopt = 0;
    int namedargs = 0;
    int plain_params = 1;

    /* Begin function */
    c->scope->flags |= BENDER_SCOPE_CLOSURE;
    benderc_scope(&fnscope, c, BENDER_SCOPE_FUNCTION, "function");

    if (argn == 0) {
        errmsg = "expected at least 1 argument to function literal";
        goto error;
    }

    /* Read function parameters */
    parami = 0;
    head = argv[0];
    if (bender_checktype(head, BENDER_SYMBOL)) {
        selfref = 1;
        hasname = 1;
        parami = 1;
    } else if (bender_checktype(head, BENDER_KEYWORD)) {
        hasname = 1;
        parami = 1;
    }
    if (parami >= argn || !bender_checktype(argv[parami], BENDER_TUPLE)) {
        errmsg = "expected function parameters";
        goto error;
    }

    /* Keep track of destructured parameters */
    BenderSlot *destructed_params = NULL;
    BenderSlot *named_params = NULL;
    BenderTable *named_table = NULL;
    BenderSlot named_slot;

    /* Compile function parameters */
    params = bender_unwrap_tuple(argv[parami]);
    paramcount = bender_tuple_length(params);
    arity = paramcount;
    for (i = 0; i < paramcount; i++) {
        Bender param = params[i];
        if (namedargs) {
            arity--;
            if (!bender_checktype(param, BENDER_SYMBOL)) {
                errmsg = "only named arguments can follow &named";
                goto error;
            }
            Bender key = bender_wrap_keyword(bender_unwrap_symbol(param));
            bender_table_put(named_table, key, param);
            bender_v_push(named_params, benderc_farslot(c));
        } else if (bender_checktype(param, BENDER_SYMBOL)) {
            /* Check for varargs and unfixed arity */
            const uint8_t *sym = bender_unwrap_symbol(param);
            if (sym[0] == '^') {
                /* Type hints belong on defn (^type before a parameter),
                 * which strips them before the fn special ever sees the
                 * arglist. A raw fn with ^ params would otherwise bind
                 * the hint as a parameter and silently change arity. */
                errmsg = "parameter names cannot start with ^ (type hints belong on defn)";
                goto error;
            }
            if (sym[0] == '&') {
                if (!bender_cstrcmp(sym, "&")) {
                    if (seenamp) {
                        errmsg = "& in unexpected location";
                        goto error;
                    } else if (i == paramcount - 1) {
                        allow_extra = 1;
                        arity--;
                    } else if (i == paramcount - 2) {
                        vararg = 1;
                        arity -= 2;
                    } else {
                        errmsg = "& in unexpected location";
                        goto error;
                    }
                    seenamp = 1;
                } else if (!bender_cstrcmp(sym, "&opt")) {
                    if (seenopt) {
                        errmsg = "only one &opt allowed";
                        goto error;
                    } else if (i == paramcount - 1) {
                        errmsg = "&opt cannot be last item in parameter list";
                        goto error;
                    }
                    min_arity = i;
                    arity--;
                    seenopt = 1;
                } else if (!bender_cstrcmp(sym, "&keys")) {
                    if (seenamp) {
                        errmsg = "&keys in unexpected location";
                        goto error;
                    } else if (i == paramcount - 2) {
                        vararg = 1;
                        structarg = 1;
                        arity -= 2;
                    } else {
                        errmsg = "&keys in unexpected location";
                        goto error;
                    }
                    seenamp = 1;
                } else if (!bender_cstrcmp(sym, "&named")) {
                    if (seenamp) {
                        errmsg = "&named in unexpected location";
                        goto error;
                    }
                    vararg = 1;
                    structarg = 1;
                    arity--;
                    seenamp = 1;
                    namedargs = 1;
                    named_table = bender_table(10);
                    named_slot = benderc_farslot(c);
                } else {
                    benderc_fn_param(c, sym, i);
                }
            } else {
                benderc_fn_param(c, sym, i);
            }
        } else {
            plain_params = 0;
            bender_v_push(destructed_params, benderc_farslot(c));
        }
    }

    /* Compile named arguments */
    if (namedargs) {
        Bender param = bender_wrap_table(named_table);
        destructure(c, param, named_slot, defleaf, NULL);
        benderc_freeslot(c, named_slot);
        bender_v_free(named_params);
    }

    /* Compile destructed params */
    int32_t j = 0;
    for (i = 0; i < paramcount; i++) {
        Bender param = params[i];
        if (!bender_checktype(param, BENDER_SYMBOL)) {
            bender_assert(bender_v_count(destructed_params) > j, "out of bounds");
            BenderSlot reg = destructed_params[j++];
            destructure(c, param, reg, defleaf, NULL);
            benderc_freeslot(c, reg);
        }
    }
    bender_v_free(destructed_params);

    max_arity = (vararg || allow_extra) ? INT32_MAX : arity;
    if (!seenopt) min_arity = arity;
    if (max_arity == min_arity) fnscope.recur_arity = arity;
    if (c->ssa_sink) {
        if (!plain_params || vararg || seenopt || namedargs) {
            benderc_ssa_refuse(c, "parameters");
        } else if (allow_extra) {
            /* A terminal & binds nothing beyond the required parameters.
             * Keep the open arity in SSA without changing VM entry setup.
             * AI-authored by OpenAI GPT-6.2 Sol Fast. */
            benderc_ssa_ignored_rest(c, arity);
        }
    }

    /* Check for self ref (also avoid if arguments shadow own name) */
    if (selfref) {
        /* Check if the parameters shadow the function name. If so, don't
         * emit JOP_LOAD_SELF and add a binding since that most users
         * seem to expect that function parameters take precedence over the
         * function name */
        const uint8_t *sym = bender_unwrap_symbol(head);
        int32_t len = bender_v_count(c->scope->syms);
        int found = 0;
        for (int32_t i = 0; i < len; i++) {
            if (c->scope->syms[i].sym == sym) {
                found = 1;
            }
        }
        if (!found) {
            BenderSlot slot = benderc_farslot(c);
            slot.flags = BENDER_SLOT_NAMED | BENDER_FUNCTION;
            int32_t binding = 0;
            if (c->ssa_sink) slot.ssa_value = benderc_ssa_self(c, sym, &binding);
            benderc_emit_s(c, JOP_LOAD_SELF, slot, 1);
            /* We should figure out a better way to avoid `(def x 1) (def x :shadow (fn x [...] ...))` triggering a
             * shadow lint for the last x */
            benderc_nameslot(c, sym, slot, BENDER_DEFFLAG_NO_UNUSED | BENDER_DEFFLAG_NO_SHADOWCHECK, binding);
            /* AI-authored: fixed plain-symbol parameters allow self tail
             * calls to compile as jumps (compile_selftail.c). */
            if (!vararg && !allow_extra && !seenopt && !namedargs &&
                    arity == paramcount && plain_params)
                benderc_selftail_begin(c, slot, arity);
        }
    }

    /* Compile function body */
    int32_t ssa_result = 0;
    if (parami + 1 == argn) {
        if (c->ssa_sink) ssa_result = benderc_ssa_constant(c, bender_wrap_nil(), NULL);
        benderc_emit(c, JOP_RETURN_NIL);
    } else {
        for (argi = parami + 1; argi < argn; argi++) {
            subopts.flags = (argi == (argn - 1)) ? BENDER_FOPTS_TAIL : BENDER_FOPTS_DROP;
            ssa_result = benderc_value(subopts, argv[argi]).ssa_value;
            if (c->result.status == BENDER_COMPILE_ERROR)
                goto error2;
        }
    }
    if (c->ssa_sink) benderc_ssa_return(c, ssa_result);

    /* Build function */
    BenderString name = hasname ? bender_unwrap_symbol(head) : NULL;
    def = benderc_pop_funcdef(c, name);
    def->arity = arity;
    def->min_arity = min_arity;
    def->max_arity = max_arity;
    if (named_table != NULL) {
        def->named_args_count = named_table->count;
    }
    if (vararg) def->flags |= BENDER_FUNCDEF_FLAG_VARARG;
    if (structarg) def->flags |= BENDER_FUNCDEF_FLAG_STRUCTARG;
    if (namedargs) def->flags |= BENDER_FUNCDEF_FLAG_NAMEDARGS;

    bender_def_addflags(def);
    defindex = benderc_addfuncdef(c, def);

    /* Ensure enough slots for vararg function. */
    if (arity + vararg > def->slotcount) def->slotcount = arity + vararg;

    /* Do basic optimization */
    if (!(fnscope.flags & BENDER_SCOPE_UNUSED)) {
        benderc_optimize_funcdef(c, def);
    }

    /* Instantiate closure */
    int32_t ssa_value = c->ssa_sink ? benderc_ssa_closure(c, fnscope.ssa_function) : 0;
    ret = benderc_gettarget(opts);
    ret.ssa_value = ssa_value;
    benderc_emit_su(c, JOP_CLOSURE, ret, defindex, 1);
    return ret;

error:
    benderc_cerror(c, errmsg);
error2:
    benderc_popscope(c);
    return benderc_cslot(bender_wrap_nil());
}

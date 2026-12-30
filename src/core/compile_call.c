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

/* AI-authored module split: call compilation: return and target slots,
 * argument slot lists (toslots, pushslots, splice handling),
 * benderc_throwaway, frontend inlining and (string ...) literal folding, and
 * benderc_call with its superinstruction hook (bytecode increment 2). Moved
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
#include "fn_multi.h"
#endif

/* Core `string` cfunction (defined in corelib.c): identified by pointer
 * for call-site constant folding below. */
Bender bender_core_string(int32_t argc, Bender *argv);

/* Generate the return instruction for a slot. */
BenderSlot benderc_return(BenderCompiler *c, BenderSlot s) {
    if (!(s.flags & BENDER_SLOT_RETURNED)) {
        if (s.flags & BENDER_SLOT_CONSTANT && bender_checktype(s.constant, BENDER_NIL))
            benderc_emit(c, JOP_RETURN_NIL);
        else
            benderc_emit_s(c, JOP_RETURN, s, 0);
        s.flags |= BENDER_SLOT_RETURNED;
    }
    return s;
}

/* Get a target slot for emitting an instruction. */
BenderSlot benderc_gettarget(BenderFopts opts) {
    BenderSlot slot;
    if ((opts.flags & BENDER_FOPTS_HINT) &&
            (opts.hint.envindex < 0) &&
            (opts.hint.index >= 0 && opts.hint.index <= 0xFF)) {
        slot = opts.hint;
    } else {
        slot.envindex = -1;
        slot.constant = bender_wrap_nil();
        slot.flags = 0;
        slot.index = benderc_allocfar(opts.compiler);
        slot.ssa_value = 0;
    }
    return slot;
}

/* Get a bunch of slots for function arguments */
BenderSlot *benderc_toslots(BenderCompiler *c, const Bender *vals, int32_t len) {
    int32_t i;
    BenderSlot *ret = NULL;
    BenderFopts subopts = benderc_fopts_default(c);
    subopts.flags |= BENDER_FOPTS_ACCEPT_SPLICE;
    for (i = 0; i < len; i++) {
        bender_v_push(ret, benderc_value(subopts, vals[i]));
    }
    return ret;
}

/* Get a bunch of slots for function arguments */
BenderSlot *benderc_toslotskv(BenderCompiler *c, Bender ds) {
    BenderSlot *ret = NULL;
    BenderFopts subopts = benderc_fopts_default(c);
    subopts.flags |= BENDER_FOPTS_ACCEPT_SPLICE;
    const BenderKV *kvs = NULL;
    int32_t cap = 0, len = 0;
    bender_dictionary_view(ds, &kvs, &len, &cap);
    /* Sort keys for stability of order? */
    int32_t *index_buf;
    int32_t index_buf_stack[32];
    int32_t *index_buf_heap = NULL;
    if (len < 32) {
        index_buf = index_buf_stack;
    } else {
        index_buf_heap = bender_smalloc(sizeof(int32_t) * len);
        index_buf = index_buf_heap;
    }
    if (len) bender_sorted_keys(kvs, cap, index_buf);
    for (int32_t i = 0; i < len; i++) {
        bender_v_push(ret, benderc_value(subopts, kvs[index_buf[i]].key));
        bender_v_push(ret, benderc_value(subopts, kvs[index_buf[i]].value));
    }
    if (index_buf_heap) bender_sfree(index_buf_heap);
    return ret;
}

/* Push slots loaded via benderc_toslots. Return the minimum number of slots pushed,
 * or -1 - min_arity if there is a splice. (if there is no splice, min_arity is also
 * the maximum possible arity). */
int32_t benderc_pushslots(BenderCompiler *c, BenderSlot *slots) {
    int32_t i;
    int32_t count = bender_v_count(slots);
    int32_t min_arity = 0;
    int has_splice = 0;
    for (i = 0; i < count;) {
        if (slots[i].flags & BENDER_SLOT_SPLICED) {
            benderc_emit_s(c, JOP_PUSH_ARRAY, slots[i], 0);
            i++;
            has_splice = 1;
        } else if (i + 1 == count) {
            benderc_emit_s(c, JOP_PUSH, slots[i], 0);
            i++;
            min_arity++;
        } else if (slots[i + 1].flags & BENDER_SLOT_SPLICED) {
            benderc_emit_s(c, JOP_PUSH, slots[i], 0);
            benderc_emit_s(c, JOP_PUSH_ARRAY, slots[i + 1], 0);
            i += 2;
            min_arity++;
            has_splice = 1;
        } else if (i + 2 == count) {
            benderc_emit_ss(c, JOP_PUSH_2, slots[i], slots[i + 1], 0);
            i += 2;
            min_arity += 2;
        } else if (slots[i + 2].flags & BENDER_SLOT_SPLICED) {
            benderc_emit_ss(c, JOP_PUSH_2, slots[i], slots[i + 1], 0);
            benderc_emit_s(c, JOP_PUSH_ARRAY, slots[i + 2], 0);
            i += 3;
            min_arity += 2;
            has_splice = 1;
        } else {
            benderc_emit_sss(c, JOP_PUSH_3, slots[i], slots[i + 1], slots[i + 2], 0);
            i += 3;
            min_arity += 3;
        }
    }
    return has_splice ? (-1 - min_arity) : min_arity;
}

/* Check if a list of slots has any spliced slots */
static int has_spliced(BenderSlot *slots) {
    int32_t i;
    for (i = 0; i < bender_v_count(slots); i++) {
        if (slots[i].flags & BENDER_SLOT_SPLICED)
            return 1;
    }
    return 0;
}

/* Free slots loaded via benderc_toslots */
void benderc_freeslots(BenderCompiler *c, BenderSlot *slots) {
    int32_t i;
    for (i = 0; i < bender_v_count(slots); i++) {
        benderc_freeslot(c, slots[i]);
    }
    bender_v_free(slots);
}

/* Compile some code that will be thrown away. Used to ensure
 * that dead code is well formed without including it in the final
 * bytecode. */
void benderc_throwaway(BenderFopts opts, Bender x) {
    BenderCompiler *c = opts.compiler;
    BenderScope unusedScope;
    int32_t bufstart = bender_v_count(c->buffer);
    int32_t mapbufstart = bender_v_count(c->mapbuffer);
    benderc_scope(&unusedScope, c, BENDER_SCOPE_UNUSED, "unused");
    benderc_value(opts, x);
    benderc_lintf(c, BENDER_C_LINT_STRICT, "dead code, consider removing %.4q", x);
    benderc_popscope(c);
    if (c->buffer) {
        bender_v__cnt(c->buffer) = bufstart;
        if (c->mapbuffer)
            bender_v__cnt(c->mapbuffer) = mapbufstart;
    }
}

static int function_can_inline(BenderFopts opts, BenderFunction *func, BenderSlot *slots) {
    BenderFuncDef *def = func->def;
    /* TODO - hoist this check to a flag on the func def */
    if (opts.compiler->optimize < 2) return 0;
    if (def->environments_length) return 0;
    if (def->defs_length) return 0;
    if (def->slotcount > 32) return 0;
    if (def->bytecode_length > 40) return 0;
    if (def->flags & (BENDER_FUNCDEF_FLAG_NAMEDARGS | BENDER_FUNCDEF_FLAG_STRUCTARG | BENDER_FUNCDEF_FLAG_VARARG)) return 0;
    if (bender_v_count(slots) != def->min_arity) return 0; /* TODO - optional arguments */
    if (bender_v_count(slots) != def->max_arity) return 0;
    /* AI-authored (bytecode increment 2): callk indices must stay 8-bit. */
    if (!benderc_superop_inline_fits(opts.compiler, def, bender_v_count(slots))) return 0;
    /* Check for JOP_LOAD_SELF */
    for (int32_t i = 0; i < def->bytecode_length; i++) {
        if ((def->bytecode[i] & 0x7F) == JOP_LOAD_SELF) return 0;
    }
    return 1;
}

/* Fold (string "a" "b" ...) with all-literal string args into one
 * constant. Only unwraps BENDER_STRING constants (numbers, keywords
 * etc. format through `describe`/`to-string` paths whose exact output
 * is deliberately left to runtime). Uses a malloc'd scratch buffer so
 * no unrooted GC object is live across allocations; bender_stringv
 * copies into a fresh interned string. */
static int benderc_fold_string(BenderFopts opts, BenderSlot *slots, BenderSlot *out) {
    int32_t i, len = bender_v_count(slots);
    if (len < 1) return 0;
    int32_t total = 0;
    for (i = 0; i < len; i++) {
        if (!(slots[i].flags & BENDER_SLOT_CONSTANT)) return 0;
        if (!bender_checktype(slots[i].constant, BENDER_STRING)) return 0;
        int32_t slen = bender_string_length(bender_unwrap_string(slots[i].constant));
        if (total > INT32_MAX - slen) return 0;
        total += slen;
    }
    uint8_t *scratch = (uint8_t *) bender_smalloc((size_t) total ? (size_t) total : 1);
    int32_t off = 0;
    for (i = 0; i < len; i++) {
        BenderString s = bender_unwrap_string(slots[i].constant);
        int32_t slen = bender_string_length(s);
        if (slen) {
            memcpy(scratch + off, s, (size_t) slen);
            off += slen;
        }
    }
    *out = benderc_cslot(bender_stringv(scratch, total));
    benderc_pin(opts.compiler, out->constant);
    bender_sfree(scratch);
    return 1;
}

/* The optimizer tag selects LEN even for a nonstandard tagged definition.
 * Only capture a call when its resolved callee has the same operation. */
static int ssa_length_definition(const BenderFuncDef *def) {
    return def->flags == (BENDER_FUN_LENGTH | BENDER_FUNCDEF_FLAG_HASNAME) &&
           def->arity == 1 && def->min_arity == 1 && def->max_arity == 1 &&
           def->slotcount == 1 && !def->constants_length && !def->environments_length &&
           !def->defs_length && !def->named_args_count && !def->native_code &&
           def->bytecode_length == 2 && def->bytecode &&
           def->bytecode[0] == JOP_LENGTH && def->bytecode[1] == JOP_RETURN;
}

/* Compile a call or tailcall instruction */
BENDERC_PRIVATE BenderSlot benderc_call(BenderFopts opts, BenderSlot *slots, BenderSlot fun, const Bender *form) {
    BenderSlot retslot;
    BenderCompiler *c = opts.compiler;
    int specialized = 0;
    int32_t ssa_value = 0;
    if (c->ssa_sink) {
        benderc_ssa_check_slot(c, fun);
        for (int32_t i = 0; i < bender_v_count(slots); i++) benderc_ssa_check_slot(c, slots[i]);
    }
    /* AI-authored opt-in syntax: only a literal keyword with exactly one
     * argument becomes a field read. Dynamic and multi-arg calls keep
     * method dispatch; ordinary environments keep all existing semantics. */
    if (bender_tuple_length(form) == 2 && bender_v_count(slots) == 1 &&
            bender_checktype(form[0], BENDER_KEYWORD) && !has_spliced(slots) &&
            bender_truthy(bender_table_get_keyword(c->env, "keyword-lookup"))) {
        retslot = benderc_gettarget(opts);
        retslot.ssa_value = 0;
        benderc_emit_sss(c, JOP_GET, retslot, slots[0], fun, 1);
        benderc_freeslots(c, slots);
        return retslot;
    }
    /* AI-authored: a tail call of the enclosing named fn becomes parameter
     * moves plus a backward jump (compile_selftail.c). */
    if (benderc_selftail_try(opts, slots, fun)) {
        benderc_freeslots(c, slots);
        retslot = benderc_cslot(bender_wrap_nil());
        retslot.flags = BENDER_SLOT_RETURNED;
        return retslot;
    }
    if (fun.flags & BENDER_SLOT_CONSTANT && !has_spliced(slots) &&
            bender_checktype(fun.constant, BENDER_FUNCTION) &&
            bender_multi_def_p(bender_unwrap_function(fun.constant)->def)) {
        /* AI-authored: a call to a known multi-arity function calls the
         * clause for this argument count directly (fn_multi.c). With no
         * such clause the call stays dynamic and raises at run time. */
        if (c->ssa_sink) benderc_ssa_refuse(c, "call");
        Bender clause = bender_multi_lookup(bender_unwrap_function(fun.constant)->def,
                                            bender_v_count(slots));
        if (bender_checktype(clause, BENDER_FUNCTION) &&
                !bender_multi_def_p(bender_unwrap_function(clause)->def))
            fun = benderc_cslot(clause);
    }
    if (fun.flags & BENDER_SLOT_CONSTANT && !has_spliced(slots)) {
        if (bender_checktype(fun.constant, BENDER_FUNCTION)) {
            BenderFunction *f = bender_unwrap_function(fun.constant);
            const BenderFunOptimizer *o = benderc_funopt(f->def->flags);
            if (o && (!o->can_optimize || o->can_optimize(opts, slots))) {
                specialized = 1;
                uint32_t tag = f->def->flags & BENDER_FUNCDEF_FLAG_TAG;
                int reduction = c->ssa_sink && tag >= BENDER_FUN_ADD && tag <= BENDER_FUN_BXOR &&
                                bender_v_count(slots) > 2;
                if (c->ssa_sink && !reduction) {
                    /* Capture before slot materialization, using the original
                     * emission cursor. Unknown receivers can throw or dispatch,
                     * so retain the ordinary opaque call and its actual callee. */
                    if (tag == BENDER_FUN_LENGTH && ssa_length_definition(f->def))
                        ssa_value = benderc_ssa_call(c, fun, slots);
                    else {
                        ssa_value = benderc_ssa_binary(c, tag, slots);
                        /* Preserve proven pair projections. Other indexed
                         * operations can dispatch, mutate, suspend or throw. */
                        if (!ssa_value) {
                            if (tag == BENDER_FUN_PUT || tag == BENDER_FUN_GET ||
                                    tag == BENDER_FUN_IN || tag == BENDER_FUN_NEXT ||
                                    tag == BENDER_FUN_YIELD || tag == BENDER_FUN_RESUME ||
                                    tag == BENDER_FUN_CANCEL)
                                ssa_value = benderc_ssa_boot_call(c, fun, slots);
                            else
                                ssa_value = benderc_ssa_register_varop_call(c, fun, slots);
                        }
                    }
                }
                retslot = o->optimize(opts, slots);
                if (reduction) ssa_value = retslot.ssa_value;
            } else if (function_can_inline(opts, f, slots)) {
                /* Function inlining */
                int is_tail;
                BenderSlot target;
                if ((opts.flags & BENDER_FOPTS_TAIL) &&
                        /* Prevent top level tail calls for better errors */
                        !(c->scope->flags & BENDER_SCOPE_TOP)) {
                    is_tail = 1;
                } else {
                    is_tail = 0;
                }
                /* contiguous chunk of fun->def->slotcount slots */
                if (!is_tail) target = benderc_gettarget(opts);
                int32_t nslots = f->def->slotcount;
                int32_t slot_delta = benderc_regalloc_n(&c->scope->ra, nslots);
                if (slot_delta + f->def->slotcount < 256) {
                    /*bender_eprintf("inlining %V\n", bender_wrap_function(f));*/
                    /* Limit inlining when too many slots */
                    BenderScope *scope = c->scope;
                    while (scope) {
                        if (scope->flags & BENDER_SCOPE_FUNCTION)
                            break;
                        scope = scope->parent;
                    }
                    /* Setup the function parameters */
                    BenderSlot dest;
                    dest.envindex = -1;
                    dest.flags = BENDER_SLOTTYPE_ANY;
                    dest.constant = bender_wrap_nil();
                    dest.ssa_value = 0;
                    for (int32_t i = 0; i < bender_v_count(slots); i++) {
                        dest.index = slot_delta + i;
                        benderc_copy(c, dest, slots[i]);
                    }

                    /* Initialize other slots to nil just like in a normal function call */
                    /* TODO - add pass to remove these if needed so we can add this back.
                     * The current compiler doesn't rely on nil-initialization behavior but might in the future
                     * (e.g. removing redundant ldn at the beginning of a function.
                    for (int32_t i = bender_v_count(slots); i < nslots; i++) {
                        benderc_emit(c, JOP_LOAD_NIL | ((uint32_t)(i + slot_delta) << 8));
                    }
                    */

                    /* Do main inlining (patch the bytecode) */
                    int32_t const_delta = bender_v_count(scope->consts); /* Get const delta _after_ moving slots. benderc_copy can add constants here! */
                    uint32_t *insert_code = bender_bytecode_inline_chunk(f->def, is_tail ? -1 : target.index, slot_delta, const_delta);
                    for (int32_t i = 0; i < bender_v_count(insert_code); i++) {
                        /* TODO - better match up source code mapping - e.g. if inlined function
                         * is from the same source file */
                        benderc_emit(c, insert_code[i]);
                    }
                    /* Copy constants into our constants buffer */
                    for (int32_t i = 0; i < f->def->constants_length; i++) {
                        bender_v_push(scope->consts, f->def->constants[i]);
                    }
                    bender_v_free(insert_code);
                    specialized = 1;
                    if (is_tail) {
                        retslot = benderc_cslot(bender_wrap_nil());
                        retslot.flags = BENDER_SLOT_RETURNED;
                    } else {
                        retslot = target;
                    }
                } else {
                    /*bender_eprintf("inlining failed %V\n", bender_wrap_function(f));*/
                    ;
                }
                benderc_regalloc_free_n(&c->scope->ra, slot_delta, nslots);
            }
        } else if (bender_checktype(fun.constant, BENDER_CFUNCTION) &&
                   bender_unwrap_cfunction(fun.constant) == bender_core_string) {
            /* Fold (string "a" "b") with all-literal string args.
             * Pointer-compared against the core binding: user shadowing
             * resolves to a different value and never folds. */
            if (benderc_fold_string(opts, slots, &retslot)) {
                specialized = 1;
            }
        }
    }
    if (!specialized) {
        /* AI-authored (bytecode increment 2): a non-tail one-argument call
         * may use a call superinstruction instead of the push (superops.c). */
        int is_tailcall = (opts.flags & BENDER_FOPTS_TAIL) &&
                          !(c->scope->flags & BENDER_SCOPE_TOP);
        BenderSuperopPlan superop;
        int use_superop = !is_tailcall && benderc_superop_plan(c, slots, &superop);
        int32_t min_arity = use_superop ? 1 : benderc_pushslots(c, slots);
        if (c->ssa_sink && min_arity >= 0)
            ssa_value = benderc_ssa_call(c, fun, slots);
        /* Check for provably incorrect function calls */
        if (fun.flags & BENDER_SLOT_CONSTANT) {

            /* Check for bad arity type if fun is a constant */
            switch (bender_type(fun.constant)) {
                case BENDER_FUNCTION: {
                    BenderFunction *f = bender_unwrap_function(fun.constant);
                    if (bender_multi_def_p(f->def)) break; /* AI-authored: checked at run time */
                    int32_t min = f->def->min_arity;
                    int32_t max = f->def->max_arity;
                    int structarg = f->def->flags & BENDER_FUNCDEF_FLAG_STRUCTARG;
                    int namedarg = f->def->flags & BENDER_FUNCDEF_FLAG_NAMEDARGS;
                    if (min_arity < 0) {
                        /* Call has splices */
                        min_arity = -1 - min_arity;
                        if (min_arity > max && max >= 0) {
                            const uint8_t *es = bender_formatc(
                                                    "%v expects at most %d argument%s, got at least %d",
                                                    fun.constant, max, max == 1 ? "" : "s", min_arity);
                            benderc_error(c, es);
                        }
                    } else {
                        /* Call has no splices */
                        if (min_arity > max && max >= 0) {
                            const uint8_t *es = bender_formatc(
                                                    "%v expects at most %d argument%s, got %d",
                                                    fun.constant, max, max == 1 ? "" : "s", min_arity);
                            benderc_error(c, es);
                        }
                        if (min_arity < min) {
                            const uint8_t *es = bender_formatc(
                                                    "%v expects at least %d argument%s, got %d",
                                                    fun.constant, min, min == 1 ? "" : "s", min_arity);
                            benderc_error(c, es);
                        }
                        if (structarg && (min_arity > f->def->arity) && ((min_arity - f->def->arity) & 1)) {
                            /* If we have an odd number of variadic arguments to a `&keys` function, that is almost certainly wrong. */
                            if (namedarg) {
                                benderc_lintf(c, BENDER_C_LINT_NORMAL,
                                             "odd number of named arguments to `&named` function %v", fun.constant);
                            } else {
                                benderc_lintf(c, BENDER_C_LINT_NORMAL,
                                             "odd number of named arguments to `&keys` function %v", fun.constant);
                            }
                        }
                        if (namedarg && f->def->named_args_count > 0) {
                            /* For each argument passed in, check if it is one of the used named arguments
                             * by checking the list defined in the function def. If not, raise a normal compiler
                             * lint. We can also do a strict lint for _missing_ named arguments, although in many
                             * cases those are assumed to have some kind of default, or we have dynamic keys. */
                            int32_t first_arg_key_index = f->def->arity + 1;
                            for (int32_t i = first_arg_key_index; i < bender_tuple_length(form); i += 2) {
                                Bender argkey = form[i];
                                /* Assumption: The first N constants of a function are its named argument keys. This
                                 * may change if the compiler changes, but is true for all Bender generated functions. */
                                int found = 0;
                                if (bender_checktype(argkey, BENDER_KEYWORD)) {
                                    for (int32_t j = 0; j < f->def->named_args_count && j < f->def->constants_length; j++) {
                                        if (bender_equals(argkey, f->def->constants[j])) {
                                            found = 1;
                                            break;
                                        }
                                    }
                                } else if (bender_checktype(argkey, BENDER_TUPLE)) {
                                    /* Possible lint : too dynamic, be dumber
                                     * (defn f [&named x] [x])
                                     * (f (if (coin-flip) :x :w) 10)
                                     * A tuple could be a function call the evaluates to a valid key */
                                    found = 1;
                                }
                                if (!found) {
                                    benderc_lintf(c, BENDER_C_LINT_NORMAL,
                                                 "unused named argument %v to function %v", argkey, fun.constant);
                                }
                            }
                        }
                    }
                }
                break;
                case BENDER_CFUNCTION:
                case BENDER_ABSTRACT:
                case BENDER_NIL:
                    break;
                case BENDER_KEYWORD:
                    if (min_arity == 0) {
                        const uint8_t *es = bender_formatc("%v expects at least 1 argument, got 0",
                                                          fun.constant);
                        benderc_error(c, es);
                    }
                    break;
                default:
                    if (min_arity > 1 || min_arity == 0) {
                        const uint8_t *es = bender_formatc("%v expects 1 argument, got %d",
                                                          fun.constant, min_arity);
                        benderc_error(c, es);
                    }
                    if (min_arity < -2) {
                        const uint8_t *es = bender_formatc("%v expects 1 argument, got at least %d",
                                                          fun.constant, -1 - min_arity);
                        benderc_error(c, es);
                    }
                    break;
            }
        }

        if (is_tailcall) {
            /* Prevent top level tail calls for better errors */
            benderc_emit_s(c, JOP_TAILCALL, fun, 0);
            retslot = benderc_cslot(bender_wrap_nil());
            retslot.flags = BENDER_SLOT_RETURNED;
        } else {
            retslot = benderc_gettarget(opts);
            if (use_superop) benderc_superop_emit(c, retslot, fun, &superop);
            else benderc_emit_ss(c, JOP_CALL, retslot, fun, 1);
        }
    }
    benderc_freeslots(c, slots);
    retslot.ssa_value = ssa_value;
    return retslot;
}

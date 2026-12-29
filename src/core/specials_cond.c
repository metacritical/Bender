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

/* AI-authored module split: branch-condition lowering for if and while: the
 * legacy (= nil x) matcher and the bytecode increment 1 classifier (nil?,
 * not, =, not= heads resolved without compiler side effects) with its jump-
 * opcode selection. Moved verbatim from src/core/specials.c (behavior-
 * preserving refactor); see docs/internals/compiler-module-map.md. */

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

/* Check if a form matches the pattern (= nil _) or (not= nil _) */
BENDERC_PRIVATE int benderc_check_nil_form(Bender x, Bender *capture, uint32_t fun_tag) {
    if (!bender_checktype(x, BENDER_TUPLE)) return 0;
    BenderTuple tup = bender_unwrap_tuple(x);
    if (3 != bender_tuple_length(tup)) return 0;
    Bender op1 = tup[0];
    if (!bender_checktype(op1, BENDER_FUNCTION)) return 0;
    BenderFunction *fun = bender_unwrap_function(op1);
    uint32_t tag = fun->def->flags & BENDER_FUNCDEF_FLAG_TAG;
    if (tag != fun_tag) return 0;
    if (bender_checktype(tup[1], BENDER_NIL)) {
        *capture = tup[2];
        return 1;
    } else if (bender_checktype(tup[2], BENDER_NIL)) {
        *capture = tup[1];
        return 1;
    }
    return 0;
}

/* AI-authored (bytecode increment 1): branch-position condition lowering.
 *
 * The pre-increment matcher above only recognized `(= nil x)` when the
 * form's head was already a function value (macro output such as each's
 * `(,not= nil ,k)`). Source code has the symbol `=` there, so the
 * jmpni/jmpnn lowering never fired for it. The functions below resolve the
 * head the way the compiler would, but without any compiler side effect,
 * and only accept a head whose global binding provably is the core value:
 *
 * - no enclosing lexical scope binds the symbol (a local `=` disables it);
 * - the global binding is a plain constant def: macros, vars, :redef refs,
 *   deprecated or missing bindings keep the generic path;
 * - the value itself is then checked: the EQ/NEQ-tagged core functions for
 *   `=`/`not=` (tags are only set by the C core).
 *
 * The lowering only removes `ldn`/`eq`/`neq` instructions that cannot
 * fault and are not poll points, so results, errors, error sourcemap
 * lines and quantum polls are unchanged. */
static int benderc_peek_global_head(BenderCompiler *c, Bender head, Bender *out) {
    if (!bender_checktype(head, BENDER_SYMBOL)) {
        *out = head;
        return 1;
    }
    const uint8_t *sym = bender_unwrap_symbol(head);
    for (BenderScope *scope = c->scope; scope; scope = scope->parent) {
        for (int32_t i = bender_v_count(scope->syms) - 1; i >= 0; i--) {
            if (scope->syms[i].sym == sym) return 0;
        }
    }
    BenderBinding binding = bender_resolve_ext(c->env, sym);
    if (binding.type != BENDER_BINDING_DEF) return 0;
    if (binding.deprecation != BENDER_BINDING_DEP_NONE) return 0;
    *out = binding.value;
    return 1;
}

static int benderc_is_splice_form(Bender x) {
    if (!bender_checktype(x, BENDER_TUPLE)) return 0;
    BenderTuple tup = bender_unwrap_tuple(x);
    if (bender_tuple_flag(tup) & BENDER_TUPLE_FLAG_BRACKETCTOR) return 0;
    return bender_tuple_length(tup) >= 1 && bender_symeq(tup[0], "splice");
}

static int benderc_is_tagged_function(Bender x, uint32_t fun_tag) {
    if (!bender_checktype(x, BENDER_FUNCTION)) return 0;
    BenderFunction *fun = bender_unwrap_function(x);
    return (fun->def->flags & BENDER_FUNCDEF_FLAG_TAG) == fun_tag;
}

/* The core `not` cfunction (math.c), identified by pointer like the
 * `string` fold in compile.c: a user binding is a different value. */
Bender bender_not(int32_t argc, Bender *argv);

/* AI-authored (bytecode increment 1, item b): the core `nil?` is a
 * boot.ben Bender function, `(defn nil? [x] (= x nil))`. A candidate is
 * accepted only when it is the very function bound to `nil?` in this VM's
 * core environment (so any user rebinding, local or global, disables the
 * lowering), is not being traced, and its definition still has exactly
 * the one-argument `ldn; eq; ret` shape. The shape check keeps the
 * lowering semantically exact even if the core binding itself were
 * replaced in place. */
static int benderc_is_core_nilp(Bender value) {
    if (!bender_checktype(value, BENDER_FUNCTION)) return 0;
    BenderFunction *f = bender_unwrap_function(value);
    if (f->gc.flags & BENDER_FUNCFLAG_TRACE) return 0;
    if (NULL == bender_vm.core_env) return 0;
    Bender core = bender_wrap_nil();
    if (bender_resolve(bender_vm.core_env, bender_csymbol("nil?"), &core) != BENDER_BINDING_DEF)
        return 0;
    if (!bender_checktype(core, BENDER_FUNCTION) || bender_unwrap_function(core) != f) return 0;
    BenderFuncDef *def = f->def;
    if (def->arity != 1 || def->min_arity != 1 || def->max_arity != 1) return 0;
    if (def->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_STRUCTARG |
                      BENDER_FUNCDEF_FLAG_NAMEDARGS)) return 0;
    if (def->bytecode_length != 3 || def->environments_length != 0) return 0;
    uint32_t i0 = def->bytecode[0], i1 = def->bytecode[1], i2 = def->bytecode[2];
    if ((i0 & 0x7F) != JOP_LOAD_NIL || (i1 & 0x7F) != JOP_EQUALS || (i2 & 0x7F) != JOP_RETURN)
        return 0;
    uint32_t nilreg = (i0 >> 8) & 0xFF;
    uint32_t dest = (i1 >> 8) & 0xFF, lhs = (i1 >> 16) & 0xFF, rhs = i1 >> 24;
    if (nilreg == 0 || dest != ((i2 >> 8) & 0xFFFFFF)) return 0;
    return (lhs == 0 && rhs == nilreg) || (lhs == nilreg && rhs == 0);
}

BENDERC_PRIVATE BendercCondKind benderc_negate_cond(BendercCondKind kind) {
    switch (kind) {
        case BENDERC_COND_TRUTHY:
            return BENDERC_COND_FALSY;
        case BENDERC_COND_FALSY:
            return BENDERC_COND_TRUTHY;
        case BENDERC_COND_NIL:
            return BENDERC_COND_NOTNIL;
        default:
            return BENDERC_COND_NIL;
    }
}

/* Classify a branch condition. *inner receives the form that must still be
 * evaluated; the kind says how its value decides the branch.
 *
 * Item (b): `(nil? x)` becomes a nil test of x and `(not x)` flips the
 * sense of x's own classification (so `(not (nil? x))` is a not-nil test
 * and `(not (not x))` a truthiness test of x). Both functions are total
 * for exactly one argument, so no error can be lost. The lowered call is
 * no longer a JOP_CALL and therefore no longer a quantum poll point; every
 * remaining call and back-edge polls exactly as before. */
BENDERC_PRIVATE BendercCondKind benderc_branch_cond(BenderCompiler *c, Bender form, Bender *inner) {
    int negated = 0;
    BendercCondKind kind = BENDERC_COND_TRUTHY;
    for (int depth = 0; depth < 16; depth++) {
        if (!bender_checktype(form, BENDER_TUPLE)) break;
        BenderTuple tup = bender_unwrap_tuple(form);
        if (bender_tuple_flag(tup) & BENDER_TUPLE_FLAG_BRACKETCTOR) break;
        int32_t len = bender_tuple_length(tup);
        if (len != 2 && len != 3) break;
        if (benderc_is_splice_form(tup[1]) || (len == 3 && benderc_is_splice_form(tup[2]))) break;
        Bender head;
        if (!benderc_peek_global_head(c, tup[0], &head)) break;
        if (len == 2) {
            if (bender_checktype(head, BENDER_CFUNCTION) &&
                    bender_unwrap_cfunction(head) == bender_not) {
                negated = !negated;
                form = tup[1];
                continue;
            }
            if (benderc_is_core_nilp(head)) {
                kind = BENDERC_COND_NIL;
                form = tup[1];
            }
            break;
        }
        int eq = benderc_is_tagged_function(head, BENDER_FUN_EQ);
        int neq = !eq && benderc_is_tagged_function(head, BENDER_FUN_NEQ);
        if (!eq && !neq) break;
        /* Same operand preference as benderc_check_nil_form. */
        if (bender_checktype(tup[1], BENDER_NIL)) {
            form = tup[2];
        } else if (bender_checktype(tup[2], BENDER_NIL)) {
            form = tup[1];
        } else {
            break;
        }
        kind = eq ? BENDERC_COND_NIL : BENDERC_COND_NOTNIL;
        break;
    }
    *inner = form;
    return negated ? benderc_negate_cond(kind) : kind;
}

/* Opcode that jumps when the classified condition does NOT hold. */
BENDERC_PRIVATE uint8_t benderc_cond_false_jump(BendercCondKind kind) {
    switch (kind) {
        case BENDERC_COND_FALSY:
            return JOP_JUMP_IF;
        case BENDERC_COND_NIL:
            return JOP_JUMP_IF_NOT_NIL;
        case BENDERC_COND_NOTNIL:
            return JOP_JUMP_IF_NIL;
        default:
            return JOP_JUMP_IF_NOT;
    }
}

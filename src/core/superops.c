/*
* Copyright (c) 2026 Calvin Rose and contributors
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

/* AI-authored (bytecode increment 2): compiler support for the one-argument
 * call superinstructions JOP_CALL_K / JOP_CALL_I / JOP_CALL_1. See
 * src/core/superops.h and docs/internals/bytecode-inc2-superops.md.
 *
 * The legacy sequence for a one-argument call `(f x)` is
 *     <materialize x into T>; push T; <materialize f into F>; call A F
 * and the superinstruction replaces the first two steps when x is
 *   - a constant the legacy path would load with `ldi` and that fits 0..255
 *     (calli A F n),
 *   - any other constant the legacy path would load with `ldc`, at a pool
 *     index <= 255 (callk A F k),
 *   - a local slot <= 255 (call1 A F x).
 * nil and booleans (ldn/ldt/ldf), upvalues, ref (var) bindings, far slots and
 * spliced arguments keep the legacy sequence, as do tail calls. The callee
 * and destination are materialized exactly as JOP_CALL's operands were, and
 * a callk key is added to the pool at the point the legacy `ldc` would have
 * added it (before the callee), so constant-pool order is unchanged. */

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "compile.h"
#include "emit.h"
#include "util.h"
#include "vector.h"
#include "superops.h"
#endif

#include <stdlib.h>

int benderc_superop_codegen_requested(BenderTable *env, int legacy_codegen) {
    if (legacy_codegen) return 0;
    if (bender_truthy(bender_table_get_keyword(env, "no-superop-codegen"))) return 0;
    const char *v = getenv("BENDER_CODEGEN_SUPEROPS");
    return !(v && v[0] == '0' && v[1] == '\0');
}

int32_t benderc_superop_generation(const BenderCompiler *c) {
    /* Generation 1 is increment 1 alone; BENDER_CODEGEN_GENERATION (2)
     * adds the superinstructions. */
    return c->superop_codegen ? BENDER_CODEGEN_GENERATION : 1;
}

static BenderScope *superop_function_scope(BenderCompiler *c) {
    BenderScope *scope = c->scope;
    while (scope) {
        if (scope->flags & BENDER_SCOPE_FUNCTION) break;
        scope = scope->parent;
    }
    return scope;
}

/* Index benderc_const would return for k, without adding it. */
static int32_t superop_const_index(BenderCompiler *c, Bender k, int *add) {
    BenderScope *scope = superop_function_scope(c);
    int32_t len = bender_v_count(scope->consts);
    for (int32_t i = 0; i < len; i++) {
        if (bender_equals(k, scope->consts[i])) {
            *add = 0;
            return i;
        }
    }
    *add = 1;
    return len;
}

int benderc_superop_plan(BenderCompiler *c, BenderSlot *slots, BenderSuperopPlan *plan) {
    if (!c->superop_codegen) return 0;
    if (bender_v_count(slots) != 1) return 0;
    BenderSlot s = slots[0];
    if (s.flags & (BENDER_SLOT_SPLICED | BENDER_SLOT_REF)) return 0;
    plan->add_constant = 0;
    plan->constant = bender_wrap_nil();
    if (s.flags & BENDER_SLOT_CONSTANT) {
        Bender k = s.constant;
        switch (bender_type(k)) {
            case BENDER_NIL:
            case BENDER_BOOLEAN:
                return 0;
            case BENDER_NUMBER: {
                /* The same test benderc_loadconst uses to pick ldi. */
                double dval = bender_unwrap_number(k);
                if (dval >= INT16_MIN && dval <= INT16_MAX && dval == (int32_t) dval) {
                    int32_t i = (int32_t) dval;
                    if (i < 0 || i > 0xFF) return 0;
                    plan->op = JOP_CALL_I;
                    plan->operand = (uint8_t) i;
                    return 1;
                }
                break;
            }
            default:
                break;
        }
        int add = 0;
        int32_t index = superop_const_index(c, k, &add);
        if (index > 0xFF) return 0;
        plan->op = JOP_CALL_K;
        plan->operand = (uint8_t) index;
        plan->add_constant = add;
        plan->constant = k;
        return 1;
    }
    if (s.envindex >= 0 || s.index < 0 || s.index > 0xFF) return 0;
    plan->op = JOP_CALL_1;
    plan->operand = (uint8_t) s.index;
    return 1;
}

void benderc_superop_emit(BenderCompiler *c, BenderSlot retslot, BenderSlot fun,
                          const BenderSuperopPlan *plan) {
    if (plan->add_constant) {
        BenderScope *scope = superop_function_scope(c);
        bender_assert(bender_v_count(scope->consts) == plan->operand, "superop constant index moved");
        bender_v_push(scope->consts, plan->constant);
    }
    benderc_emit_ssu(c, plan->op, retslot, fun, plan->operand, 1);
}

int benderc_superop_inline_fits(BenderCompiler *c, const BenderFuncDef *def, int32_t nargs) {
    int32_t base = bender_v_count(superop_function_scope(c)->consts) + nargs;
    for (int32_t i = 0; i < def->bytecode_length; i++) {
        uint32_t word = def->bytecode[i];
        uint32_t op = word & 0x7F;
        /* A compiler with superinstructions off (BENDER_CODEGEN_SUPEROPS=0,
         * :no-superop-codegen or the legacy switch) never emits them, so it
         * must not copy them in by inlining a callee compiled with them
         * (for example a generation-2 boot function): the call stays. */
        if (!c->superop_codegen && bender_superop_is_call_op(op)) return 0;
        if (op == JOP_CALL_K && (int32_t)(word >> 24) + base > 0xFF) return 0;
    }
    return 1;
}

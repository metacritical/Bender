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

/* AI-authored module split: control-flow specials: if, do, upscope, break
 * and while (with benderc_addfuncdef, which the while closure fallback and
 * fn share). Moved verbatim from src/core/specials.c (behavior-preserving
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

/*
 * :condition
 * ...
 * jump-if-not condition :right
 * :left
 * ...
 * jump done (only if not tail)
 * :right
 * ...
 * :done
 */
BENDERC_PRIVATE BenderSlot benderc_if(BenderFopts opts, int32_t argn, const Bender *argv) {
    BenderCompiler *c = opts.compiler;
    int32_t labelr, labeljr, labeld, labeljd;
    BenderFopts condopts, bodyopts;
    BenderSlot cond, left, right, target;
    Bender truebody, falsebody;
    BenderScope condscope, tempscope;
    BenderSsaIf ssa = {0};
    const int tail = opts.flags & BENDER_FOPTS_TAIL;
    const int drop = opts.flags & BENDER_FOPTS_DROP;
    uint8_t ifnjmp = JOP_JUMP_IF_NOT;

    if (argn < 2 || argn > 3) {
        benderc_cerror(c, "expected 2 or 3 arguments to if");
        return benderc_cslot(bender_wrap_nil());
    }

    /* Get the bodies of the if expression */
    truebody = argv[1];
    falsebody = argn > 2 ? argv[2] : bender_wrap_nil();

    /* Get options */
    condopts = benderc_fopts_default(c);
    bodyopts = opts;
    bodyopts.flags &= ~BENDER_FOPTS_ACCEPT_SPLICE;

    /* Set target for compilation */
    target = (drop || tail)
             ? benderc_cslot(bender_wrap_nil())
             : benderc_gettarget(opts);

    /* Compile condition */
    benderc_scope(&condscope, c, 0, "if");

    if (c->ctlcond_codegen)
        return benderc_if_ctlcond(opts, argv[0], truebody, falsebody, target);

    Bender condform = argv[0];
    if (c->legacy_codegen) {
        if (benderc_check_nil_form(condform, &condform, BENDER_FUN_EQ)) {
            ifnjmp = JOP_JUMP_IF_NOT_NIL;
        } else if (benderc_check_nil_form(condform, &condform, BENDER_FUN_NEQ)) {
            ifnjmp = JOP_JUMP_IF_NIL;
        }
    } else {
        Bender inner;
        ifnjmp = benderc_cond_false_jump(benderc_branch_cond(c, condform, &inner));
        condform = inner;
    }

    cond = benderc_value(condopts, condform);

    /* Check constant condition. */
    /* TODO: Use type info for more short circuits */
    if (cond.flags & BENDER_SLOT_CONSTANT) {
        int swap_condition = 0;
        if (ifnjmp == JOP_JUMP_IF_NOT && !bender_truthy(cond.constant)) swap_condition = 1;
        if (ifnjmp == JOP_JUMP_IF && bender_truthy(cond.constant)) swap_condition = 1;
        if (ifnjmp == JOP_JUMP_IF_NIL && bender_checktype(cond.constant, BENDER_NIL)) swap_condition = 1;
        if (ifnjmp == JOP_JUMP_IF_NOT_NIL && !bender_checktype(cond.constant, BENDER_NIL)) swap_condition = 1;
        if (swap_condition) {
            /* Swap the true and false bodies */
            Bender temp = falsebody;
            falsebody = truebody;
            truebody = temp;
        }
        benderc_scope(&tempscope, c, 0, "if-true");
        right = benderc_value(bodyopts, truebody);
        if (!drop && !tail) benderc_copy(c, target, right);
        benderc_popscope(c);
        if (!bender_checktype(falsebody, BENDER_NIL)) {
            benderc_throwaway(bodyopts, falsebody);
        }
        benderc_popscope(c);
        target.ssa_value = right.ssa_value;
        return target;
    }

    /* Compile jump to right */
    if (c->ssa_sink) benderc_ssa_if(c, &ssa, cond.ssa_value, ifnjmp);
    labeljr = benderc_emit_si(c, ifnjmp, cond, 0, 0);

    /* Condition left body */
    benderc_scope(&tempscope, c, 0, "if-true");
    left = benderc_value(bodyopts, truebody);
    if (!drop && !tail) benderc_copy(c, target, left);
    benderc_popscope(c);

    /* Compile jump to done */
    if (c->ssa_sink) benderc_ssa_else(c, &ssa);
    labeljd = bender_v_count(c->buffer);
    if (!tail && !(drop && bender_checktype(falsebody, BENDER_NIL))) benderc_emit(c, JOP_JUMP);

    /* Compile right body */
    labelr = bender_v_count(c->buffer);
    benderc_scope(&tempscope, c, 0, "if-false");
    right = benderc_value(bodyopts, falsebody);
    if (!drop && !tail) benderc_copy(c, target, right);
    benderc_popscope(c);
    if (c->ssa_sink) target.ssa_value = benderc_ssa_join(c, &ssa, left.ssa_value, right.ssa_value);

    /* Pop main scope */
    benderc_popscope(c);

    /* Write jumps - only add jump lengths if jump actually emitted */
    labeld = bender_v_count(c->buffer);
    if (labeljr < labeld) {
        check_16bit_jump(c, labeljr, labelr);
        c->buffer[labeljr] |= (uint32_t)(labelr - labeljr) << 16;
        if (!tail && labeljd < labeld) {
            check_24bit_jump(c, labeljd, labeld);
            c->buffer[labeljd] |= (uint32_t)(labeld - labeljd) << 8;
        }
    }

    if (tail) target.flags |= BENDER_SLOT_RETURNED;
    return target;
}

/* Compile a do form. Do forms execute their body sequentially and
 * evaluate to the last expression in the body. */
BENDERC_PRIVATE BenderSlot benderc_do(BenderFopts opts, int32_t argn, const Bender *argv) {
    int32_t i;
    BenderSlot ret = benderc_cslot(bender_wrap_nil());
    BenderCompiler *c = opts.compiler;
    BenderFopts subopts = benderc_fopts_default(c);
    BenderScope tempscope;
    benderc_scope(&tempscope, c, 0, "do");
    for (i = 0; i < argn; i++) {
        if (i != argn - 1) {
            subopts.flags = BENDER_FOPTS_DROP;
        } else {
            subopts = opts;
            subopts.flags &= ~BENDER_FOPTS_ACCEPT_SPLICE;
        }
        ret = benderc_value(subopts, argv[i]);
        if (i != argn - 1) {
            benderc_freeslot(c, ret);
        }
    }
    benderc_popscope_keepslot(c, ret);
    return ret;
}

/* Compile an upscope form. Upscope forms execute their body sequentially and
 * evaluate to the last expression in the body, but without lexical scope. */
BENDERC_PRIVATE BenderSlot benderc_upscope(BenderFopts opts, int32_t argn, const Bender *argv) {
    int32_t i;
    BenderSlot ret = benderc_cslot(bender_wrap_nil());
    BenderCompiler *c = opts.compiler;
    BenderFopts subopts = benderc_fopts_default(c);
    for (i = 0; i < argn; i++) {
        if (i != argn - 1) {
            subopts.flags = BENDER_FOPTS_DROP;
        } else {
            subopts = opts;
            subopts.flags &= ~BENDER_FOPTS_ACCEPT_SPLICE;
        }
        ret = benderc_value(subopts, argv[i]);
        if (i != argn - 1) {
            benderc_freeslot(c, ret);
        }
    }
    return ret;
}

/* Add a funcdef to the top most function scope */
BENDERC_PRIVATE int32_t benderc_addfuncdef(BenderCompiler *c, BenderFuncDef *def) {
    BenderScope *scope = c->scope;
    while (scope) {
        if (scope->flags & BENDER_SCOPE_FUNCTION)
            break;
        scope = scope->parent;
    }
    bender_assert(scope, "could not add funcdef");
    bender_v_push(scope->defs, def);
    return bender_v_count(scope->defs) - 1;
}

/*
 * break
 *
 * jump :end or retn if in function
 */
BENDERC_PRIVATE BenderSlot benderc_break(BenderFopts opts, int32_t argn, const Bender *argv) {
    BenderCompiler *c = opts.compiler;
    BenderScope *scope = c->scope;
    if (argn > 1) {
        benderc_cerror(c, "expected at most 1 argument");
        return benderc_cslot(bender_wrap_nil());
    }

    /* Find scope to break from */
    while (scope) {
        if (scope->flags & (BENDER_SCOPE_FUNCTION | BENDER_SCOPE_WHILE))
            break;
        scope = scope->parent;
    }
    if (NULL == scope) {
        benderc_cerror(c, "break must occur in while loop or closure");
        return benderc_cslot(bender_wrap_nil());
    }

    /* Emit code to break from that scope */
    BenderFopts subopts = benderc_fopts_default(c);
    if (scope->flags & BENDER_SCOPE_FUNCTION) {
        if (c->ssa_sink) benderc_ssa_refuse(c, "special-form");
        if (!(scope->flags & BENDER_SCOPE_WHILE) && argn) {
            /* Closure body with return argument */
            subopts.flags |= BENDER_FOPTS_TAIL;
            benderc_value(subopts, argv[0]);
            return benderc_cslot(bender_wrap_nil());
        } else {
            /* while loop IIFE or no argument */
            if (argn) {
                subopts.flags |= BENDER_FOPTS_DROP;
                benderc_value(subopts, argv[0]);
            }
            benderc_emit(c, JOP_RETURN_NIL);
            return benderc_cslot(bender_wrap_nil());
        }
    } else {
        if (argn) {
            subopts.flags |= BENDER_FOPTS_DROP;
            benderc_value(subopts, argv[0]);
        }
        /* Tag the instruction so the while special can turn it into a proper jump */
        if (c->ssa_sink) benderc_ssa_break(c, scope);
        benderc_emit(c, 0x80 | JOP_JUMP);
        return benderc_cslot(bender_wrap_nil());
    }
}

/*
 * :whiletop
 * ...
 * :condition
 * jump-if-not cond :done
 * ...
 * jump :whiletop
 * :done
 */
BENDERC_PRIVATE BenderSlot benderc_while(BenderFopts opts, int32_t argn, const Bender *argv) {
    BenderCompiler *c = opts.compiler;
    BenderSlot cond;
    BenderFopts subopts = benderc_fopts_default(c);
    BenderScope tempscope;
    int32_t labelwt, labeld, labeljt, labelc, i;
    BenderSsaWhile ssa = {0};
    int infinite = 0;
    int is_nil_form = 0;
    int is_notnil_form = 0;
    uint8_t ifjmp = JOP_JUMP_IF;
    uint8_t ifnjmp = JOP_JUMP_IF_NOT;

    if (argn < 1) {
        benderc_cerror(c, "expected at least 1 argument to while");
        return benderc_cslot(bender_wrap_nil());
    }

    /* AI-authored (bytecode increment 3): generation 3 compiles the
     * condition in control context (specials_ctlflow.c). */
    if (c->ctlcond_codegen) return benderc_while_ctlcond(opts, argn, argv);

    labelwt = bender_v_count(c->buffer);

    benderc_scope(&tempscope, c, BENDER_SCOPE_WHILE, "while");
    if (c->ssa_sink) benderc_ssa_while(c, &ssa);

    /* Check for `(= nil _)` or `(not= nil _)` in condition, and if so, use the
     * jmpnl or jmpnn instructions. This let's us implement `(each ...)`
     * more efficiently. */
    Bender condform = argv[0];
    int is_falsy_form = 0;
    if (c->legacy_codegen) {
        if (benderc_check_nil_form(condform, &condform, BENDER_FUN_EQ)) {
            is_nil_form = 1;
            ifjmp = JOP_JUMP_IF_NIL;
            ifnjmp = JOP_JUMP_IF_NOT_NIL;
        }
        if (benderc_check_nil_form(condform, &condform, BENDER_FUN_NEQ)) {
            is_notnil_form = 1;
            ifjmp = JOP_JUMP_IF_NOT_NIL;
            ifnjmp = JOP_JUMP_IF_NIL;
        }
    } else {
        Bender inner;
        switch (benderc_branch_cond(c, condform, &inner)) {
            case BENDERC_COND_NIL:
                is_nil_form = 1;
                ifjmp = JOP_JUMP_IF_NIL;
                ifnjmp = JOP_JUMP_IF_NOT_NIL;
                break;
            case BENDERC_COND_NOTNIL:
                is_notnil_form = 1;
                ifjmp = JOP_JUMP_IF_NOT_NIL;
                ifnjmp = JOP_JUMP_IF_NIL;
                break;
            case BENDERC_COND_FALSY:
                is_falsy_form = 1;
                ifjmp = JOP_JUMP_IF_NOT;
                ifnjmp = JOP_JUMP_IF;
                break;
            default:
                break;
        }
        condform = inner;
    }

    /* Compile condition */
    cond = benderc_value(subopts, condform);

    /* Check for constant condition */
    if (cond.flags & BENDER_SLOT_CONSTANT) {
        /* Loop never executes */
        int never_executes = is_nil_form
                             ? !bender_checktype(cond.constant, BENDER_NIL)
                             : is_notnil_form
                             ? bender_checktype(cond.constant, BENDER_NIL)
                             : is_falsy_form
                             ? bender_truthy(cond.constant)
                             : !bender_truthy(cond.constant);
        if (never_executes) {
            if (c->ssa_sink) benderc_ssa_refuse(c, "special-form");
            benderc_popscope(c);
            return benderc_cslot(bender_wrap_nil());
        }
        /* Infinite loop */
        infinite = 1;
        if (c->ssa_sink) benderc_ssa_while_forever(opts, &ssa, argv[0]);
    } else if (c->ssa_sink) {
        benderc_ssa_while_test(c, &ssa, cond.ssa_value, ifnjmp);
    }

    /* Infinite loop does not need to check condition */
    labelc = infinite
             ? 0
             : benderc_emit_si(c, ifnjmp, cond, 0, 0);

    /* Compile body */
    for (i = 1; i < argn; i++) {
        subopts.flags = BENDER_FOPTS_DROP;
        benderc_freeslot(c, benderc_value(subopts, argv[i]));
    }

    /* Check if closure created in while scope. If so,
     * recompile in a function scope. */
    if (c->ssa_sink) benderc_ssa_while_end(c, &ssa);
    if (tempscope.flags & BENDER_SCOPE_CLOSURE) {
        subopts = benderc_fopts_default(c);
        tempscope.flags |= BENDER_SCOPE_UNUSED;
        benderc_popscope(c);
        if (c->buffer) bender_v__cnt(c->buffer) = labelwt;
        if (c->mapbuffer) bender_v__cnt(c->mapbuffer) = labelwt;

        benderc_scope(&tempscope, c, BENDER_SCOPE_FUNCTION, "while-iife");
        if (c->ssa_sink) benderc_ssa_refuse(c, "loop");

        /* Recompile in the function scope */
        cond = benderc_value(subopts, condform);
        if (!(cond.flags & BENDER_SLOT_CONSTANT)) {
            /* If not an infinite loop, return nil when condition false */
            benderc_emit_si(c, ifjmp, cond, 2, 0);
            benderc_emit(c, JOP_RETURN_NIL);
        }
        for (i = 1; i < argn; i++) {
            subopts.flags = BENDER_FOPTS_DROP;
            benderc_freeslot(c, benderc_value(subopts, argv[i]));
        }
        /* But now add tail recursion */
        int32_t tempself = benderc_regalloc_temp(&tempscope.ra, BENDERC_REGTEMP_0);
        benderc_emit(c, JOP_LOAD_SELF | ((uint32_t) tempself << 8));
        benderc_emit(c, JOP_TAILCALL | ((uint32_t) tempself << 8));
        benderc_regalloc_freetemp(&c->scope->ra, tempself, BENDERC_REGTEMP_0);
        /* Compile function */
        BenderFuncDef *def = benderc_pop_funcdef(c, bender_cstring("while"));
        bender_def_addflags(def);
        int32_t defindex = benderc_addfuncdef(c, def);
        /* Do basic optimization */
        if (!(c->scope->flags & BENDER_SCOPE_UNUSED)) {
            benderc_optimize_funcdef(c, def);
        }
        /* And then load the closure and call it. */
        int32_t cloreg = benderc_regalloc_temp(&c->scope->ra, BENDERC_REGTEMP_0);
        benderc_emit(c, JOP_CLOSURE | ((uint32_t) cloreg << 8) | ((uint32_t) defindex << 16));
        benderc_emit(c, JOP_CALL | ((uint32_t) cloreg << 8) | ((uint32_t) cloreg << 16));
        benderc_regalloc_freetemp(&c->scope->ra, cloreg, BENDERC_REGTEMP_0);
        c->scope->flags |= BENDER_SCOPE_CLOSURE;
        return benderc_cslot(bender_wrap_nil());
    }

    /* Compile jump to :whiletop */
    labeljt = bender_v_count(c->buffer);
    benderc_emit(c, JOP_JUMP);

    /* Calculate jumps */
    labeld = bender_v_count(c->buffer);
    if (!infinite) {
        check_16bit_jump(c, labelc, labeld);
        c->buffer[labelc] |= (uint32_t)(labeld - labelc) << 16;
    }

    check_24bit_jump(c, labeljt, labelwt);
    c->buffer[labeljt] |= (uint32_t)(labelwt - labeljt) << 8;

    /* Calculate breaks */
    for (int32_t i = labelwt; i < labeld; i++) {
        if (c->buffer[i] == (0x80 | JOP_JUMP)) {
            check_24bit_jump(c, i, labeld);
            c->buffer[i] = JOP_JUMP | ((uint32_t)(labeld - i) << 8);
        }
    }

    /* Pop scope and return nil slot */
    benderc_popscope(c);

    BenderSlot result = benderc_cslot(bender_wrap_nil());
    if (c->ssa_sink && !infinite) result.ssa_value = benderc_ssa_constant(c, result.constant, NULL);
    return result;
}

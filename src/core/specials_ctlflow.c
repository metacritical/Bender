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

/* AI-authored (bytecode increment 3, codegen generation 3): `if` and
 * `while` with their condition compiled in control context
 * (specials_ctlcond.c). Everything except the condition follows
 * benderc_if / benderc_while in specials_control.c step for step: the
 * same scopes, targets, bodies, constant-condition handling, closure
 * (while-iife) recompilation and break patching. A condition that is a
 * single leaf emits and patches exactly the generation-2 jump. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "util.h"
#include "vector.h"
#include "emit.h"
#include "state.h"
#include "regalloc.h"
#endif

/* The rest of benderc_if, from the condition on (condscope pushed). */
BENDERC_PRIVATE BenderSlot benderc_if_ctlcond(BenderFopts opts, Bender condform, Bender truebody,
        Bender falsebody, BenderSlot target) {
    BenderCompiler *c = opts.compiler;
    BenderScope tempscope;
    BenderFopts bodyopts = opts;
    BenderSlot left, right;
    BenderSsaIf ssa = {0};
    const int tail = opts.flags & BENDER_FOPTS_TAIL;
    const int drop = opts.flags & BENDER_FOPTS_DROP;
    bodyopts.flags &= ~BENDER_FOPTS_ACCEPT_SPLICE;
    BendercJumps j = {0};
    int r = benderc_condjump(c, condform, 1, &j);
    if (r != BENDERC_CJ_DYN) {
        /* Constant condition (no jump was emitted). */
        if (r == BENDERC_CJ_FALSE) {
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
        benderc_condjump_free(&j);
        target.ssa_value = right.ssa_value;
        return target;
    }
    benderc_condjump_patch(c, j.thru, bender_v_count(c->buffer));
    if (c->ssa_sink) {
        benderc_ssa_cond_target(c, j.thru, 1);
        benderc_ssa_if_arms(c, &ssa, benderc_ssa_cond_target(c, j.away, 0));
    }

    /* Condition left body */
    benderc_scope(&tempscope, c, 0, "if-true");
    left = benderc_value(bodyopts, truebody);
    if (!drop && !tail) benderc_copy(c, target, left);
    benderc_popscope(c);

    /* Compile jump to done */
    if (c->ssa_sink) benderc_ssa_else(c, &ssa);
    int32_t labeljd = bender_v_count(c->buffer);
    if (!tail && !(drop && bender_checktype(falsebody, BENDER_NIL))) benderc_emit(c, JOP_JUMP);

    /* Compile right body */
    int32_t labelr = bender_v_count(c->buffer);
    benderc_scope(&tempscope, c, 0, "if-false");
    right = benderc_value(bodyopts, falsebody);
    if (!drop && !tail) benderc_copy(c, target, right);
    benderc_popscope(c);
    if (c->ssa_sink) target.ssa_value = benderc_ssa_join(c, &ssa, left.ssa_value, right.ssa_value);

    /* Pop main scope */
    benderc_popscope(c);

    /* Write jumps - only add jump lengths if jump actually emitted */
    int32_t labeld = bender_v_count(c->buffer);
    benderc_condjump_patch(c, j.away, labelr);
    if (!tail && labeljd < labeld) {
        check_24bit_jump(c, labeljd, labeld);
        c->buffer[labeljd] |= (uint32_t)(labeld - labeljd) << 8;
    }
    benderc_condjump_free(&j);

    if (tail) target.flags |= BENDER_SLOT_RETURNED;
    return target;
}

/*
 * :whiletop
 * ... condition: falls through when true, jumps to :done when false
 * ...
 * jump :whiletop
 * :done
 */
BENDERC_PRIVATE BenderSlot benderc_while_ctlcond(BenderFopts opts, int32_t argn, const Bender *argv) {
    BenderCompiler *c = opts.compiler;
    BenderFopts subopts = benderc_fopts_default(c);
    BenderScope tempscope;
    int32_t labelwt, labeld, labeljt, i;
    int infinite = 0;
    BendercJumps j = {0};
    BenderSsaWhile ssa = {0};

    labelwt = bender_v_count(c->buffer);

    benderc_scope(&tempscope, c, BENDER_SCOPE_WHILE, "while");
    if (c->ssa_sink) benderc_ssa_while(c, &ssa);

    /* Compile condition */
    int r = benderc_condjump(c, argv[0], 1, &j);

    /* Check for constant condition */
    if (r != BENDERC_CJ_DYN) {
        /* Loop never executes */
        if (r == BENDERC_CJ_FALSE) {
            if (c->ssa_sink) benderc_ssa_refuse(c, "special-form");
            benderc_condjump_free(&j);
            benderc_popscope(c);
            return benderc_cslot(bender_wrap_nil());
        }
        /* Infinite loop */
        infinite = 1;
        if (c->ssa_sink) benderc_ssa_while_forever(opts, &ssa, argv[0]);
    } else if (c->ssa_sink) {
        benderc_ssa_cond_target(c, j.thru, 1);
        int32_t exit = benderc_ssa_cond_target(c, j.away, 0);
        benderc_ssa_while_arms(c, &ssa, j.ssa_compound ? ssa.header : j.ssa_test, exit);
    }
    benderc_condjump_patch(c, j.thru, bender_v_count(c->buffer));

    /* Compile body */
    for (i = 1; i < argn; i++) {
        subopts.flags = BENDER_FOPTS_DROP;
        benderc_freeslot(c, benderc_value(subopts, argv[i]));
    }

    /* Check if closure created in while scope. If so,
     * recompile in a function scope. */
    if (c->ssa_sink) benderc_ssa_while_end(c, &ssa);
    if (tempscope.flags & BENDER_SCOPE_CLOSURE) {
        benderc_condjump_free(&j);
        subopts = benderc_fopts_default(c);
        tempscope.flags |= BENDER_SCOPE_UNUSED;
        benderc_popscope(c);
        if (c->buffer) bender_v__cnt(c->buffer) = labelwt;
        if (c->mapbuffer) bender_v__cnt(c->mapbuffer) = labelwt;

        benderc_scope(&tempscope, c, BENDER_SCOPE_FUNCTION, "while-iife");
        if (c->ssa_sink) benderc_ssa_refuse(c, "loop");

        /* Recompile in the function scope: fall through to the return
         * when the condition is false, jump over it when true. */
        r = benderc_condjump(c, argv[0], 0, &j);
        if (r != BENDERC_CJ_TRUE) {
            /* If not an infinite loop, return nil when condition false */
            benderc_condjump_patch(c, j.thru, bender_v_count(c->buffer));
            benderc_emit(c, JOP_RETURN_NIL);
            benderc_condjump_patch(c, j.away, bender_v_count(c->buffer));
        }
        benderc_condjump_free(&j);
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
    if (!infinite) benderc_condjump_patch(c, j.away, labeld);
    benderc_condjump_free(&j);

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

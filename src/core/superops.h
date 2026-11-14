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

/* AI-authored (bytecode increment 2): shared, VM-independent support for the
 * one-argument call superinstructions JOP_CALL_K / JOP_CALL_I / JOP_CALL_1
 * (word predicates, compiler emission, inline-chunk rewrite). The
 * interpreter handlers are in vm_superops.h; the implementation of the
 * out-of-line helpers is src/core/superops.c. */

#ifndef BENDER_SUPEROPS_H_defined
#define BENDER_SUPEROPS_H_defined

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "compile.h"
#endif

/* Opcode (already masked) is one of the three call superinstructions. */
#define bender_superop_is_call_op(op) \
    ((op) == JOP_CALL_K || (op) == JOP_CALL_I || (op) == JOP_CALL_1)

/* Compiler side. A plan is decided without side effects, so benderc_call
 * can choose between the superinstruction and the legacy push sequence
 * before it emits anything. */
typedef struct {
    uint8_t op;        /* JOP_CALL_K, JOP_CALL_I or JOP_CALL_1 */
    uint8_t operand;   /* constant index, integer or argument slot */
    int add_constant;  /* callk: the key is not yet in the constant pool */
    Bender constant;   /* callk: the key */
} BenderSuperopPlan;

/* Whether c emits superinstructions: off under the legacy kill switch, under
 * BENDER_CODEGEN_SUPEROPS=0 and under a truthy :no-superop-codegen key in
 * the compile environment. */
int benderc_superop_codegen_requested(BenderTable *env, int legacy_codegen);

/* Plan a superinstruction for a non-tail call with these argument slots. */
int benderc_superop_plan(BenderCompiler *c, BenderSlot *slots, BenderSuperopPlan *plan);

/* Emit the planned superinstruction writing retslot. */
void benderc_superop_emit(BenderCompiler *c, BenderSlot retslot, BenderSlot fun,
                          const BenderSuperopPlan *plan);

/* Inlining at :optimize 2 shifts callk constant indices by the caller's pool
 * size; refuse a callee whose shifted indices could leave 8 bits, and refuse
 * any callee with a superinstruction when c has them switched off. */
int benderc_superop_inline_fits(BenderCompiler *c, const BenderFuncDef *def, int32_t nargs);

/* Codegen generation stamped into FuncDef flags for this compiler. */
int32_t benderc_superop_generation(const BenderCompiler *c);

#endif

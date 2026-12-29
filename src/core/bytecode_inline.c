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

/* AI-authored module split: bytecode inlining
 * (bender_bytecode_inline_chunk). Moved verbatim from src/core/bytecode.c
 * (behavior-preserving refactor); see docs/internals/bytecode-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "gc.h"
#include "util.h"
#include "vector.h"
#endif

/*
 * Inlining
 */

/* Rewrite a chunk of code for inline use. Returns a vector of uint32_ts to be freed with bender_v_free.
 * Use dest_slot = -1 to mean an inline tail call.
 * TODO - replace some of the asserts with return NULL to indicate inlining failed.
 * */
uint32_t *bender_bytecode_inline_chunk(BenderFuncDef *idef,
                                      int32_t dest_slot, uint32_t slot_delta, uint32_t const_delta) {
    int is_tail = dest_slot < 0;
    uint32_t *icode = idef->bytecode;
    uint32_t *code = NULL;
    int32_t *jump_pcs = NULL;
    int32_t *remap = NULL;
    /* Skip functions that are too hard for now */
    bender_assert(slot_delta < 256, "slot delta too big");
    bender_assert(idef->defs_length == 0, "no inlining closure functions");
    bender_assert(idef->environments_length == 0, "no inlining functions that reference closure environments");
    /* Patch instructions with slot shift and constant index shift. */
    for (int32_t pc = 0; pc < idef->bytecode_length; pc++) {
        enum BenderInstructionType itype = bender_instructions[icode[pc] & 0x7F];
        uint32_t newi = icode[pc];
        /* AI-authored: final guarded aliases must not leak into a later
         * caller's optimizer. Restore its baseline input even with legacy or
         * typed selection disabled; caller metadata may reselect only AFTER
         * all optimization. This preserves generation/PC-profile identity. */
        uint32_t op = newi & 0x7F;
        switch (op) {
            case JOP_ADD_NUM: op = JOP_ADD; break;
            case JOP_SUBTRACT_NUM: op = JOP_SUBTRACT; break;
            case JOP_MULTIPLY_NUM: op = JOP_MULTIPLY; break;
            case JOP_DIVIDE_NUM: op = JOP_DIVIDE; break;
        }
        newi = (newi & ~0x7FU) | op;
        /* rewrite slots. For now, assume adding slot delta will not overflow any slot indices */
        switch (itype) {
            case JINT_SES:
                bender_assert(0, "upvalue instruction not supported for inlining");
            case JINT_0:
            case JINT_L:
                break;
            case JINT_S:
                bender_assert((newi & 0x7F) != JOP_LOAD_SELF, "cannot inline lds instruction");
            /* fallthrough */
            case JINT_SI:
            case JINT_SU:
            case JINT_ST:
            case JINT_SL:
            case JINT_SD:
                newi += slot_delta << 8;
                break;
            case JINT_SC:
                newi += slot_delta << 8 | (const_delta << 16);
                break;
            case JINT_SS:
            case JINT_SSI:
            case JINT_SSU:
                newi += (slot_delta << 8) | (slot_delta << 16);
                break;
            case JINT_SSS:
                newi += (slot_delta << 8) | (slot_delta << 16) | (slot_delta << 24);
                break;
            case JINT_SSC:
                /* AI-authored (bytecode increment 2): JOP_CALL_K. The
                 * compiler only inlines when every shifted index still fits
                 * 8 bits (benderc_superop_inline_fits). */
                bender_assert((newi >> 24) + const_delta <= 0xFF, "inlined callk constant index too big");
                newi += (slot_delta << 8) | (slot_delta << 16) | (const_delta << 24);
                break;
        }
        if (is_tail) {
            bender_v_push(code, newi);
        } else {
            /* Account for new locations for jump targets */
            bender_v_push(remap, bender_v_count(code));
            /* Replace returns with move and jump to end of the block
             * Also fix tail calls that are no longer in tail position. */
            switch (icode[pc] & 0x7F) {
                default:
                    bender_v_push(code, newi);
                    break;
                case JOP_RETURN: {
                    uint32_t retreg = newi >> 8;
                    bender_assert(retreg < 0x10000U, "retreg too big");
                    bender_v_push(code, JOP_MOVE_NEAR | (dest_slot << 8) | (retreg << 16));
                    if (pc < idef->bytecode_length - 1) {
                        /* Last instruction doesn't need a jump. Jump-
                         * threading would take care of this, but why not
                         * generate better code earlier? */
                        bender_v_push(jump_pcs, bender_v_count(code));
                        bender_v_push(code, JOP_JUMP);
                    }
                }
                break;
                case JOP_RETURN_NIL: {
                    bender_v_push(code, JOP_LOAD_NIL | (dest_slot << 8));
                    if (pc < idef->bytecode_length - 1) { /* Ditto */
                        bender_v_push(jump_pcs, bender_v_count(code));
                        bender_v_push(code, JOP_JUMP);
                    }
                }
                break;
                case JOP_TAILCALL: {
                    /* Convert to a normal call and jump */
                    uint32_t callee = newi >> 8;
                    bender_assert(callee < 0x10000U, "callee too big");
                    bender_v_push(code, JOP_CALL | (dest_slot << 8) | (callee << 16));
                    if (pc < idef->bytecode_length - 1) { /* Ditto */
                        bender_v_push(jump_pcs, bender_v_count(code));
                        bender_v_push(code, JOP_JUMP);
                    }
                }
                break;
            }
        }
    }
    if (!is_tail) {
        bender_assert(bender_v_count(remap) == idef->bytecode_length, "bad remap");
        /* Fix jumps to account for the inserted jumps */
        for (int32_t old_pc = 0; old_pc < idef->bytecode_length; old_pc++) {
            switch (idef->bytecode[old_pc] & 0x7F) {
                default:
                    continue;
                case JOP_JUMP_IF:
                case JOP_JUMP_IF_NOT:
                case JOP_JUMP_IF_NOT_NIL:
                case JOP_JUMP_IF_NIL: {
                    int32_t pc = remap[old_pc];
                    int32_t old_jump = ((int32_t)(idef->bytecode[old_pc])) >> 16;
                    int32_t new_jump = remap[old_pc + old_jump] - pc;
                    code[pc] = (code[pc] & 0xFFFFU) | ((uint32_t)new_jump << 16);
                }
                continue;
                case JOP_JUMP: {
                    int32_t pc = remap[old_pc];
                    int32_t old_jump = ((int32_t)(idef->bytecode[old_pc])) >> 8;
                    int32_t new_jump = remap[old_pc + old_jump] - pc;
                    code[pc] = JOP_JUMP | ((uint32_t)new_jump << 8);
                }
                continue;
            }
        }
        bender_v_free(remap);
    }
    /* Now fix jumps to jump to the end of the generated block */
    while (bender_v_count(jump_pcs)) {
        int32_t pc = bender_v_last(jump_pcs);
        bender_v_pop(jump_pcs);
        int32_t target = bender_v_count(code) - pc;
        bender_assert(target > 0, "backwards jump");
        code[pc] = JOP_JUMP | ((uint32_t)target << 8);
    }
    bender_v_free(jump_pcs);
    return code;
}

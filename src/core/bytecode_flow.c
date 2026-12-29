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

/* AI-authored module split: control-flow cleanup passes: dead code, noop
 * removal with symbol-map rewrite, jump threading. Moved verbatim from
 * src/core/bytecode.c (behavior-preserving refactor); see
 * docs/internals/bytecode-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "gc.h"
#include "util.h"
#include "vector.h"
#include "bytecode_internal.h"
#endif

/* Traverse bytecode and remove unreachable code my marking it as a noop. */
void bender_bytecode_dead_code(BenderFuncDef *def) {
    int32_t *pcstack = NULL;
    uint32_t *code = def->bytecode;
    int32_t *codes = (int32_t *)code;
    int32_t len = def->bytecode_length;
    int32_t words = ((len - 1) / 32) + 1;
    uint32_t *visited_bitmap = array_allocate(sizeof(uint32_t), words);
    memset(visited_bitmap, 0, words * sizeof(uint32_t));
    bender_v_push(pcstack, 0);
    while (bender_v_count(pcstack)) {
        int32_t pc = bender_v_last(pcstack);
        bender_v_pop(pcstack);
        while (pc < len) {
            int32_t index = pc >> 5;
            int32_t mask = ((uint32_t)1) << (pc & 0x1F);
            if (visited_bitmap[index] & mask) break;
            visited_bitmap[index] |= mask;
            switch (code[pc] & 0x7F) {
                default:
                    pc++;
                    continue;
                case JOP_RETURN_NIL:
                case JOP_RETURN:
                case JOP_ERROR:
                case JOP_TAILCALL:
                    pc = len;
                    continue;
                case JOP_JUMP:
                    bender_v_push(pcstack, pc + (codes[pc] >> 8));
                    pc = len;
                    continue;
                case JOP_JUMP_IF:
                case JOP_JUMP_IF_NIL:
                case JOP_JUMP_IF_NOT:
                case JOP_JUMP_IF_NOT_NIL:
                    bender_v_push(pcstack, pc + (codes[pc] >> 16));
                    pc++;
                    continue;
            }
        }
    }
    for (int32_t pc = 0; pc < len; pc++) {
        if (!(visited_bitmap[pc >> 5] & (((uint32_t)1) << (pc & 0x1F)))) {
            code[pc] = JOP_NOOP;
        }
    }
    bender_free(visited_bitmap);
    bender_v_free(pcstack);
}

/* Handle remapping symbols when bytecode changes */
static void rewrite_symbolmap(BenderFuncDef *def, uint32_t *pc_map) {
    int32_t smout = 0;
    for (int32_t i = 0; i < def->symbolmap_length; i++) {
        BenderSymbolMap *sm = def->symbolmap + i;
        int keep = 1;
        /* Don't rewrite upvalue mappings */
        if (sm->birth_pc < UINT32_MAX) {
            sm->birth_pc = pc_map[sm->birth_pc];
            sm->death_pc = pc_map[sm->death_pc];
            /* entirely dead symbols can be removed from the symbol map. This can happen if a symbol is in dead code. */
            if (sm->death_pc > (uint32_t) def->bytecode_length) sm->death_pc = (uint32_t) def->bytecode_length;
            if (sm->birth_pc >= sm->death_pc) keep = 0;
        }
        /* Now shift if needed */
        if (keep) def->symbolmap[smout++] = *sm;
    }
    def->symbolmap_length = smout;
}

/* Remove all noops while preserving jumps and debugging information.
 * Useful as part of a filtering compiler pass. */
void bender_bytecode_remove_noops(BenderFuncDef *def) {

    /* Get an instruction rewrite map so we can rewrite jumps */
    uint32_t *pc_map = bender_smalloc(sizeof(uint32_t) * (1 + def->bytecode_length));
    uint32_t new_bytecode_length = 0;
    for (int32_t i = 0; i < def->bytecode_length; i++) {
        uint32_t instr = def->bytecode[i];
        uint32_t opcode = instr & 0x7F;
        pc_map[i] = new_bytecode_length;
        if (opcode != JOP_NOOP) {
            new_bytecode_length++;
        }
    }
    pc_map[def->bytecode_length] = new_bytecode_length;

    /* Linear scan rewrite bytecode and sourcemap. Also fix jumps. */
    int32_t j = 0;
    for (int32_t i = 0; i < def->bytecode_length; i++) {
        uint32_t instr = def->bytecode[i];
        uint32_t opcode = instr & 0x7F;
        int32_t old_jump_target = 0;
        int32_t new_jump_target = 0;
        switch (opcode) {
            case JOP_NOOP:
                continue;
            case JOP_JUMP:
                /* relative pc is in DS field of instruction */
                old_jump_target = i + (((int32_t)instr) >> 8);
                bender_assert(old_jump_target >= 0, "bounds");
                bender_assert(old_jump_target < def->bytecode_length, "bounds");
                new_jump_target = pc_map[old_jump_target];
                instr += (uint32_t)(new_jump_target - old_jump_target + (i - j)) << 8;
                break;
            case JOP_JUMP_IF:
            case JOP_JUMP_IF_NIL:
            case JOP_JUMP_IF_NOT:
            case JOP_JUMP_IF_NOT_NIL:
                /* relative pc is in ES field of instruction */
                old_jump_target = i + (((int32_t)instr) >> 16);
                bender_assert(old_jump_target >= 0, "bounds");
                bender_assert(old_jump_target < def->bytecode_length, "bounds");
                new_jump_target = pc_map[old_jump_target];
                instr += (uint32_t)(new_jump_target - old_jump_target + (i - j)) << 16;
                break;
            default:
                break;
        }
        def->bytecode[j] = instr;
        if (def->sourcemap != NULL) {
            def->sourcemap[j] = def->sourcemap[i];
        }
        j++;
    }

    /* Rewrite symbolmap */
    rewrite_symbolmap(def, pc_map);

    def->bytecode_length = new_bytecode_length;
    def->bytecode = bender_realloc(def->bytecode, def->bytecode_length * sizeof(uint32_t));
    bender_sfree(pc_map);
}

/* Simple Jump threading. Traverse basic blocks instead?
 * jump instructions are always last instruction in basic block. */
void bender_bytecode_jump_threading(BenderFuncDef *def) {
    int32_t blen = def->bytecode_length;
    uint32_t *code = def->bytecode;
    int32_t *codes = (int32_t *)code;
    int recur = 1;
    while (recur) {
        recur = 0;
        for (int32_t i = 0; i < blen; i++) {
            int32_t target;
            int is_branch = 0;
            switch (code[i] & 0x7F) {
                default:
                    continue;
                case JOP_MOVE_NEAR:
                case JOP_MOVE_FAR:
                    if (((codes[i] >> 8) & 0xFF) == (codes[i] >> 16)) {
                        /* Not really jump threading, but an easy optimization */
                        code[i] = JOP_NOOP;
                    }
                    continue;
                case JOP_JUMP:
                    target = i + (codes[i] >> 8);
                    break;
                case JOP_JUMP_IF:
                case JOP_JUMP_IF_NOT:
                case JOP_JUMP_IF_NIL:
                case JOP_JUMP_IF_NOT_NIL:
                    is_branch = 1;
                    target = i + (codes[i] >> 16);
                    break;
            }
            if (target == i) continue; /* infinite loop */
            if (target == i + 1) {
                code[i] = JOP_NOOP;
                recur = 1;
                continue;
            }
            while ((code[target] & 0x7F) == JOP_NOOP) { /* Skip noops */
                target++;
            }
            if ((code[target] & 0x7F) == JOP_RETURN_NIL && !is_branch) {
                code[i] = JOP_RETURN_NIL;
                recur = 1;
                continue;
            }
            /* update target */
            if ((code[target] & 0x7F) == JOP_JUMP) {
                target += (codes[target] >> 8);
            }
            uint32_t newcode;
            if (is_branch) {
                newcode = (code[i] & 0xFFFF) | ((uint32_t)(target - i) << 16);
            } else {
                newcode = (code[i] & 0xFF) | ((uint32_t)(target - i) << 8);
            }
            if (newcode != code[i]) recur = 1;
            code[i] = newcode;
        }
    }
}

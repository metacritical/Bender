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

/* AI-authored module split: private optimizer interface shared by the
 * bytecode_*.c passes (basic blocks, bitsets, pass entry points). Moved
 * verbatim from src/core/bytecode.c (behavior-preserving refactor); see
 * docs/internals/bytecode-module-map.md. */

#ifndef BENDER_BYTECODE_INTERNAL_H
#define BENDER_BYTECODE_INTERNAL_H

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#endif

/* Bitsets */

/* Embed bitset into array of uint32_ts */
static inline uint32_t bs_mask(int32_t index) {
    return ((uint32_t)1) << (index & 0x1F);
}
static inline uint32_t bs_indx(int32_t index) {
    return index >> 5;
}
static inline void bs_set_bit(uint32_t *bitset, int32_t index) {
    bitset[bs_indx(index)] |= bs_mask(index);
}
static inline void bs_clear_bit(uint32_t *bitset, int32_t index) {
    bitset[bs_indx(index)] &= ~(bs_mask(index));
}
static inline int bs_read_bit(uint32_t *bitset, int32_t index) {
    return (bitset[bs_indx(index)] & bs_mask(index)) ? 1 : 0;
}

/* Basic block structure. Only keep forward edges for now. */
typedef struct {
    int32_t start;
    int32_t end;
    int32_t next[2];
} BytecodeBB;

/* These operations can dispatch to a user method on a nonnumeric input.
 * DSE must keep the call; LVN must not reuse its result. The guarded
 * numeric aliases already have their own pinned, fresh-result cases.
 * AI-authored by OpenAI GPT-6.3 Astra. */
static inline int bender_bytecode_overloadable(uint32_t op) {
    switch (op) {
        case JOP_ADD: case JOP_ADD_IMMEDIATE:
        case JOP_SUBTRACT: case JOP_SUBTRACT_IMMEDIATE:
        case JOP_MULTIPLY: case JOP_MULTIPLY_IMMEDIATE:
        case JOP_DIVIDE: case JOP_DIVIDE_IMMEDIATE:
        case JOP_DIVIDE_FLOOR: case JOP_MODULO: case JOP_REMAINDER:
        case JOP_BNOT:
        case JOP_BAND: case JOP_BAND_IMMEDIATE:
        case JOP_BOR: case JOP_BOR_IMMEDIATE:
        case JOP_BXOR: case JOP_BXOR_IMMEDIATE:
        case JOP_SHIFT_LEFT: case JOP_SHIFT_LEFT_IMMEDIATE:
        case JOP_SHIFT_RIGHT: case JOP_SHIFT_RIGHT_IMMEDIATE:
        case JOP_SHIFT_RIGHT_UNSIGNED: case JOP_SHIFT_RIGHT_UNSIGNED_IMMEDIATE:
            return 1;
        default:
            return 0;
    }
}

typedef enum {
    BYTECODE_NOT_COMPARISON,
    BYTECODE_COMPARE_SLOTS,
    BYTECODE_COMPARE_IMMEDIATE
} BytecodeComparison;

/* An immediate comparison has a numeric RHS, so it cannot reach a compare
 * hook regardless of the LHS. AI-authored by OpenAI GPT-6.2 Sol Fast. */
static inline BytecodeComparison bender_bytecode_comparison(uint32_t op) {
    switch (op) {
        case JOP_COMPARE:
        case JOP_EQUALS: case JOP_NOT_EQUALS:
        case JOP_LESS_THAN: case JOP_LESS_THAN_EQUAL:
        case JOP_GREATER_THAN: case JOP_GREATER_THAN_EQUAL:
            return BYTECODE_COMPARE_SLOTS;
        case JOP_EQUALS_IMMEDIATE: case JOP_NOT_EQUALS_IMMEDIATE:
        case JOP_LESS_THAN_IMMEDIATE: case JOP_GREATER_THAN_IMMEDIATE:
            return BYTECODE_COMPARE_IMMEDIATE;
        default:
            return BYTECODE_NOT_COMPARISON;
    }
}

int bender_bytecode_comparison_has_pure_operand(const BenderFuncDef *def, int32_t start, int32_t pc);

/* Optimizer passes (extern since before the split; declared here for the
 * driver in bytecode_optimize.c). */
void bender_bytecode_local_value_numbering(BenderFuncDef *def, BytecodeBB *blocks, int32_t n_blocks);
void bender_bytecode_dead_code(BenderFuncDef *def);
void bender_bytecode_remove_noops(BenderFuncDef *def);
void bender_bytecode_jump_threading(BenderFuncDef *def);
void bender_bytecode_movopt_full(BenderFuncDef *def, BytecodeBB *blocks, int32_t nblocks);
/* AI-authored (bytecode increment 3): kill-aware liveness and debug
 * symbol-map maintenance for generation-3 dead-store removal
 * (bytecode_liveness.c). */
int bender_bytecode_dse_killaware(const BenderFuncDef *def);
int bender_bytecode_dse_cannot_fault(uint32_t op);
void bender_bytecode_liveness_solve(const BytecodeBB *blocks, int32_t nblocks, int32_t wordlen,
                                    uint32_t **ins, uint32_t **const uses, uint32_t **const kills,
                                    uint32_t **outs);
int bender_bytecode_dse_debuginfo(BenderFuncDef *def, int32_t pc, int32_t slot, int32_t movsrc);
void bender_bytecode_remove_unused_constants(BenderFuncDef *def);
void bender_bytecode_compact_slots(BenderFuncDef *def);

#endif

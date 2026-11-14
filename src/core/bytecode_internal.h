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
#include "features.h"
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

/* Optimizer passes (extern since before the split; declared here for the
 * driver in bytecode_optimize.c). */
void bender_bytecode_local_value_numbering(BenderFuncDef *def, BytecodeBB *blocks, int32_t n_blocks);
void bender_bytecode_dead_code(BenderFuncDef *def);
void bender_bytecode_remove_noops(BenderFuncDef *def);
void bender_bytecode_jump_threading(BenderFuncDef *def);
void bender_bytecode_movopt_full(BenderFuncDef *def, BytecodeBB *blocks, int32_t nblocks);
void bender_bytecode_remove_unused_constants(BenderFuncDef *def);
void bender_bytecode_compact_slots(BenderFuncDef *def);

#endif

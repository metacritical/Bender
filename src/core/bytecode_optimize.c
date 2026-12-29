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

/* AI-authored module split: optimizer driver with basic-block construction,
 * unused constant/closure removal and slot compaction. Moved verbatim from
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

/* Generate a bitmap for all instructions that are leaders
 * of basic blocks. Use this either to construct basic blocks
 * or quickly iterate over them. */
static uint32_t *bender_bytecode_leader_bitmap(BenderFuncDef *def) {
    uint32_t *code = def->bytecode;
    int32_t *codes = (int32_t *)code;
    int32_t len = def->bytecode_length;
    int32_t words = ((len - 1) / 32) + 1;
    uint32_t *leaders = array_allocate(sizeof(uint32_t), words);
    bender_assert(words >= 0, "bad len");
    memset(leaders, 0, (size_t) words * sizeof(uint32_t));
    int did_jump = 1; /* pc=0 is a leader */
    uint32_t target = 0;
    for (int32_t pc = 0; pc < len; pc++) {
        if (did_jump) bs_set_bit(leaders, pc);
        did_jump = 0;
        switch (code[pc] & 0x7F) {
            default:
                continue;
            case JOP_RETURN_NIL:
            case JOP_RETURN:
            case JOP_ERROR:
            case JOP_TAILCALL:
                did_jump = 1;
                continue;
            case JOP_JUMP:
                target = pc + (codes[pc] >> 8);
                bs_set_bit(leaders, target);
                did_jump = 1;
                continue;
            case JOP_JUMP_IF:
            case JOP_JUMP_IF_NIL:
            case JOP_JUMP_IF_NOT:
            case JOP_JUMP_IF_NOT_NIL:
                target = pc + (codes[pc] >> 16);
                bs_set_bit(leaders, target);
                did_jump = 1;
                continue;
        }
    }
    return leaders;
}

/* Generate basic blocks analysis */
static BytecodeBB *bender_bytecode_basic_blocks(BenderFuncDef *def, int32_t *n_blocks) {
    uint32_t *code = def->bytecode;
    int32_t *codes = (int32_t *)code;
    /* Allocate array of blocks to return */
    uint32_t *bitmap = bender_bytecode_leader_bitmap(def);
    int32_t len = def->bytecode_length;
    int32_t words = ((len - 1) / 32) + 1;
    int32_t block_count = 0;
    for (int32_t i = 0; i < words; i++) {
#ifdef BENDER_MSVC
        block_count += __popcnt(bitmap[i]);
#elif defined(__GNUC__)
        block_count += __builtin_popcount(bitmap[i]);
#else
        for (int j = 0; j < 32; j++) {
            uint32_t mask = ((uint32_t)1 << j);
            if (mask & bitmap[i]) block_count++;
        }
#endif
    }
    BytecodeBB *blocks = array_allocate(sizeof(BytecodeBB), block_count);
    int32_t next_block_i = 0;
    int32_t pc = 0;
    while (pc < len) {
        BytecodeBB bb;
        bb.start = pc;
        /* Advance to the next leader or the exclusive end. Test the bound
         * before indexing, including when len is a multiple of 32. */
        ++pc;
        while (pc < len && !bs_read_bit(bitmap, pc)) ++pc;
        bender_assert(pc <= len, "bad block end");
        bb.end = pc;
        bb.next[0] = -1;
        bb.next[1] = -1;
        blocks[next_block_i++] = bb;
    }
    bender_assert(next_block_i == block_count, "bad block count");
    /* add forward cfg edges */
    for (int32_t i = 0; i < block_count; i++) {
        int32_t target;
        bender_assert(blocks[i].end > blocks[i].start, "degenerate block start >= end");
        int32_t lastpc = blocks[i].end - 1;
        switch (code[lastpc] & 0x7F) {
            default:
                blocks[i].next[0] = i + 1; /* blocks sorted by increasing start */
                continue;
            case JOP_ERROR:
            case JOP_RETURN:
            case JOP_RETURN_NIL:
            case JOP_TAILCALL:
                continue;
            case JOP_JUMP_IF:
            case JOP_JUMP_IF_NIL:
            case JOP_JUMP_IF_NOT:
            case JOP_JUMP_IF_NOT_NIL:
                blocks[i].next[1] = i + 1; /* blocks sorted by increasing start */
                target = lastpc + (codes[lastpc] >> 16);
                break;
            case JOP_JUMP:
                target = lastpc + (codes[lastpc] >> 8);
                break;
        }
        /* Find block whose start = target */
        int32_t j;
        for (j = 0; j < block_count; j++) {
            if (blocks[j].start == target) {
                blocks[i].next[0] = j;
                break;
            }
        }
        bender_assert(j < block_count, "did not find next block");
    }
    bender_free(bitmap);
    *n_blocks = block_count;
    return blocks;
}

/* Remove unused closure defs */
static void bender_bytecode_remove_unused_closures_for_analysis(
    BenderFuncDef *def, const BenderRetainedDef *retained, int32_t count) {
    if (def->defs_length < 1) return;
    uint32_t *code = def->bytecode;
    int32_t words = ((def->defs_length - 1) >> 5) + 1;
    bender_assert(words > 0, "bad length");
    uint32_t *bitset = array_allocate(sizeof(uint32_t), words);
    memset(bitset, 0, words * sizeof(uint32_t));
    for (int32_t pc = 0; pc < def->bytecode_length; pc++) {
        uint32_t E = code[pc] >> 16;
        switch (code[pc] & 0x7F) {
            default:
                continue;
            case JOP_CLOSURE:
                bs_set_bit(bitset, E);
                continue;
        }
    }
    for (int32_t r = 0; r < count; r++) {
        if (retained[r].parent != def) continue;
        for (int32_t i = 0; i < def->defs_length; i++) {
            if (def->defs[i] == retained[r].child) {
                bs_set_bit(bitset, i);
                break;
            }
        }
    }

    /* Check if we need to compress closures */
    int remap = 0;
    for (int32_t i = 0; i < def->defs_length; i++) {
        if (!bs_read_bit(bitset, i)) {
            remap = 1;
            break;
        }
    }

    /* Remap closures */
    if (remap) {
        uint32_t *def_remaps = array_allocate(sizeof(uint32_t), def->defs_length);
        int32_t j = 0;
        for (int32_t i = 0; i < def->defs_length; i++) {
            def_remaps[i] = j;
            def->defs[j] = def->defs[i];
            if (bs_read_bit(bitset, i)) {
                j++;
            }
        }
        def->defs_length = j;
        for (int32_t pc = 0; pc < def->bytecode_length; pc++) {
            uint32_t E = code[pc] >> 16;
            switch (code[pc] & 0x7F) {
                default:
                    continue;
                case JOP_CLOSURE:
                    code[pc] = (code[pc] & 0xFFFF) | (def_remaps[E] << 16);
                    continue;
            }
        }
        bender_free(def_remaps);

        /* TODO - recalculate closure bitset and do more optimization */
    }

    bender_free(bitset);
}

void bender_bytecode_remove_unused_closures(BenderFuncDef *def) {
    bender_bytecode_remove_unused_closures_for_analysis(def, NULL, 0);
}

/* Remove unused constants from the constant buffer */
void bender_bytecode_remove_unused_constants(BenderFuncDef *def) {
    if (def->constants_length < 1) return;
    uint32_t *code = def->bytecode;
    int32_t words = ((def->constants_length - 1) >> 5) + 1;
    bender_assert(words > 0, "bad length");
    uint32_t *bitset = array_allocate(sizeof(uint32_t), words);
    memset(bitset, 0, words * sizeof(uint32_t));

    /* Quirk: We rely on the first N constants being the named arguments of a function for warnings
     * while making function calls. Preserve these in the case we have named arguments so we don't get
     * spurious warnings for unused named arguments (or miss warnings!) */
    if (def->flags & BENDER_FUNCDEF_FLAG_NAMEDARGS) {
        for (int32_t index = 0; index < def->named_args_count; index++) {
            bs_set_bit(bitset, index);
        }
    }

    for (int32_t pc = 0; pc < def->bytecode_length; pc++) {
        uint32_t E = code[pc] >> 16;
        switch (code[pc] & 0x7F) {
            default:
                continue;
            case JOP_LOAD_CONSTANT:
                bs_set_bit(bitset, E);
                continue;
            case JOP_CALL_K: /* AI-authored (bytecode increment 2) */
                bs_set_bit(bitset, code[pc] >> 24);
                continue;
        }
    }

    /* Check if we need to compress constants */
    int remap = 0;
    for (int32_t i = 0; i < def->constants_length; i++) {
        if (!bs_read_bit(bitset, i)) {
            remap = 1;
            break;
        }
    }

    /* Remap constants */
    if (remap) {
        uint32_t *constant_remaps = array_allocate(sizeof(uint32_t), def->constants_length);
        int32_t j = 0;
        for (int32_t i = 0; i < def->constants_length; i++) {
            constant_remaps[i] = j;
            def->constants[j] = def->constants[i];
            if (bs_read_bit(bitset, i)) {
                j++;
            }
        }
        def->constants_length = j;
        for (int32_t pc = 0; pc < def->bytecode_length; pc++) {
            uint32_t E = code[pc] >> 16;
            switch (code[pc] & 0x7F) {
                default:
                    continue;
                case JOP_LOAD_CONSTANT:
                    code[pc] = (code[pc] & 0xFFFF) | (constant_remaps[E] << 16);
                    continue;
                case JOP_CALL_K: /* remapped index only shrinks: stays 8-bit */
                    code[pc] = (code[pc] & 0xFFFFFF) | (constant_remaps[code[pc] >> 24] << 24);
                    continue;
            }
        }
        bender_free(constant_remaps);
    }

    bender_free(bitset);
}

/* Rename slots to normalize code and reduce def->slotcount */
void bender_bytecode_compact_slots(BenderFuncDef *def) {
    /* TODO - we would need to be somewhat careful in that case. */
    if (def->slotcount > 256) return;
    /* Remap: old slot -> new slot */
    /* Invert: new slot -> old slot */
    int32_t *remap = array_allocate(sizeof(int32_t), def->slotcount * 2);
    int32_t *invert = remap + def->slotcount;
    uint32_t *code = def->bytecode;
    int32_t len = def->bytecode_length;
    int32_t next_slot = def->arity;
    int32_t greatest = 0;
    for (int32_t i = 0; i < def->slotcount * 2; i++) remap[i] = -1;
    /* Pin closure slots for now */
    if (def->closure_bitset) {
        for (int32_t i = 0; i < def->slotcount; i++) {
            if (bs_read_bit(def->closure_bitset, i)) {
                remap[i] = i;
                invert[i] = i;
                greatest = i;
            }
        }
    }
    /* Pin arguments - TODO slots for unused arguments could be reused */
    for (int32_t i = 0; i < def->arity && i < def->slotcount; i++) {
        remap[i] = i;
        invert[i] = i;
        if (i > greatest) greatest = i;
    }
    if (def->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NAMEDARGS | BENDER_FUNCDEF_FLAG_STRUCTARG)) {
        remap[def->arity] = def->arity;
        invert[def->arity] = def->arity;
        next_slot++;
    }
    /* Rename 8 bit slots first, then larger slots */
    for (int32_t pc = 0; pc < len; pc++) {
        enum BenderInstructionType itype = bender_instructions[code[pc] & 0x7F];
        int nslots = 0;
        uint32_t slots[3];
        /* rewrite slots. For now, assume adding slot delta will not overflow any slot indices */
        switch (itype) {
            case JINT_0:
            case JINT_L:
                continue;
            case JINT_S:
                nslots = 1;
                slots[0] = (code[pc] >> 8) & 0xFFFFFFU;
                break;
            case JINT_SES:
            case JINT_SI:
            case JINT_SU:
            case JINT_ST:
            case JINT_SL:
            case JINT_SD:
            case JINT_SC:
                nslots = 1;
                slots[0] = (code[pc] >> 8) & 0xFFU;
                break;
            case JINT_SS:
                nslots = 2;
                slots[0] = (code[pc] >> 8) & 0xFFU;
                slots[1] = (code[pc] >> 16) & 0xFFFFU;
                break;
            case JINT_SSI:
            case JINT_SSU:
            case JINT_SSC:
                nslots = 2;
                slots[0] = (code[pc] >> 8) & 0xFFU;
                slots[1] = (code[pc] >> 16) & 0xFFU;
                break;
            case JINT_SSS:
                nslots = 3;
                slots[0] = (code[pc] >> 8) & 0xFFU;
                slots[1] = (code[pc] >> 16) & 0xFFU;
                slots[2] = code[pc] >> 24;
                break;
        }
        /* Find new slots */
        for (int i = 0; i < nslots; i++) {
            if (remap[slots[i]] == -1) {
                while (invert[next_slot] != -1) next_slot++;
                remap[slots[i]] = next_slot;
                invert[next_slot] = slots[i];
                next_slot++;
            }
            slots[i] = remap[slots[i]];
        }
        /* Now rewrite */
        switch (itype) {
            case JINT_0:
            case JINT_L:
                continue;
            case JINT_S:
                code[pc] = (code[pc] & 0xFFU) | (slots[0] << 8);
                break;
            case JINT_SES:
            case JINT_SI:
            case JINT_SU:
            case JINT_ST:
            case JINT_SL:
            case JINT_SD:
            case JINT_SC:
                code[pc] = (code[pc] & 0xFFFF00FFU) | ((slots[0] & 0xFF) << 8);
                break;
            case JINT_SS:
                code[pc] = (code[pc] & 0xFFU) | ((slots[0] & 0xFF) << 8) | (slots[1] << 16);
                break;
            case JINT_SSI:
            case JINT_SSU:
            case JINT_SSC:
                code[pc] = (code[pc] & 0xFF0000FFU) | ((slots[0] & 0xFF) << 8) | ((slots[1] & 0xFF) << 16);
                break;
            case JINT_SSS:
                code[pc] = (code[pc] & 0xFFU) | ((slots[0] & 0xFF) << 8)  | ((slots[1] & 0xFF) << 16) | (slots[2] << 24);
                break;
        }
    }
    /* Fix symbol mappings */
    int32_t smout = 0;
    for (int32_t i = 0; i < def->symbolmap_length; i++) {
        if (def->symbolmap[i].birth_pc == UINT32_MAX) {
            smout++;
            continue; /* upvalue */
        }
        BenderSymbolMap sm = def->symbolmap[i];
        uint32_t old_slot = sm.slot_index;
        if (remap[old_slot] != -1) { /* If not remapped, drop! */
            sm.slot_index = (uint32_t) remap[old_slot];
            def->symbolmap[smout++] = sm;
        }
    }
    def->symbolmap_length = smout;
    if (greatest + 1 > next_slot) next_slot = greatest + 1;
    def->slotcount = next_slot;
    bender_free(remap);
}

/* Entry point for optimization. The def should already be valid as determined by bender_verify.
 * The compiler may skip this check for performance but the assembler will not. */
void bender_bytecode_optimize_for_analysis(BenderFuncDef *def, int32_t level,
                                         const BenderRetainedDef *retained, int32_t count) {
    int32_t delta;
#ifdef BENDER_DEBUG
    int result = bender_verify(def);
    if (result != 0) {
        for (int32_t i = 0; i < def->bytecode_length; i++) {
            bender_eprintf("%4d: %Q\n", i, bender_asm_decode_instruction(def->bytecode[i]));
        }
    }
    bender_assert(result == 0, "input bytecode bad");
#endif
    if (level >= 0) {
        do { /* Fixpoint for instruction removal */
            int32_t before = def->bytecode_length;
            bender_bytecode_jump_threading(def);
            {
                int32_t nblocks = 0;
                BytecodeBB *basic_blocks = bender_bytecode_basic_blocks(def, &nblocks);
                bender_assert(nblocks > 0, "no blocks");
                if (level >= 1) {
                    /* TODO - allow limited value numbering at optimize = 0.
                     * Constant folding can currently remove named slots which can break debug info */
                    bender_bytecode_local_value_numbering(def, basic_blocks, nblocks);
                }
                /* This will currently also break debug info, although less severely than
                 * value numbering. At optimize=0, we should pin all named slots but allow
                 * constant propogation for anonymous intermediate computations */
                bender_bytecode_movopt_full(def, basic_blocks, nblocks);
                bender_free(basic_blocks);
            }
            bender_bytecode_dead_code(def);
            bender_bytecode_remove_noops(def);
            delta = def->bytecode_length - before;
#ifdef BENDER_BOOTSTRAP
            total_optimize_fixpoint_loops++;
#endif
        } while (delta < 0);
        bender_bytecode_remove_unused_constants(def);
        bender_bytecode_remove_unused_closures_for_analysis(def, retained, count);
        bender_bytecode_compact_slots(def);
    }
#ifdef BENDER_BOOTSTRAP
    total_instruction_count += def->bytecode_length;
    total_funcdefs_optimized++;
#endif
}

void bender_bytecode_optimize(BenderFuncDef *def, int32_t level) {
    bender_bytecode_optimize_for_analysis(def, level, NULL, 0);
}

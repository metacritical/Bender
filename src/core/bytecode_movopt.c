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

/* AI-authored module split: move optimization (unused-write removal) pass.
 * Moved verbatim from src/core/bytecode.c (behavior-preserving refactor);
 * see docs/internals/bytecode-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "gc.h"
#include "util.h"
#include "vector.h"
#include "bytecode_internal.h"
#endif

/* Only tuples and structs lead into their contents. Bound the walk and
 * reject signaling NaNs before a floating-point type test can quiet them
 * or raise FE_INVALID in the optimizer. AI-authored by OpenAI GPT-6.2 Sol Fast. */
static int comparison_constant_is_pure(Bender value, int *budget) {
    if (*budget == 0) return 0;
    --*budget;
#ifdef BENDER_NANBOX_64
    uint64_t magnitude = bender_u64(value) & UINT64_C(0x7FFFFFFFFFFFFFFF);
    if (magnitude > UINT64_C(0x7FF0000000000000) && magnitude < UINT64_C(0x7FF8000000000000))
        return 0;
#endif
    switch (bender_type(value)) {
        case BENDER_NUMBER:
        case BENDER_ABSTRACT:
            return 0;
        case BENDER_TUPLE: {
            BenderTuple tuple = bender_unwrap_tuple(value);
            for (int32_t i = 0; i < bender_tuple_length(tuple); i++) {
                if (!comparison_constant_is_pure(tuple[i], budget)) return 0;
            }
            return 1;
        }
        case BENDER_STRUCT: {
            BenderStruct st = bender_unwrap_struct(value);
            for (int32_t i = 0; i < bender_struct_capacity(st); i++) {
                if (!comparison_constant_is_pure(st[i].key, budget) ||
                        !comparison_constant_is_pure(st[i].value, budget)) return 0;
            }
            BenderStruct proto = bender_struct_proto(st);
            return !proto || comparison_constant_is_pure(bender_wrap_struct(proto), budget);
        }
        default:
            return 1;
    }
}

/* Find a local definition or type check excluding NaNs and compare hooks.
 * Never infer through a captured slot: a callback can change it without an
 * explicit local store.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
static int comparison_slot_is_pure(const BenderFuncDef *def, int32_t start, int32_t pc, uint32_t slot) {
    const uint32_t unknown_effects = BENDER_TFLAG_NUMBER | BENDER_TFLAG_ABSTRACT |
                                     BENDER_TFLAG_TUPLE | BENDER_TFLAG_STRUCT;
    int budget = 64;
    while (pc > start && budget-- > 0) {
        if (def->closure_bitset && bs_read_bit(def->closure_bitset, slot)) return 0;
        uint32_t instr = def->bytecode[--pc];
        uint32_t op = instr & 0x7F;
        uint32_t a = (instr >> 8) & 0xFF;
        uint32_t d = instr >> 8;
        uint32_t e = instr >> 16;
        switch (op) {
            case JOP_MOVE_NEAR:
                if (a == slot) slot = e;
                break;
            case JOP_MOVE_FAR:
                if (e == slot) slot = a;
                break;
            case JOP_LOAD_NIL: case JOP_LOAD_TRUE: case JOP_LOAD_FALSE: case JOP_LOAD_SELF:
            case JOP_MAKE_ARRAY: case JOP_MAKE_BUFFER: case JOP_MAKE_STRING: case JOP_MAKE_TABLE:
                if (d == slot) return 1;
                break;
            case JOP_MAKE_TUPLE: case JOP_MAKE_BRACKET_TUPLE: case JOP_MAKE_STRUCT:
                if (d == slot) return 0;
                break;
            case JOP_MAKE_SCRATCH_TUPLE:
                if (a == slot || e == slot) return 1; /* Both slots contain an array. */
                break;
            case JOP_LOAD_INTEGER: case JOP_CLOSURE: case JOP_IS_LAZY_SEQ:
                if (a == slot) return 1;
                break;
            case JOP_LOAD_CONSTANT:
                if (a == slot) {
                    int constant_budget = 64;
                    return comparison_constant_is_pure(def->constants[e], &constant_budget);
                }
                break;
            case JOP_TYPECHECK:
                if (a == slot && !(e & unknown_effects)) return 1;
                break;
            case JOP_NOOP:
                break;
            default:
                /* Other writes use A; stopping at a read of A is conservative. */
                if (a == slot) return bender_bytecode_comparison(op) != BYTECODE_NOT_COMPARISON;
                break;
        }
    }
    return 0;
}

/* Both operands must be safe: even classification can raise FE_INVALID
 * for a signaling NaN, and ordering can raise it for a quiet NaN. This
 * includes self-comparisons and comparisons against immediates.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
int bender_bytecode_comparison_is_pure(const BenderFuncDef *def, int32_t start, int32_t pc) {
    uint32_t instr = def->bytecode[pc];
    uint32_t op = instr & 0x7F;
    uint32_t lhs = (instr >> 16) & 0xFF;
    uint32_t rhs = instr >> 24;
    return comparison_slot_is_pure(def, start, pc, lhs) &&
           (bender_bytecode_comparison(op) == BYTECODE_COMPARE_IMMEDIATE || lhs == rhs ||
            comparison_slot_is_pure(def, start, pc, rhs));
}

/* Traverse backwards and remove writes that are never read.
 *
 * Algorithm:
 * 1. Keep a bitset for all slots
 * 2. For every instruction, extract touched slots.
 *    if slot is written to, check bit. If bit is already 1, remove instruction. Otherwise, mark bit to 1
 *    if slot is read from, mark bit to 0
 * 3. If we encounter a function call, set all bits to 0 for now. We can probably use the closure_bitset
 *    for more fine-grained tracking.
 *
 * As is, this can't do much since most primitives have side effects. We should combine with the lattice_types
 * analysis to allow removal of instructions that don't have side effects.
 *
 * mode == 0: Remove unused writes - bitset should be initialized to inverse of all dominated input
 *            slots (root node is all 0s, exit node is all 1s).
 * mode == 1: Fill bitset with input slots (uses) - slots that are read before writes
 * mode == 2: Fill bitset with output slots (defs) - all written slots (currently disabled;
 *            mode 1 fills killset with them instead, see below)
 *
 * oldset (generation 3, bytecode_liveness.c): mode 0 starts bitset from the
 * block's kill-aware live-out set and oldset from the generation-2
 * propagated set. Only instructions that can neither fault nor dispatch a
 * method are removed by the kill-aware deadness; other removable
 * instructions need the generation-2 deadness. Debug symbol maps are kept
 * consistent.
 */
static void bender_bytecode_movopt_basic_block(BenderFuncDef *def, BytecodeBB bb, uint32_t *bitset, int mode,
        uint32_t *oldset, uint32_t *killset) {
    if (bb.start >= bb.end) return; /* Degenerate block */
    int killaware = oldset != NULL;
    if (mode == 0) {
        /* Flip bits */
        for (int32_t word = 0; word < (((def->slotcount - 1) >> 5) + 1); word++) {
            bitset[word] = ~bitset[word];
            if (killaware) oldset[word] = ~oldset[word];
        }
    } else {
        memset(bitset, 0x00, (def->slotcount + 7) / 8);
    }
    for (int32_t i = bb.end - 1; i >= bb.start; i--) {
        int32_t ins[3];
        int32_t out = -1;
        int nins = 0;
        int pin = 0; /* side effects, don't remove */
        uint32_t I = def->bytecode[i];
        uint32_t Iop = I & 0x7F;
        uint32_t Ia = (I >> 8) & 0xFF;
        uint32_t Ib = (I >> 16) & 0xFF;
        uint32_t Ic = (I >> 24);
        uint32_t Id = (I >> 8);
        uint32_t Ie = (I >> 16);
        /* Whenever we execute an instruction that can yield or await, clear the bitset.
         * Closures could read some slots that seem to be unused, and then control could
         * return to our function. */
        switch (Iop) {
            default:
                bender_assert(0, "unhandled instruction");
                continue;
            case JOP_JUMP:
            case JOP_NOOP:
            case JOP_RETURN_NIL:
                continue;

            /* Side effects, don't remove */

            /* Write A, Read E */
            case JOP_CALL:
                /* Similar logic applies to tail calls, but they are always at the end of blocks anyway */
                out = Ia;
                pin = 1;
                nins = 1;
                ins[0] = Ie;
                break;
            case JOP_LENGTH:
                /* LEN can raise on an unsupported operand or invoke an abstract's length hook. */
                out = Ia;
                pin = 1;
                nins = 1;
                ins[0] = Ie;
                break;
            /* AI-authored (bytecode increment 2): write A, read callee B */
            case JOP_CALL_K:
            case JOP_CALL_I:
                out = Ia;
                pin = 1;
                nins = 1;
                ins[0] = Ib;
                break;
            /* Write A, Read B */
            case JOP_SIGNAL:
                out = Ia;
                nins = 1;
                ins[0] = Ib;
                pin = 1;
                break;
            /* Read A */
            case JOP_TYPECHECK:
            case JOP_JUMP_IF:
            case JOP_JUMP_IF_NOT:
            case JOP_JUMP_IF_NIL:
            case JOP_JUMP_IF_NOT_NIL:
            case JOP_SET_UPVALUE:
                nins = 1;
                pin = 1;
                ins[0] = Ia;
                break;
            /* Read D */
            case JOP_ERROR:
            case JOP_RETURN:
            case JOP_PUSH:
            case JOP_PUSH_ARRAY:
            case JOP_TAILCALL:
                pin = 1;
                nins = 1;
                ins[0] = Id;
                break;
            case JOP_PUT:
            case JOP_PUSH_3:
                nins = 3;
                pin = 1;
                ins[0] = Ia;
                ins[1] = Ib;
                ins[2] = Ic;
                break;
            /* Constructors write D, including slots above 255. */
            case JOP_MAKE_ARRAY:
            case JOP_MAKE_BUFFER:
            case JOP_MAKE_STRING:
            case JOP_MAKE_STRUCT:
            case JOP_MAKE_TABLE:
            case JOP_MAKE_TUPLE:
            case JOP_MAKE_BRACKET_TUPLE:
                out = Id;
                pin = 1; /* TODO - we need an instruction (or psuedo instruction) that can clear the stack but do nothing */
                break;
            case JOP_MAKE_SCRATCH_TUPLE:
                /* Reuse depends on the incoming E, so it is live before the
                 * instruction even if the VM replaces it. AI-authored by OpenAI GPT-6.2 Sol Fast. */
                out = Ia;
                nins = 1;
                ins[0] = Ie;
                pin = 1;
                break;
            case JOP_LOAD_INTEGER:
            case JOP_LOAD_CONSTANT:
            case JOP_LOAD_UPVALUE:
            case JOP_CLOSURE:
                out = Ia;
                break;
            /* Read A, B */
            case JOP_PUT_INDEX:
                nins = 2;
                ins[0] = Ia;
                ins[1] = Ib;
                pin = 1;
                break;
            /* Read A, E */
            case JOP_PUSH_2:
                nins = 2;
                ins[0] = Ia;
                ins[1] = Ie;
                pin = 1;
                break;
            /* A = B op C */
            /* AI-authored guarded aliases can invoke user methods even when
             * their destination is dead. Preserve effects and error order. */
            case JOP_ADD_NUM:
            case JOP_SUBTRACT_NUM:
            case JOP_MULTIPLY_NUM:
            case JOP_DIVIDE_NUM:
            case JOP_PROPAGATE:
            case JOP_RESUME:
            case JOP_CANCEL:
            case JOP_NEXT:
            case JOP_CALL_1:
            /* Indexed reads may throw or invoke user code. */
            case JOP_IN:
            case JOP_GET:
                pin = 1;
                out = Ia;
                nins = 2;
                ins[0] = Ib;
                ins[1] = Ic;
                break;

            /* Loads that write D */
            case JOP_LOAD_NIL:
            case JOP_LOAD_TRUE:
            case JOP_LOAD_FALSE:
            case JOP_LOAD_SELF:
                out = Id;
                break;

            /* Moves and similar */
            case JOP_MOVE_FAR:
                out = Ie;
                nins = 1;
                ins[0] = Ia;
                break;
            case JOP_MOVE_NEAR:
            case JOP_IS_LAZY_SEQ:
            case JOP_BNOT:
                out = Ia;
                nins = 1;
                ins[0] = Ie;
                break;

            /* A = B op C */
            case JOP_BAND:
            case JOP_BOR:
            case JOP_BXOR:
            case JOP_ADD:
            case JOP_SUBTRACT:
            case JOP_MULTIPLY:
            case JOP_DIVIDE:
            case JOP_DIVIDE_FLOOR:
            case JOP_MODULO:
            case JOP_REMAINDER:
            case JOP_SHIFT_LEFT:
            case JOP_SHIFT_RIGHT:
            case JOP_SHIFT_RIGHT_UNSIGNED:
            case JOP_GREATER_THAN:
            case JOP_LESS_THAN:
            case JOP_EQUALS:
            case JOP_COMPARE:
            case JOP_GREATER_THAN_EQUAL:
            case JOP_LESS_THAN_EQUAL:
            case JOP_NOT_EQUALS:
                out = Ia;
                nins = 2;
                ins[0] = Ib;
                ins[1] = Ic;
                break;

            /* A = op B imm */
            case JOP_ADD_IMMEDIATE:
            case JOP_SUBTRACT_IMMEDIATE:
            case JOP_MULTIPLY_IMMEDIATE:
            case JOP_DIVIDE_IMMEDIATE:
            case JOP_SHIFT_LEFT_IMMEDIATE:
            case JOP_SHIFT_RIGHT_IMMEDIATE:
            case JOP_SHIFT_RIGHT_UNSIGNED_IMMEDIATE:
            case JOP_GREATER_THAN_IMMEDIATE:
            case JOP_LESS_THAN_IMMEDIATE:
            case JOP_EQUALS_IMMEDIATE:
            case JOP_NOT_EQUALS_IMMEDIATE:
            case JOP_BAND_IMMEDIATE:
            case JOP_BOR_IMMEDIATE:
            case JOP_BXOR_IMMEDIATE:
                out = Ia;
                nins = 1;
                ins[0] = Ib;
                break;
            case JOP_IN_IMMEDIATE:
            case JOP_GET_INDEX:
                out = Ia;
                nins = 1;
                ins[0] = Ib;
                pin = 1;
                break;
        }
        /* Test and set output bit in bitmap. If already set, change to noop. */
        /* Add check to avoid messing with upvalues */
        if (mode == 0) {
            if (out != -1) {
                int dead = (killaware && !bender_bytecode_dse_cannot_fault(Iop)) ? bs_read_bit(oldset, out)
                           : bs_read_bit(bitset, out);
                /* Check for comparison effects only for otherwise dead writes.
                 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
                if (dead && bender_bytecode_comparison(Iop) != BYTECODE_NOT_COMPARISON)
                    pin = !bender_bytecode_comparison_is_pure(def, bb.start, i);
                if (!pin && dead && !bender_bytecode_overloadable(Iop) &&
                        (!def->closure_bitset || !bs_read_bit(def->closure_bitset, out))) {
                    int32_t movsrc = Iop == JOP_MOVE_NEAR ? (int32_t) Ie
                                     : Iop == JOP_MOVE_FAR ? (int32_t) Ia : -1;
                    if (!killaware || bender_bytecode_dse_debuginfo(def, i, out, movsrc))
                        def->bytecode[i] = JOP_NOOP;
                }
                bs_set_bit(bitset, out);
                if (killaware) bs_set_bit(oldset, out);
            }
            /* Clear input slots from bitmap */
            for (int j = 0; j < nins; j++) {
                bs_clear_bit(bitset, ins[j]);
                if (killaware) bs_clear_bit(oldset, ins[j]);
            }
        } else if (mode == 1) {
            /* Clear writes, set reads (in that order!) */
            if (out != -1) {
                bs_clear_bit(bitset, out);
                /* AI-authored (bytecode increment 3): the block's kill set. */
                if (killset) bs_set_bit(killset, out);
            }
            for (int j = 0; j < nins; j++) {
                bender_assert(ins[j] < def->slotcount, "slot too big");
                bs_set_bit(bitset, ins[j]);
            }
        }
    }
}

/* Generate use-def information for all basic blocks, then remove extra writes. */
void bender_bytecode_movopt_full(BenderFuncDef *def, BytecodeBB *blocks, int32_t nblocks) {

    /* Allocate nblocks bitmaps */
    int32_t wordlen = ((def->slotcount - 1) >> 5) + 1;
    bender_assert(wordlen > 0, "bad len");
    uint32_t **bitsets = array_allocate(sizeof(uint32_t *), nblocks);
    for (int32_t block_i = 0; block_i < nblocks; block_i++) {
        bitsets[block_i] = array_allocate(sizeof(uint32_t), wordlen);
        memset(bitsets[block_i], 0, wordlen * sizeof(uint32_t));
    }

    /* AI-authored (bytecode increment 3): generation 3 also needs each
     * block's kill set (filled by the mode-1 scan), its live-out set and
     * a copy of its use set; one allocation holds all three. */
    int killaware = bender_bytecode_dse_killaware(def);
    uint32_t **kills = NULL, **uses = NULL, **outs = NULL, *store = NULL;
    if (killaware) {
        /* AI-authored: compute the sizes in size_t and require they fit
         * array_allocate's int32 count before allocating. */
        size_t kill_count = 3 * (size_t) nblocks;
        size_t store_count = kill_count * (size_t) wordlen;
        bender_assert(store_count <= (size_t) INT32_MAX, "liveness store too large");
        kills = array_allocate(sizeof(uint32_t *), (int32_t) kill_count);
        uses = kills + nblocks;
        outs = uses + nblocks;
        store = array_allocate(sizeof(uint32_t), (int32_t) store_count);
        memset(store, 0, 3 * (size_t) nblocks * wordlen * sizeof(uint32_t));
        for (int32_t block_i = 0; block_i < nblocks; block_i++) {
            kills[block_i] = store + (size_t) block_i * wordlen;
            uses[block_i] = store + ((size_t) nblocks + block_i) * wordlen;
            outs[block_i] = store + (2 * (size_t) nblocks + block_i) * wordlen;
        }
    }

    /* Find all local block inputs */
    for (int32_t block_i = 0; block_i < nblocks; block_i++) {
        bender_bytecode_movopt_basic_block(def, blocks[block_i], bitsets[block_i], 1, NULL, kills ? kills[block_i] : NULL);
    }

    /* Generation 3: solve kill-aware liveness and start each block's
     * removal scan from its live-out set. */
    if (killaware) {
        for (int32_t block_i = 0; block_i < nblocks; block_i++)
            memcpy(uses[block_i], bitsets[block_i], wordlen * sizeof(uint32_t));
        bender_bytecode_liveness_solve(blocks, nblocks, wordlen, bitsets, uses, kills, outs);
        /* The generation-2 propagated sets, for instructions that may fault. */
        int recur = 1;
        while (recur) {
            recur = 0;
            for (int32_t block_i = 0; block_i < nblocks; block_i++) {
                for (int j = 0; j < 2; j++) {
                    int32_t block_next = blocks[block_i].next[j];
                    if (block_next != -1) {
                        for (int32_t i = 0; i < wordlen; i++) {
                            uint32_t before = uses[block_i][i];
                            uses[block_i][i] |= uses[block_next][i];
                            if (before != uses[block_i][i]) recur = 1;
                        }
                    }
                }
            }
        }
        for (int32_t block_i = 0; block_i < nblocks; block_i++) {
            bender_bytecode_movopt_basic_block(def, blocks[block_i], outs[block_i], 0, uses[block_i], NULL);
        }
        for (int32_t block_i = 0; block_i < nblocks; block_i++) bender_free(bitsets[block_i]);
        bender_free(bitsets);
        bender_free(store);
        bender_free(kills);
        return;
    }

    /* Propagate inputs to predecessors */
    int recur = 1;
    while (recur) {
        recur = 0;
        for (int32_t block_i = 0; block_i < nblocks; block_i++) {
            for (int j = 0; j < 2; j++) {
                int32_t block_next = blocks[block_i].next[j];
                if (block_next != -1) {
                    for (int32_t i = 0; i < wordlen; i++) {
                        uint32_t before = bitsets[block_i][i];
                        bitsets[block_i][i] |= bitsets[block_next][i];
                        if (before != bitsets[block_i][i]) recur = 1;
                    }
                }
            }
        }
    }

    /* Remove extra writes */
    for (int32_t block_i = 0; block_i < nblocks; block_i++) {
        bender_bytecode_movopt_basic_block(def, blocks[block_i], bitsets[block_i], 0, NULL, NULL);
    }

    /* Cleanup */
    for (int32_t block_i = 0; block_i < nblocks; block_i++) {
        bender_free(bitsets[block_i]);
    }
    bender_free(bitsets);
}

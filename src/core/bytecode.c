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

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "compile.h"
#include "gc.h"
#include "util.h"
#include "vector.h"
#endif

/* Bitsets */

/* Embed bitset into array of uint32_ts */
static uint32_t bs_mask(int32_t index) {
    return ((uint32_t)1) << (index & 0x1F);
}
static uint32_t bs_indx(int32_t index) {
    return index >> 5;
}
static void bs_set_bit(uint32_t *bitset, int32_t index) {
    bitset[bs_indx(index)] |= bs_mask(index);
}
static void bs_clear_bit(uint32_t *bitset, int32_t index) {
    bitset[bs_indx(index)] &= ~(bs_mask(index));
}
static int bs_read_bit(uint32_t *bitset, int32_t index) {
    return (bitset[bs_indx(index)] & bs_mask(index)) ? 1 : 0;
}

/* Look up table for instructions */
const enum BenderInstructionType bender_instructions[JOP_INSTRUCTION_COUNT] = {
    JINT_0, /* JOP_NOOP, */
    JINT_S, /* JOP_ERROR, */
    JINT_ST, /* JOP_TYPECHECK, */
    JINT_S, /* JOP_RETURN, */
    JINT_0, /* JOP_RETURN_NIL, */
    JINT_SSI, /* JOP_ADD_IMMEDIATE, */
    JINT_SSS, /* JOP_ADD, */
    JINT_SSI, /* JOP_SUBTRACT_IMMEDIATE, */
    JINT_SSS, /* JOP_SUBTRACT, */
    JINT_SSI, /* JOP_MULTIPLY_IMMEDIATE, */
    JINT_SSS, /* JOP_MULTIPLY, */
    JINT_SSI, /* JOP_DIVIDE_IMMEDIATE, */
    JINT_SSS, /* JOP_DIVIDE, */
    JINT_SSS, /* JOP_DIVIDE_FLOOR */
    JINT_SSS, /* JOP_MODULO, */
    JINT_SSS, /* JOP_REMAINDER, */
    JINT_SSS, /* JOP_BAND, */
    JINT_SSS, /* JOP_BOR, */
    JINT_SSS, /* JOP_BXOR, */
    JINT_SS, /* JOP_BNOT, */
    JINT_SSS, /* JOP_SHIFT_LEFT, */
    JINT_SSI, /* JOP_SHIFT_LEFT_IMMEDIATE, */
    JINT_SSS, /* JOP_SHIFT_RIGHT, */
    JINT_SSI, /* JOP_SHIFT_RIGHT_IMMEDIATE, */
    JINT_SSS, /* JOP_SHIFT_RIGHT_UNSIGNED, */
    JINT_SSU, /* JOP_SHIFT_RIGHT_UNSIGNED_IMMEDIATE, */
    JINT_SS, /* JOP_MOVE_FAR, */
    JINT_SS, /* JOP_MOVE_NEAR, */
    JINT_L, /* JOP_JUMP, */
    JINT_SL, /* JOP_JUMP_IF, */
    JINT_SL, /* JOP_JUMP_IF_NOT, */
    JINT_SL, /* JOP_JUMP_IF_NIL, */
    JINT_SL, /* JOP_JUMP_IF_NOT_NIL, */
    JINT_SSS, /* JOP_GREATER_THAN, */
    JINT_SSI, /* JOP_GREATER_THAN_IMMEDIATE, */
    JINT_SSS, /* JOP_LESS_THAN, */
    JINT_SSI, /* JOP_LESS_THAN_IMMEDIATE, */
    JINT_SSS, /* JOP_EQUALS, */
    JINT_SSI, /* JOP_EQUALS_IMMEDIATE, */
    JINT_SSS, /* JOP_COMPARE, */
    JINT_S, /* JOP_LOAD_NIL, */
    JINT_S, /* JOP_LOAD_TRUE, */
    JINT_S, /* JOP_LOAD_FALSE, */
    JINT_SI, /* JOP_LOAD_INTEGER, */
    JINT_SC, /* JOP_LOAD_CONSTANT, */
    JINT_SES, /* JOP_LOAD_UPVALUE, */
    JINT_S, /* JOP_LOAD_SELF, */
    JINT_SES, /* JOP_SET_UPVALUE, */
    JINT_SD, /* JOP_CLOSURE, */
    JINT_S, /* JOP_PUSH, */
    JINT_SS, /* JOP_PUSH_2, */
    JINT_SSS, /* JOP_PUSH_3, */
    JINT_S, /* JOP_PUSH_ARRAY, */
    JINT_SS, /* JOP_CALL, */
    JINT_S, /* JOP_TAILCALL, */
    JINT_SSS, /* JOP_RESUME, */
    JINT_SSU, /* JOP_SIGNAL, */
    JINT_SSS, /* JOP_PROPAGATE */
    JINT_SSS, /* JOP_IN, */
    JINT_SSS, /* JOP_GET, */
    JINT_SSS, /* JOP_PUT, */
    JINT_SSU, /* JOP_GET_INDEX, */
    JINT_SSU, /* JOP_PUT_INDEX, */
    JINT_SS, /* JOP_LENGTH */
    JINT_S, /* JOP_MAKE_ARRAY */
    JINT_S, /* JOP_MAKE_BUFFER */
    JINT_S, /* JOP_MAKE_STRING */
    JINT_S, /* JOP_MAKE_STRUCT */
    JINT_S, /* JOP_MAKE_TABLE */
    JINT_S, /* JOP_MAKE_TUPLE */
    JINT_S, /* JOP_MAKE_BRACKET_TUPLE */
    JINT_SSS, /* JOP_GREATER_THAN_EQUAL */
    JINT_SSS, /* JOP_LESS_THAN_EQUAL */
    JINT_SSS, /* JOP_NEXT */
    JINT_SSS, /* JOP_NOT_EQUALS, */
    JINT_SSI, /* JOP_NOT_EQUALS_IMMEDIATE, */
    JINT_SSS, /* JOP_CANCEL, */
    JINT_SSU, /* JOP_IN_IMMEDIATE, */
    JINT_SSU, /* JOP_BAND_IMMEDIATE, */
    JINT_SSU, /* JOP_BOR_IMMEDIATE, */
    JINT_SSU, /* JOP_BXOR_IMMEDIATE, */
    JINT_SS /* JOP_MAKE_SCRATCH_TUPLE, */
};

/* Keep track of how large corelib is. Useful
 * for minimizing code bloat. */
#ifdef BENDER_BOOTSTRAP
int64_t total_instruction_count = 0;
int64_t total_optimize_fixpoint_loops = 0;
int64_t total_funcdefs_optimized = 0;
#endif

/* Basic block structure. Only keep forward edges for now. */
typedef struct {
    int32_t start;
    int32_t end;
    int32_t next[2];
} BytecodeBB;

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
        uint32_t done;
        do {
            pc++;
            done = (pc >= len) || (bitmap[pc >> 5] & (((uint32_t)1) << (pc & 0x1F)));
        } while (!done);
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

/*
 * Local value numbering
 */

/* Pair of value number and optional slot */
typedef struct {
    int32_t value_number;
    uint16_t slot;
    int has_slot;
} VN;

/* Keep seen values for replacement in this structure */
typedef struct {
    BenderTable *value_lookup; /* Map instruction templates -> VN */
    int32_t *value_numbers; /* Map slot -> value numbers */
    BenderFuncDef *def;
} VNContext;

/* Reconstitute instructions (re-encode after changing parameters) */
static uint32_t recon_abc(uint32_t opcode, uint32_t A, uint32_t B, uint32_t C) {
    return (0x7F & opcode) |
           ((A & 0xFF) << 8) |
           ((B & 0xFF) << 16) |
           (C << 24);
}
static uint32_t recon_ae(uint32_t opcode, uint32_t A, uint32_t E) {
    return (0x7F & opcode) |
           ((A & 0xFF) << 8) |
           (E << 16);
}
static uint32_t recon_d(uint32_t opcode, uint32_t D) {
    return (0x7F & opcode) |
           (D << 8);
}

static double vn_encode_1arg(uint32_t opcode, int32_t vn) {
    /* Encode 7 bits for opcode 23 bits for vn */
    uint64_t vnu = (uint64_t)(vn + 0x20000);
    uint64_t integer = opcode | (vnu << 7);
    /* integer should be less than 53 significant bits */
    bender_assert(integer <= BENDER_INTMAX_DOUBLE, "encoding failure");
    return (double) integer;
}

static double vn_encode_2arg(uint32_t opcode, int32_t vn1, int32_t vn2) {
    /* Encode 7 bits for opcode, 23 bits each for vn1 and vn2 */
    uint64_t vn1u = (uint64_t)(vn1 + 0x20000);
    uint64_t vn2u = (uint64_t)(vn2 + 0x20000);
    uint64_t integer = opcode | (vn1u << 7) | (vn2u << 30);
    /* integer should be at most 53 significant bits */
    bender_assert(integer <= BENDER_INTMAX_DOUBLE, "encoding failure");
    return (double) integer;
}

static double vn_encode_vn(VN vn) {
    uint64_t vn64 = (uint64_t)(vn.value_number + 0x20000);
    uint64_t encoded = 0;
    encoded |= vn.slot & 0xFFFF;
    encoded |= vn.has_slot ? 0x10000 : 0;
    encoded |= vn64 << 17;
    bender_assert(encoded <= BENDER_INTMAX_DOUBLE, "encoding failure");
    union {
        double d;
        uint64_t u;
    } un;
    un.u = encoded;
    return un.d;
}

static VN vn_decode_vn(double encoded) {
    union {
        uint64_t u;
        double d;
    } un;
    un.d = encoded;
    VN ret;
    ret.has_slot = (un.u & 0x10000) ? 1 : 0;
    ret.slot = un.u & 0xFFFF;
    uint64_t x = ((un.u >> 17) - 0x20000);
    ret.value_number = (int32_t)x;
    return ret;
}

/* Get a value number for a given instruction key */
static VN vn_check_key(VNContext *ctx, double key) {
    VN zero = {0};
    Bender check = bender_table_get(ctx->value_lookup, bender_wrap_number(key));
    if (!bender_checktype(check, BENDER_NUMBER)) return zero;
    VN ret = vn_decode_vn(bender_unwrap_number(check));
    /* Ensure the value number is still valid */
    if (ret.has_slot) {
        if (ctx->value_numbers[ret.slot] != ret.value_number) {
            /* Look for a matching slot */
            for (int32_t i = 0; i < ctx->def->slotcount; i++) {
                if (ctx->value_numbers[i] == ret.value_number) {
                    ret.value_number = ctx->value_numbers[i];
                    return ret;
                }
            }
            return zero;
        }
    }
    return ret;
}

/* Generate a replacement instruction for the current one. If we can't get a good replacement, keep current */
static uint32_t vn_move_or_load(VNContext *ctx, uint32_t destination_slot, VN vn, uint32_t current_instruction) {
    if (vn.value_number < 0) {
        /* Constant, can be loaded in one instruction */
        ctx->value_numbers[destination_slot] = vn.value_number;
        if (vn.value_number == -1) return JOP_LOAD_NIL | (destination_slot << 8);
        if (vn.value_number == -2) return JOP_LOAD_FALSE | (destination_slot << 8);
        if (vn.value_number == -3) return JOP_LOAD_TRUE | (destination_slot << 8);
        if (vn.value_number <= -4) {
            if (destination_slot > 255) return current_instruction;
            /* Check me? */
            int32_t integer_constant = (int32_t)(int16_t)(-(vn.value_number + 4));
            return JOP_LOAD_INTEGER | ((destination_slot & 0xFF) << 8) | ((uint32_t)integer_constant << 16);
        }
        return current_instruction;
    } else {
        ctx->value_numbers[destination_slot] = vn.value_number;
        /* Emit a move */
        if (!vn.has_slot) return current_instruction;
        if (destination_slot == vn.slot) return JOP_NOOP;
        if ((destination_slot > 255) && vn.slot > 255) return current_instruction;
        /* Check if slot has been rewritten - if so, just use current instruction */
        if (ctx->value_numbers[vn.slot] != vn.value_number) return current_instruction;
        if (destination_slot > 255) {
            return JOP_MOVE_FAR | (destination_slot << 16) | ((uint32_t) vn.slot << 8);
        } else {
            return JOP_MOVE_NEAR | (destination_slot << 8) | ((uint32_t) vn.slot << 16);
        }
    }
}

/* Find the best slot for an input slot. If we can't find a better replacement, return current slot */
static uint32_t vn_find_reg(VNContext *ctx, int32_t value_number, uint32_t current_slot) {
    if (value_number == 0) return current_slot;
    /* TODO - take the earliest match, not the lowest slot number */
    for (int32_t i = 0; i < ctx->def->slotcount; i++) {
        if (ctx->value_numbers[i] == value_number) {
            return (uint32_t) i;
        }
    }
    return current_slot;
}

static void vn_add_lookup(VNContext *ctx, double key, VN vn) {
    bender_table_put(ctx->value_lookup, bender_wrap_number(key), bender_wrap_number(vn_encode_vn(vn)));
    if (vn.has_slot) {
        ctx->value_numbers[vn.slot] = vn.value_number;
    }
}

/* Check for constant propogation. Only implemented for small constants. */
static VN vn_const_prop(VNContext *ctx, uint32_t opcode, int32_t Bv, int32_t Cv) {
    (void) ctx; /* Will be needed for other constants besides 16 bit integers */
    VN zero = {0};
    if (Bv >= -3 || Cv >= -3) return zero;
    /* Both Bv and Cv are constant integers */
    int32_t b = (int16_t)((uint16_t) - (Bv + 4));
    int32_t c = (int16_t)((uint16_t) - (Cv + 4));
    int64_t result = 0; /* Extra precision for multiply */
    int is_bool = 0;
    int bool_result = 0;
    switch (opcode) {
        default:
            return zero;
        case JOP_SUBTRACT:
            result = (int64_t)(b - c);
            break;
        case JOP_ADD:
        case JOP_ADD_IMMEDIATE:
            result = (int64_t)(b + c);
            break;
        case JOP_MULTIPLY:
        case JOP_MULTIPLY_IMMEDIATE:
            result = (int64_t)(b * c);
            break;
        case JOP_DIVIDE_FLOOR:
            if (c <= 0 || b <= 0) return zero;
            result = (int64_t)(b / c);
            break;
        case JOP_REMAINDER:
            if (c <= 0) return zero;
            result = (int64_t)(b % c);
            break;
        case JOP_EQUALS:
        case JOP_EQUALS_IMMEDIATE:
            is_bool = 1;
            bool_result = b == c;
            break;
        case JOP_NOT_EQUALS:
        case JOP_NOT_EQUALS_IMMEDIATE:
            is_bool = 1;
            bool_result = b != c;
            break;
        case JOP_LESS_THAN:
        case JOP_LESS_THAN_IMMEDIATE:
            is_bool = 1;
            bool_result = b < c;
            break;
        case JOP_LESS_THAN_EQUAL:
            is_bool = 1;
            bool_result = b <= c;
            break;
        case JOP_GREATER_THAN:
        case JOP_GREATER_THAN_IMMEDIATE:
            is_bool = 1;
            bool_result = b > c;
            break;
        case JOP_GREATER_THAN_EQUAL:
            is_bool = 1;
            bool_result = b >= c;
            break;
        case JOP_BAND:
            result = (int64_t)(b & c);
            break;
        case JOP_BOR:
            result = (int64_t)(b | c);
            break;
        case JOP_BXOR:
            result = (int64_t)(b ^ c);
            break;
        case JOP_SHIFT_LEFT:
        case JOP_SHIFT_LEFT_IMMEDIATE: {
            if (c < 0 || c > 31) return zero;
            result = (int32_t)b << c;
        }
        break;
        case JOP_SHIFT_RIGHT:
        case JOP_SHIFT_RIGHT_IMMEDIATE: {
            if (c < 0 || c > 31) return zero;
            int32_t iresult = b >> c;
            result = iresult;
        }
        break;
        case JOP_SHIFT_RIGHT_UNSIGNED:
        case JOP_SHIFT_RIGHT_UNSIGNED_IMMEDIATE: {
            if (c < 0 || c > 31) return zero;
            int32_t b_sign_extend = (int32_t) b;
            uint32_t b_unsigned = (uint32_t) b_sign_extend;
            result = (int32_t)(b_unsigned >> c);
        }
        break;
    }
    if (result <= INT16_MAX && result >= INT16_MIN) {
        VN result_vn;
        if (is_bool) {
            result_vn.value_number = bool_result ? -3 : -2;
        } else {
            uint16_t uresult = (uint16_t) result;
            result_vn.value_number = (int32_t)(-4 - uresult);
        }
        result_vn.has_slot = 0;
        result_vn.slot = 0;
        return result_vn;
    }
    return zero;
}

/* Local value numbering routine - reduce number of loads, moves, and redundant computations.  */
/* TODO - slot maps for removed symbols can be removed */
void bender_bytecode_local_value_numbering(BenderFuncDef *def, BytecodeBB *blocks, int32_t n_blocks) {
    if (def->closure_bitset) return; /* Upvalues can be changed by side effects */
    if (def->bytecode_length >= 0x10000) return; /* Prevent overflow in value numbering */
    BenderTable value_lookup;
    bender_table_init(&value_lookup, 24);
    VNContext ctx;
    ctx.def = def;
    ctx.value_lookup = &value_lookup;
    ctx.value_numbers = array_allocate(sizeof(int32_t), def->slotcount);
    uint32_t *code = def->bytecode;
    for (int32_t blocki = 0; blocki < n_blocks; blocki++) {
        BytecodeBB block = blocks[blocki];
        int32_t nextv = 1 + def->slotcount; /* Reserve negative values */
        for (int32_t i = 0; i < def->slotcount; i++) ctx.value_numbers[i] = i + 1; /* initialize to some unique value */
        bender_table_clear(ctx.value_lookup);
        for (int32_t pc = block.start; pc < block.end; pc++) {
            uint32_t A = (code[pc] & 0xFF00U) >> 8;
            uint32_t B = (code[pc] & 0xFF0000U) >> 16;
            uint32_t C = code[pc] >> 24;
            uint32_t D = code[pc] >> 8;
            uint32_t E = code[pc] >> 16;
            uint32_t opcode = code[pc] & 0x7F;
            switch (opcode) {
                default:
                    bender_assert(0, "unhandled opcode");
                    continue;
                /* Moves */
                case JOP_MOVE_NEAR: {
                    int32_t Ev = ctx.value_numbers[E];
                    double key = vn_encode_1arg(opcode, Ev);
                    VN vn = vn_check_key(&ctx, key);
                    if (vn.value_number) {
                        code[pc] = vn_move_or_load(&ctx, A, vn, code[pc]);
                        continue;
                    }
                    E = vn_find_reg(&ctx, Ev, E);
                    /* TODO - this sequence is repetitive and could likely be folded into vn_add_lookup */
                    VN vnnext;
                    vnnext.has_slot = 1;
                    vnnext.slot = A;
                    vnnext.value_number = ctx.value_numbers[E];
                    vn_add_lookup(&ctx, key, vnnext);
                    code[pc] = recon_ae(opcode, A, E);
                    continue;
                }
                case JOP_MOVE_FAR: {
                    int32_t Av = ctx.value_numbers[A];
                    double key = vn_encode_1arg(opcode, Av);
                    VN vn = vn_check_key(&ctx, key);
                    if (vn.value_number) {
                        code[pc] = vn_move_or_load(&ctx, E, vn, code[pc]);
                        continue;
                    }
                    A = vn_find_reg(&ctx, Av, A);
                    VN vnnext;
                    vnnext.has_slot = 1;
                    vnnext.slot = E;
                    vnnext.value_number = ctx.value_numbers[A];
                    vn_add_lookup(&ctx, key, vnnext);
                    code[pc] = recon_ae(opcode, A, E);
                    continue;
                }

                /* Skips */
                case JOP_RETURN_NIL:
                case JOP_NOOP:
                case JOP_JUMP:
                    continue;

                /* Loads */
                case JOP_LOAD_NIL:
                    ctx.value_numbers[D] = -1;
                    continue;
                case JOP_LOAD_FALSE:
                    ctx.value_numbers[D] = -2;
                    continue;
                case JOP_LOAD_TRUE:
                    ctx.value_numbers[D] = -3;
                    continue;
                case JOP_LOAD_INTEGER:
                    ctx.value_numbers[A] = -4 - (int32_t)E;
                    continue;
                case JOP_LOAD_UPVALUE:
                case JOP_LOAD_SELF:
                case JOP_LOAD_CONSTANT:
                    ctx.value_numbers[A] = nextv++;
                    continue;

                /* Read D */
                case JOP_TAILCALL:
                case JOP_PUSH_ARRAY:
                case JOP_PUSH:
                case JOP_RETURN: {
                    int32_t Dv = ctx.value_numbers[D];
                    D = vn_find_reg(&ctx, Dv, D);
                    code[pc] = recon_d(opcode, D);
                    continue;
                }

                /* Read A, E */
                case JOP_PUSH_2: {
                    int32_t Av = ctx.value_numbers[A];
                    int32_t Ev = ctx.value_numbers[E];
                    A = vn_find_reg(&ctx, Av, A);
                    E = vn_find_reg(&ctx, Ev, E);
                    code[pc] = recon_ae(opcode, A, E);
                    continue;
                }

                /* Read A */
                case JOP_ERROR:
                case JOP_TYPECHECK:
                case JOP_SET_UPVALUE:
                case JOP_JUMP_IF:
                case JOP_JUMP_IF_NIL:
                case JOP_JUMP_IF_NOT:
                case JOP_JUMP_IF_NOT_NIL: {
                    int32_t Av = ctx.value_numbers[A];
                    A = vn_find_reg(&ctx, Av, A);
                    code[pc] = recon_ae(opcode, A, E);
                    /* TODO - for jumps, remove condition if we can prove always truthy or falsey using value number */
                    continue;
                }

                /* A = op E */
                case JOP_BNOT: {
                    int32_t Ev = ctx.value_numbers[E];
                    double key = vn_encode_1arg(opcode, Ev);
                    VN vn = vn_check_key(&ctx, key);
                    if (vn.value_number) {
                        code[pc] = vn_move_or_load(&ctx, A, vn, code[pc]);
                        continue;
                    }
                    E = vn_find_reg(&ctx, Ev, E);
                    code[pc] = recon_ae(opcode, A, E);
                    VN vnnext;
                    vnnext.has_slot = 1;
                    vnnext.slot = A;
                    vnnext.value_number = nextv++;
                    vn_add_lookup(&ctx, key, vnnext);
                    continue;
                }

                /* A = op E w/ side effects or not idempotent */
                case JOP_LENGTH:
                case JOP_CALL: {
                    int32_t Ev = ctx.value_numbers[E];
                    E = vn_find_reg(&ctx, Ev, E);
                    code[pc] = recon_ae(opcode, A, E);
                    ctx.value_numbers[A] = nextv++;
                    continue;
                }

                /* A = op B w/ side effects */
                case JOP_SIGNAL: {
                    int32_t Bv = ctx.value_numbers[B];
                    B = vn_find_reg(&ctx, Bv, B);
                    code[pc] = recon_abc(opcode, A, B, C);
                    ctx.value_numbers[A] = nextv++;
                    continue;
                }

                /* A = op */
                case JOP_MAKE_ARRAY:
                case JOP_MAKE_BUFFER:
                case JOP_MAKE_STRING:
                case JOP_MAKE_STRUCT:
                case JOP_MAKE_TABLE:
                case JOP_MAKE_TUPLE:
                case JOP_MAKE_BRACKET_TUPLE:
                case JOP_MAKE_SCRATCH_TUPLE:
                case JOP_CLOSURE: {
                    ctx.value_numbers[A] = nextv++;
                    continue;
                }

                /* A = B op C */
                case JOP_ADD:
                case JOP_SUBTRACT:
                case JOP_MULTIPLY:
                case JOP_DIVIDE:
                case JOP_MODULO:
                case JOP_REMAINDER:
                case JOP_DIVIDE_FLOOR:
                case JOP_LESS_THAN:
                case JOP_LESS_THAN_EQUAL:
                case JOP_GREATER_THAN:
                case JOP_GREATER_THAN_EQUAL:
                case JOP_BAND:
                case JOP_BOR:
                case JOP_BXOR:
                case JOP_SHIFT_LEFT:
                case JOP_SHIFT_RIGHT:
                case JOP_SHIFT_RIGHT_UNSIGNED:
                case JOP_COMPARE:
                case JOP_EQUALS:
                case JOP_NOT_EQUALS: {
                    int32_t Bv = ctx.value_numbers[B];
                    int32_t Cv = ctx.value_numbers[C];
                    /* Check for constant prop */
                    VN const_check = vn_const_prop(&ctx, opcode, Bv, Cv);
                    if (const_check.value_number) {
                        code[pc] = vn_move_or_load(&ctx, A, const_check, code[pc]);
                        continue;
                    }
                    double key = vn_encode_2arg(opcode, Bv, Cv);
                    /* TODO - promote to immediates if possible (if Cv is integer constant) */
                    VN vn = vn_check_key(&ctx, key);
                    if (vn.value_number) {
                        code[pc] = vn_move_or_load(&ctx, A, vn, code[pc]);
                        continue;
                    }
                    B = vn_find_reg(&ctx, Bv, B);
                    C = vn_find_reg(&ctx, Cv, C);
                    code[pc] = recon_abc(opcode, A, B, C);
                    VN vnnext;
                    vnnext.has_slot = 1;
                    vnnext.slot = A;
                    vnnext.value_number = nextv++;
                    vn_add_lookup(&ctx, key, vnnext);
                    continue;
                }

                /* A = B op C with side effects */
                case JOP_GET:
                case JOP_IN:
                case JOP_NEXT:
                case JOP_CANCEL:
                case JOP_RESUME:
                case JOP_PROPAGATE: {
                    int32_t Bv = ctx.value_numbers[B];
                    int32_t Cv = ctx.value_numbers[C];
                    B = vn_find_reg(&ctx, Bv, B);
                    C = vn_find_reg(&ctx, Cv, C);
                    code[pc] = recon_abc(opcode, A, B, C);
                    ctx.value_numbers[A] = nextv++;
                    continue;
                }

                /* A = B op IMM */
                case JOP_ADD_IMMEDIATE:
                case JOP_SUBTRACT_IMMEDIATE:
                case JOP_MULTIPLY_IMMEDIATE:
                case JOP_DIVIDE_IMMEDIATE:
                case JOP_NOT_EQUALS_IMMEDIATE:
                case JOP_EQUALS_IMMEDIATE:
                case JOP_LESS_THAN_IMMEDIATE:
                case JOP_GREATER_THAN_IMMEDIATE:
                case JOP_SHIFT_LEFT_IMMEDIATE:
                case JOP_SHIFT_RIGHT_IMMEDIATE:
                case JOP_SHIFT_RIGHT_UNSIGNED_IMMEDIATE:
                case JOP_BAND_IMMEDIATE:
                case JOP_BOR_IMMEDIATE:
                case JOP_BXOR_IMMEDIATE:
                case JOP_IN_IMMEDIATE:
                case JOP_GET_INDEX: {
                    int32_t Bv = ctx.value_numbers[B];
                    int16_t C_imm = (int8_t) C; /* To 16 bit and sign extend */
                    uint16_t encoded_C = (uint16_t)C_imm;
                    int32_t Cv = -4 - (int32_t)encoded_C;
                    /* Check constant prop */
                    {
                        VN check_const_prop = vn_const_prop(&ctx, opcode, Bv, Cv);
                        if (check_const_prop.value_number) {
                            code[pc] = vn_move_or_load(&ctx, A, check_const_prop, code[pc]);
                            continue;
                        }
                    }
                    double key = vn_encode_2arg(opcode, Bv, Cv);
                    VN vn = vn_check_key(&ctx, key);
                    if (vn.value_number) {
                        code[pc] = vn_move_or_load(&ctx, A, vn, code[pc]);
                        continue;
                    }
                    B = vn_find_reg(&ctx, Bv, B);
                    code[pc] = recon_abc(code[pc], A, B, C);
                    VN vnnext;
                    vnnext.has_slot = 1;
                    vnnext.slot = A;
                    vnnext.value_number = nextv++;
                    vn_add_lookup(&ctx, key, vnnext);
                    continue;
                }

                /* Read A, B, C */
                case JOP_PUSH_3:
                case JOP_PUT: {
                    int32_t Av = ctx.value_numbers[A];
                    int32_t Bv = ctx.value_numbers[B];
                    int32_t Cv = ctx.value_numbers[C];
                    A = vn_find_reg(&ctx, Av, A);
                    B = vn_find_reg(&ctx, Bv, B);
                    C = vn_find_reg(&ctx, Cv, C);
                    code[pc] = recon_abc(code[pc], A, B, C);
                    continue;
                }
                break;

                /* Read A, B */
                case JOP_PUT_INDEX: {
                    int32_t Av = ctx.value_numbers[A];
                    int32_t Bv = ctx.value_numbers[B];
                    A = vn_find_reg(&ctx, Av, A);
                    B = vn_find_reg(&ctx, Bv, B);
                    code[pc] = recon_abc(code[pc], A, B, C);
                    continue;
                }
            }
        }
    }
    bender_free(ctx.value_numbers);
    bender_table_deinit(&value_lookup);
}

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
            }
        }
        bender_free(constant_remaps);
    }

    bender_free(bitset);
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
 * mode == 2: Fill bitset with output slots (defs) - all written slots (currently disabled)
 */
static void bender_bytecode_movopt_basic_block(BenderFuncDef *def, BytecodeBB bb, uint32_t *bitset, int mode) {
    if (bb.start >= bb.end) return; /* Degenerate block */
    if (mode == 0) {
        /* Flip bits */
        for (int32_t word = 0; word < (((def->slotcount - 1) >> 5) + 1); word++) {
            bitset[word] = ~bitset[word];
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
            /* Write A */
            case JOP_MAKE_ARRAY:
            case JOP_MAKE_BUFFER:
            case JOP_MAKE_STRING:
            case JOP_MAKE_STRUCT:
            case JOP_MAKE_TABLE:
            case JOP_MAKE_TUPLE:
            case JOP_MAKE_BRACKET_TUPLE:
            case JOP_MAKE_SCRATCH_TUPLE:
                out = Ia;
                pin = 1; /* TODO - we need an instruction (or psuedo instruction) that can clear the stack but do nothing */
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
            case JOP_PROPAGATE:
            case JOP_RESUME:
            case JOP_CANCEL:
            case JOP_NEXT:
                pin = 1;
                out = Ia;
                nins = 2;
                ins[0] = Ib;
                ins[1] = Ic;
                break;

            /* No side effects below, can remove.
             * Some of these instructions may have side effects if
             * the inputs are abstracts. */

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
            case JOP_LENGTH:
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
            case JOP_IN:
            case JOP_GET:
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
            case JOP_IN_IMMEDIATE:
            case JOP_GET_INDEX:
                out = Ia;
                nins = 1;
                ins[0] = Ib;
                break;
        }
        /* Test and set output bit in bitmap. If already set, change to noop. */
        /* Add check to avoid messing with upvalues */
        if (mode == 0) {
            if (out != -1) {
                if (!pin && bs_read_bit(bitset, out) &&
                        (!def->closure_bitset || !bs_read_bit(def->closure_bitset, out))) {
                    def->bytecode[i] = JOP_NOOP;
                }
                bs_set_bit(bitset, out);
            }
            /* Clear input slots from bitmap */
            for (int j = 0; j < nins; j++) {
                bs_clear_bit(bitset, ins[j]);
            }
        } else if (mode == 1) {
            /* Clear writes, set reads (in that order!) */
            if (out != -1) bs_clear_bit(bitset, out);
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

    /* Find all local block inputs */
    for (int32_t block_i = 0; block_i < nblocks; block_i++) {
        bender_bytecode_movopt_basic_block(def, blocks[block_i], bitsets[block_i], 1);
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
        bender_bytecode_movopt_basic_block(def, blocks[block_i], bitsets[block_i], 0);
    }

    /* Cleanup */
    for (int32_t block_i = 0; block_i < nblocks; block_i++) {
        bender_free(bitsets[block_i]);
    }
    bender_free(bitsets);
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

/* Verify some bytecode */
int bender_verify(BenderFuncDef *def) {
    int vargs = !!(def->flags & BENDER_FUNCDEF_FLAG_VARARG);
    int32_t i;
    int32_t maxslot = def->arity + vargs;
    int32_t sc = def->slotcount;

    if (def->environments_length > 256) return 15;
    if (def->bytecode_length == 0) return 1;

    if (maxslot > sc) return 2;

    /* Verify each instruction */
    for (i = 0; i < def->bytecode_length; i++) {
        uint32_t instr = def->bytecode[i];
        /* Check for invalid instructions */
        if ((instr & 0x7F) >= JOP_INSTRUCTION_COUNT) {
            return 3;
        }
        enum BenderInstructionType type = bender_instructions[instr & 0x7F];
        switch (type) {
            case JINT_0:
                continue;
            case JINT_S: {
                if ((int32_t)(instr >> 8) >= sc) return 4;
                continue;
            }
            case JINT_SI:
            case JINT_SU:
            case JINT_ST: {
                if ((int32_t)((instr >> 8) & 0xFF) >= sc) return 4;
                continue;
            }
            case JINT_L: {
                int32_t jumpdest = i + (((int32_t)instr) >> 8);
                if (jumpdest < 0 || jumpdest >= def->bytecode_length) return 5;
                continue;
            }
            case JINT_SS: {
                if ((int32_t)((instr >> 8) & 0xFF) >= sc ||
                        (int32_t)(instr >> 16) >= sc) return 4;
                continue;
            }
            case JINT_SSI:
            case JINT_SSU: {
                if ((int32_t)((instr >> 8) & 0xFF) >= sc ||
                        (int32_t)((instr >> 16) & 0xFF) >= sc) return 4;
                continue;
            }
            case JINT_SL: {
                int32_t jumpdest = i + (((int32_t)instr) >> 16);
                if ((int32_t)((instr >> 8) & 0xFF) >= sc) return 4;
                if (jumpdest < 0 || jumpdest >= def->bytecode_length) return 5;
                continue;
            }
            case JINT_SSS: {
                if (((int32_t)(instr >> 8) & 0xFF) >= sc ||
                        ((int32_t)(instr >> 16) & 0xFF) >= sc ||
                        ((int32_t)(instr >> 24) & 0xFF) >= sc) return 4;
                continue;
            }
            case JINT_SD: {
                if ((int32_t)((instr >> 8) & 0xFF) >= sc) return 4;
                if ((int32_t)(instr >> 16) >= def->defs_length) return 6;
                continue;
            }
            case JINT_SC: {
                if ((int32_t)((instr >> 8) & 0xFF) >= sc) return 4;
                if ((int32_t)(instr >> 16) >= def->constants_length) return 7;
                continue;
            }
            case JINT_SES: {
                /* How can we check the last slot index? We need info parent funcdefs. Resort
                 * to runtime checks for now. Maybe invalid upvalue references could be defaulted
                 * to nil? (don't commit to this in the long term, though) */
                if ((int32_t)((instr >> 8) & 0xFF) >= sc) return 4;
                if ((int32_t)((instr >> 16) & 0xFF) >= def->environments_length) return 8;
                continue;
            }
        }
    }

    /* Verify last instruction is either a jump, return, return-nil, or tailcall. Eventually,
     * some real flow analysis would be ideal, but this should be very effective. Will completely
     * prevent running over the end of bytecode. However, valid functions with dead code will
     * be rejected. */
    {
        uint32_t lastop = def->bytecode[def->bytecode_length - 1] & 0xFF;
        switch (lastop) {
            default:
                return 9;
            case JOP_RETURN:
            case JOP_RETURN_NIL:
            case JOP_JUMP:
            case JOP_ERROR:
            case JOP_TAILCALL:
                break;
        }
    }

    /* Verify debug info - slotmapping, etc. */
    for (int32_t i = def->symbolmap_length - 1; i >= 0; i--) {
        BenderSymbolMap jsm = def->symbolmap[i];
        if (jsm.birth_pc == UINT32_MAX) {
            if (jsm.death_pc >= (uint32_t) def->environments_length) {
                return 10;
                /* We should also check jsm.slot_index */
            }
        } else {
            if (jsm.slot_index >= (uint32_t) def->slotcount) {
                return 11;
            }
            if (jsm.birth_pc != UINT32_MAX && jsm.birth_pc >= (uint32_t) def->bytecode_length) {
                return 12;
            }
            if (jsm.death_pc != UINT32_MAX && jsm.death_pc > (uint32_t) def->bytecode_length) {
                return 13;
            }
        }
        if (jsm.symbol == NULL) {
            return 14;
        }
    }

    return 0;
}

/* AI-authored C0 inventory. Diagnostic facts only, never an escape proof.
 * Requested allocation payload is bounded, not allocator/GC resident memory.
 * No user values are used as map keys, hashed, compared, or formatted here. */
#define INV_BYTES ((size_t)16777216)
#define INV_WORDS 65536
#define INV_ENTRIES 16384
#define INV_DEFS 4096
#define INV_EDGES 16384
#define INV_DEPTH 128
#define INV_MAPS 65536
#define INV_NAMES 65536
#define INV_NAME 256
#define INV_WORK 2097152
#define INV_RESERVE ((size_t)65536)
#ifdef BENDER_INVENTORY_TEST_GC
static int bender_inventory_test_gc;
#endif

typedef struct {
    const BenderFuncDef *def;
    int32_t id, next, index;
} InventoryFrame;

typedef struct {
    const BenderFuncDef *keys[INV_DEFS];
    int32_t ids[INV_DEFS];
    uint8_t active[INV_DEFS];
    InventoryFrame stack[INV_DEPTH + 1];
} InventoryWorkspace;

typedef struct {
    size_t bytes;
    int32_t words, entries, defs, edges, maps, names, work, sites;
    int budget, invalid;
    InventoryWorkspace *ws;
    BenderArray *functions, *references;
} Inventory;

/* A charge is committed only after every bound is checked. */
static int inventory_charge(Inventory *s, size_t count, size_t width) {
    if (width && count > (SIZE_MAX / width)) { s->budget = 1; return 0; }
    size_t bytes = count * width;
    if (bytes > INV_BYTES || s->bytes > INV_BYTES - bytes) {
        s->budget = 1;
        return 0;
    }
    s->bytes += bytes;
    return 1;
}

static int inventory_work(Inventory *s, int32_t count) {
    if (count < 0 || count > INV_WORK - s->work) { s->budget = 1; return 0; }
    s->work += count;
    return 1;
}

static int inventory_entry(Inventory *s) {
    if (s->entries == INV_ENTRIES || !inventory_work(s, 1)) { s->budget = 1; return 0; }
    return 1;
}

static void inventory_put(BenderTable *t, const char *key, Bender x) {
    bender_table_put(t, bender_ckeywordv(key), x);
}
static void inventory_int(BenderTable *t, const char *key, int32_t x) {
    inventory_put(t, key, bender_wrap_integer(x));
}
static void inventory_kw(BenderTable *t, const char *key, const char *x) {
    inventory_put(t, key, bender_ckeywordv(x));
}
static void inventory_bool(BenderTable *t, const char *key, int x) {
    inventory_put(t, key, bender_wrap_boolean(x));
}

/* Capacity is a power of two and > 2 * maximum fields. No rehash occurs.
 * Terminal/root maps are paid from INV_RESERVE, not allocated on exhaustion. */
static BenderTable *inventory_table(Inventory *s, int32_t capacity) {
    if (!inventory_charge(s, 1, sizeof(BenderTable)) ||
            !inventory_charge(s, (size_t)capacity, sizeof(BenderKV))) return NULL;
    /* table() rounds even powers of two up once: pass capacity - 1. */
    return bender_table(capacity - 1);
}

static BenderArray *inventory_array(Inventory *s, int32_t capacity) {
    if (!inventory_charge(s, 1, sizeof(BenderArray)) ||
            !inventory_charge(s, (size_t)capacity, sizeof(Bender))) return NULL;
    return bender_array(capacity);
}

static int inventory_room(Inventory *s, BenderArray *a) {
    if (a->count < a->capacity) return 1;
    int32_t capacity = a->capacity ? 2 * a->capacity : 4;
    if (!inventory_charge(s, (size_t)capacity, sizeof(Bender))) return 0;
    bender_array_ensure(a, capacity, 1);
    return 1;
}

/* Scalar/pointer presence only: this is not a backing-store certificate.
 * Never reads closure bitsets/constants/environments or child elements. */
static int inventory_preflight(const BenderFuncDef *d) {
    if (!d || d->slotcount < 0 || d->arity < 0 || d->min_arity < 0 ||
            d->max_arity < d->arity || d->min_arity > d->arity ||
            d->constants_length < 0 || d->bytecode_length <= 0 ||
            d->environments_length < 0 || d->environments_length > 256 ||
            d->defs_length < 0 || d->symbolmap_length < 0 ||
            d->named_args_count < 0 ||
            (int64_t)d->arity + !!(d->flags & BENDER_FUNCDEF_FLAG_VARARG) > d->slotcount)
        return 0;
    if (!d->bytecode || (d->constants_length && !d->constants) ||
            (d->defs_length && !d->defs) ||
            (d->environments_length && !d->environments) ||
            (d->symbolmap_length && !d->symbolmap)) return 0;
    if (((d->flags & BENDER_FUNCDEF_FLAG_HASSOURCEMAP) && !d->sourcemap) ||
            ((d->flags & BENDER_FUNCDEF_FLAG_HASSYMBOLMAP) && !d->symbolmap) ||
            ((d->flags & BENDER_FUNCDEF_FLAG_HASNAME) && !d->name) ||
            ((d->flags & BENDER_FUNCDEF_FLAG_HASSOURCE) && !d->source) ||
            ((d->flags & BENDER_FUNCDEF_FLAG_HASCLOBITSET) && !d->closure_bitset)) return 0;
    return 1;
}

static const char *inventory_kind(int32_t op) {
    switch (op) {
        case JOP_MAKE_ARRAY: return "array";
        case JOP_MAKE_BUFFER: return "buffer";
        case JOP_MAKE_STRING: return "string";
        case JOP_MAKE_STRUCT: return "struct";
        case JOP_MAKE_TABLE: return "table";
        case JOP_MAKE_TUPLE: return "tuple";
        case JOP_MAKE_BRACKET_TUPLE: return "bracket-tuple";
        case JOP_MAKE_SCRATCH_TUPLE: return "scratch-tuple";
        default: return NULL;
    }
}

/* Sorted internal identities, never Bender hashing/comparison or serialized
 * addresses. <=13 comparisons/lookup; <=8386560 pair moves over all inserts.
 * Address-dependent CPU work never changes deterministic semantic budgets. */
static int32_t inventory_identity(Inventory *s, const BenderFuncDef *d) {
    int32_t low = 0, high = s->defs;
    while (low < high) {
        int32_t mid = low + (high - low) / 2;
        if ((uintptr_t)s->ws->keys[mid] < (uintptr_t)d) low = mid + 1;
        else high = mid;
    }
    return low;
}

static void inventory_insert(Inventory *s, int32_t at, const BenderFuncDef *d, int32_t id) {
    size_t count = (size_t)(s->defs - at);
    memmove(s->ws->keys + at + 1, s->ws->keys + at, count * sizeof(*s->ws->keys));
    memmove(s->ws->ids + at + 1, s->ws->ids + at, count * sizeof(*s->ws->ids));
    s->ws->keys[at] = d;
    s->ws->ids[at] = id;
    s->defs++;
}

static int inventory_names(Inventory *s, const BenderFuncDef *d) {
    int32_t n = d->name ? bender_string_length(d->name) : 0;
    int32_t p = d->source ? bender_string_length(d->source) : 0;
    if (n < 0 || p < 0 || n > INV_NAME || p > INV_NAME || n + p > INV_NAMES - s->names) {
        s->budget = 1;
        return 0;
    }
    s->names += n + p;
    return 1;
}

static int inventory_site(Inventory *s, BenderArray *sites, const BenderFuncDef *d, int32_t pc) {
    uint32_t word = d->bytecode[pc];
    int32_t op = word & 127;
    const char *kind = inventory_kind(op);
    if (!kind) return 1;
    if (!inventory_entry(s) || !inventory_room(s, sites)) return 0;
    BenderTable *site = inventory_table(s, 32);
    if (!site) return 0;
    inventory_int(site, "pc", pc);
    inventory_put(site, "raw-word", bender_wrap_number((double)word));
    inventory_int(site, "opcode", op);
    inventory_bool(site, "debug-marked", word & 128);
    inventory_int(site, "dst", op == JOP_MAKE_SCRATCH_TUPLE ? (word >> 8) & 255 : word >> 8);
    if (op == JOP_MAKE_SCRATCH_TUPLE) inventory_int(site, "scratch-dst", word >> 16);
    if (d->sourcemap) {
        inventory_int(site, "line", d->sourcemap[pc].line);
        inventory_int(site, "column", d->sourcemap[pc].column);
    }
    inventory_kw(site, "kind", kind);
    const char *category = op == JOP_MAKE_SCRATCH_TUPLE ? "preexisting-scratch" :
        (op == JOP_MAKE_BUFFER || op == JOP_MAKE_STRING || op == JOP_MAKE_TABLE) ? "unsupported" : "constructor";
    inventory_kw(site, "category", category);
    inventory_kw(site, "verdict", "unknown");
    inventory_kw(site, "reason", "not-analyzed");
    inventory_bool(site, "reuse-eligible", 0);
    /* Tables represent absent/nil identically; no weight is computed. */
    inventory_kw(site, "storage", "unchanged");
    bender_array_push(sites, bender_wrap_table(site));
    s->sites++;
    s->entries++;
#ifdef BENDER_INVENTORY_TEST_GC
    if (bender_inventory_test_gc) bender_collect();
#endif
    return 1;
}

/* Admit and inventory one unique unit before descending. Never size by slots,
 * arity, child count, constant count or bitset quotient. */
static int inventory_unit(Inventory *s, const BenderFuncDef *d, int32_t depth, int valid) {
    if (!inventory_entry(s) || !inventory_room(s, s->functions)) return 0;
    BenderTable *unit = inventory_table(s, 64);
    BenderTable *capture = inventory_table(s, 32);
    BenderTable *params = inventory_table(s, 16);
    BenderArray *sites = inventory_array(s, 0);
    BenderArray *path = inventory_array(s, depth);
    if (!unit || !capture || !params || !sites || !path) return 0;
    if (!inventory_work(s, depth + 1)) return 0;
    for (int32_t i = 1; i <= depth; i++) bender_array_push(path, bender_wrap_integer(s->ws->stack[i].index));
    inventory_int(unit, "id", s->ws->stack[depth].id);
    inventory_put(unit, "path", bender_wrap_array(path));
    inventory_put(unit, "sites", bender_wrap_array(sites));
    inventory_put(unit, "capture", bender_wrap_table(capture));
    inventory_put(unit, "params", bender_wrap_table(params));
    bender_array_push(s->functions, bender_wrap_table(unit));
    s->entries++;
    inventory_bool(unit, "inventory-complete", 0);
    inventory_kw(unit, "validation", "invalid-metadata");
    inventory_kw(capture, "immutability", "unknown");
    inventory_kw(capture, "shape", "structural-only");
    inventory_kw(params, "retention", "unknown");
    inventory_kw(params, "reason", "not-analyzed");
    if (!d || !valid) { s->invalid = 1; return 1; }
    inventory_int(unit, "arity", d->arity);
    inventory_int(unit, "min-arity", d->min_arity);
    inventory_int(unit, "max-arity", d->max_arity);
    inventory_int(unit, "slots", d->slotcount);
    inventory_int(unit, "wordcount", d->bytecode_length);
    inventory_int(unit, "flags", d->flags);
    inventory_int(params, "arity", d->arity);
    inventory_int(params, "min-arity", d->min_arity);
    inventory_int(params, "max-arity", d->max_arity);
    inventory_kw(params, "retention", "unknown");
    inventory_kw(params, "reason", "not-analyzed");
    inventory_kw(capture, "immutability", "unknown");
    inventory_kw(capture, "shape", "structural-only");
    inventory_bool(capture, "needs-env", d->flags & BENDER_FUNCDEF_FLAG_NEEDSENV);
    inventory_int(capture, "outer-env-count", d->environments_length);
    inventory_kw(unit, "validation", "not-checked");
    if (!inventory_names(s, d)) return 0;
    if (d->name) inventory_put(unit, "name", bender_wrap_string(d->name));
    if (d->source) inventory_put(unit, "source", bender_wrap_string(d->source));
    /* Bound every verifier loop before calling the read-only, partial verifier.
     * constants/defs/envs are only indexed against scalar lengths by verifier. */
    if (d->bytecode_length > INV_WORDS - s->words ||
            d->symbolmap_length > INV_MAPS - s->maps) { s->budget = 1; return 0; }
    if (!inventory_work(s, 2 * d->bytecode_length + d->symbolmap_length)) return 0;
    s->words += d->bytecode_length;
    s->maps += d->symbolmap_length;
    int code = bender_verify((BenderFuncDef *)d);
    inventory_int(unit, "verifier-code", code);
    uint32_t terminal = d->bytecode[d->bytecode_length - 1];
    int32_t lastop = terminal & 127;
    int debug_terminal = code == 9 && (terminal & 128) &&
        (lastop == JOP_RETURN || lastop == JOP_RETURN_NIL || lastop == JOP_JUMP ||
         lastop == JOP_ERROR || lastop == JOP_TAILCALL);
    inventory_kw(unit, "validation", !code ? "accepted" : debug_terminal ? "debug-marked-rejected" : "verifier-rejected");
    if (code && !debug_terminal) { s->invalid = 1; return 1; }
    /* Code9 precedes verifier's symbolmap validation, so a debug rejection is
     * never promoted to accepted or a graph validity certificate. */
    if (code) s->invalid = 1;
    int32_t closures = 0, writes = 0;
    for (int32_t pc = 0; pc < d->bytecode_length; pc++) {
        int32_t op = d->bytecode[pc] & 127;
        closures += op == JOP_CLOSURE;
        writes += op == JOP_SET_UPVALUE;
        if (!inventory_site(s, sites, d, pc)) return 0;
    }
    inventory_int(capture, "closure-op-count", closures);
    inventory_int(capture, "write-upvalue-count", writes);
    inventory_bool(unit, "inventory-complete", 1);
    return 1;
}

static void inventory_limits(BenderTable *t) {
    inventory_int(t, "accounted-bytes", (int32_t)INV_BYTES);
    inventory_int(t, "scanned-words", INV_WORDS);
    inventory_int(t, "reported-entries", INV_ENTRIES);
    inventory_int(t, "unique-funcdefs", INV_DEFS);
    inventory_int(t, "def-edges", INV_EDGES);
    inventory_int(t, "depth", INV_DEPTH);
    inventory_int(t, "symbolmap-entries", INV_MAPS);
    inventory_int(t, "name-bytes", INV_NAME);
    inventory_int(t, "diagnostic-string-bytes", INV_NAMES);
    inventory_int(t, "options-buckets", 64);
    inventory_int(t, "work-units", INV_WORK);
}

/* Emit one child occurrence, then enter a new unique unit if present.
 * All IDs are canonical IDs; sorted registry positions never escape lookup. */
static int32_t inventory_child(Inventory *s, int32_t depth) {
    InventoryFrame *frame = s->ws->stack + depth;
    if (s->edges == INV_EDGES || !inventory_work(s, 1)) { s->budget = 1; return depth; }
    int32_t index = frame->next++;
    const BenderFuncDef *child = frame->def->defs[index];
    int valid = inventory_preflight(child); /* even shared occurrences */
    int32_t bucket = child ? inventory_identity(s, child) : -1;
    int shared = bucket >= 0 && bucket < s->defs && s->ws->keys[bucket] == child;
    if (!shared && child && (s->defs == INV_DEFS || depth == INV_DEPTH)) {
        s->budget = 1;
        return depth;
    }
    if (!inventory_entry(s) || !inventory_room(s, s->references)) return depth;
    BenderTable *edge = inventory_table(s, 16);
    if (!edge) return depth;
    inventory_int(edge, "from", frame->id);
    inventory_int(edge, "index", index);
    inventory_kw(edge, "reference", "invalid");
    int32_t id = shared ? s->ws->ids[bucket] : s->defs;
    if (shared) {
        inventory_int(edge, "to", id);
        inventory_kw(edge, "reference", s->ws->active[id] ? "cycle" : "shared");
    } else if (child) {
        inventory_kw(edge, "reference", "unreported");
    }
    bender_array_push(s->references, bender_wrap_table(edge));
    s->edges++;
    s->entries++;
    if (!valid) s->invalid = 1;
    if (!child || shared) return depth;
    depth++;
    s->ws->stack[depth] = (InventoryFrame){child, id, 0, index};
    inventory_unit(s, child, depth, valid);
    /* A unit may fail entry/byte/work admission before publishing a summary.
     * Keep an explicit unreported edge, never a dangling canonical target. */
    if (s->functions->count == id) return depth - 1;
    inventory_insert(s, bucket, child, id);
    s->ws->active[id] = 1;
    inventory_int(edge, "to", id);
    inventory_kw(edge, "reference", "first");
#ifdef BENDER_INVENTORY_TEST_GC
    /* Only valid graph fixtures enable this matching-amalgamation hook. */
    if (bender_inventory_test_gc) bender_collect();
#endif
    return depth;
}

static void inventory_walk(Inventory *s, const BenderFuncDef *first, int recurse) {
    if (!first) { s->invalid = 1; return; }
    inventory_insert(s, 0, first, 0);
    s->ws->stack[0].def = first;
    s->ws->active[0] = 1;
    int32_t depth = 0;
    inventory_unit(s, first, 0, inventory_preflight(first));
    while (!s->budget && depth >= 0) {
        InventoryFrame *frame = s->ws->stack + depth;
        if (!inventory_work(s, 1)) break;
        if (!recurse || !inventory_preflight(frame->def) || frame->next == frame->def->defs_length) {
            s->ws->active[frame->id] = 0;
            depth--;
        } else {
            depth = inventory_child(s, depth);
        }
    }
}

/* Internal private diagnostic entry, not public C ABI. GC cannot run inside
 * primitive allocation helpers; shadow roots protect explicit safe test GCs.
 * No callbacks, optimizer, native validation/attachment or user hashing. */
Bender bender_bytecode_inventory(BenderFunction *function, int recurse) {
    Inventory s;
    memset(&s, 0, sizeof(s));
    s.bytes = INV_RESERVE + sizeof(Inventory);
    size_t mark = bender_gcshadow_mark();
    bender_gcshadow_push(bender_wrap_function(function));
    /* Fixed terminal reserve covers all these maps/arrays and literal keys;
     * no terminal allocation is required after a budget failure. */
    BenderTable *root = bender_table(31);
    bender_gcshadow_push(bender_wrap_table(root));
    BenderTable *totals = bender_table(31);
    BenderTable *limits = bender_table(31);
    s.functions = bender_array(0);
    s.references = bender_array(0);
    inventory_put(root, "functions", bender_wrap_array(s.functions));
    inventory_put(root, "edges", bender_wrap_array(s.references));
    inventory_put(root, "totals", bender_wrap_table(totals));
    inventory_put(root, "limits", bender_wrap_table(limits));
    inventory_limits(limits);
    inventory_int(root, "version", 1);
    inventory_kw(root, "mode", "report-only");
    inventory_kw(root, "analysis-level", "inventory");
    inventory_kw(root, "escape-analysis", "not-performed");
    inventory_bool(root, "recurse", recurse);
    inventory_kw(root, "validation-scope", "partial-structural-checks");
    inventory_kw(root, "word-count-scope", "admitted-word-ranges");
    if (inventory_charge(&s, 1, sizeof(InventoryWorkspace))) {
        s.ws = bender_malloc(sizeof(InventoryWorkspace));
        if (!s.ws) { BENDER_OUT_OF_MEMORY; }
        memset(s.ws, 0, sizeof(InventoryWorkspace));
        inventory_walk(&s, function->def, recurse);
        bender_free(s.ws);
    }
    inventory_bool(root, "complete", !s.budget && !s.invalid);
    inventory_kw(root, "status", s.budget ? "partial" : s.invalid ? "invalid" : "ok");
    inventory_kw(root, "reason", s.budget ? "budget-exceeded" : s.invalid ? "validation-failed" : "none");
    inventory_bool(totals, "complete", !s.budget && !s.invalid);
    inventory_bool(totals, "counts-observed", 1);
    inventory_int(totals, "functions", s.functions->count);
    inventory_int(totals, "sites", s.sites);
    inventory_int(totals, "edges", s.edges);
    inventory_int(totals, "scanned-words", s.words);
    inventory_int(totals, "symbolmap-entries", s.maps);
    inventory_int(totals, "accounted-bytes", (int32_t)s.bytes);
    inventory_int(totals, "reported-entries", s.entries);
    inventory_int(totals, "work-units", s.work);
    bender_gcshadow_pop_to(mark);
    return bender_wrap_table(root);
}

/* Allocate an empty funcdef. This function may have added functionality
 * as commonalities between asm and compile arise. */
BenderFuncDef *bender_funcdef_alloc(void) {
    BenderFuncDef *def = bender_gcalloc(BENDER_MEMORY_FUNCDEF, sizeof(BenderFuncDef));
#ifdef BENDER_TTFX_SITE_PROFILE
    extern uint64_t bender_site_profile_new_id(void);
    def->site_profile_id = bender_site_profile_new_id();
#endif
    def->environments = NULL;
    def->constants = NULL;
    def->bytecode = NULL;
    def->native_code = NULL;
    def->native_attach_gen = 0;
    def->native_verified = NULL;
    def->native_verified_epoch = 0;
    def->native_inline_epoch = 0;
    def->closure_bitset = NULL;
    def->flags = 0;
    def->slotcount = 0;
    def->symbolmap = NULL;
    def->arity = 0;
    def->min_arity = 0;
    def->max_arity = INT32_MAX;
    def->source = NULL;
    def->sourcemap = NULL;
    def->name = NULL;
    def->defs = NULL;
    def->defs_length = 0;
    def->constants_length = 0;
    def->bytecode_length = 0;
    def->environments_length = 0;
    def->symbolmap_length = 0;
    def->named_args_count = 0;
    return def;
}

/* Validate on entry, never on generated inner-loop label transitions. Native
 * code cannot call, allocate, or expose control to code that can mutate a def.
 * Stage 2 admits explicit VM-boundary opcodes (calls, pushes, collection
 * access/mutation, allocation, division): the generated code exits to the
 * VM at the boundary's original unexecuted PC, so boundaries are never
 * executed natively but their words are still compared exactly. Opaque
 * constant entries only assert that a pool index exists; the live value is
 * loaded at execution time and never assumed.
 *
 * Split into the exact structural compare (scalars, every word, primitive
 * constant bits, opcode allowlist) and the bytecode well-formedness gate
 * (bender_verify). The structural compare is what the exact-match contract
 * is about and runs at every native entry epoch; bender_verify is
 * deterministic over those same compared fields and the checked environment
 * bounds — only debug symbolmap data falls outside them and no supported path mutates it after
 * creation — so the VM amortizes it to the first validation of a
 * (definition, descriptor) pair. bender_native_matches (both parts) stays
 * the full authority for registration, attachment and direct calls. */
static int native_structure_matches(BenderFuncDef *d, const BenderNativeCode *n) {
    if (!n || !n->execute || !n->words || n->length <= 0 ||
            n->slotcount < 0 || n->arity < 0 || n->min_arity < 0 ||
            n->max_arity < n->min_arity || n->constants_length < 0 ||
            d->bytecode_length != n->length || d->slotcount != n->slotcount ||
            d->arity != n->arity || d->min_arity != n->min_arity ||
            d->max_arity != n->max_arity || d->flags != n->flags ||
            d->constants_length != n->constants_length ||
            d->environments_length < 0 || d->environments_length > 256 ||
            d->defs_length || d->named_args_count ||
            (d->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NEEDSENV |
                         BENDER_FUNCDEF_FLAG_STRUCTARG | BENDER_FUNCDEF_FLAG_NAMEDARGS))) return 0;
    if (!n->region_mask || n->region_mask_words != (n->length + 63) / 64) return 0;
    if (memcmp(d->bytecode, n->words, (size_t)n->length * sizeof(uint32_t))) return 0;
    for (int32_t i = 0; i < n->constants_length; i++) {
        if (!n->constants) return 0;
        const BenderNativeConstant *c = n->constants + i;
        if (c->type == (BenderType)BENDER_NATIVE_OPAQUE) continue; /* live pool load; no identity assumed */
        Bender x = d->constants[i];
        if (!bender_checktype(x, c->type)) return 0;
        switch (c->type) {
            case BENDER_NUMBER: {
                double v = bender_unwrap_number(x);
                if (memcmp(&v, &c->number, sizeof(double))) return 0;
                break;
            }
            case BENDER_BOOLEAN:
                if (bender_unwrap_boolean(x) != (c->number != 0)) return 0;
                break;
            case BENDER_NIL: break;
            default: return 0;
        }
    }
    for (int32_t i = 0; i < n->length; i++) {
        switch (n->words[i] & 0xFF) {
            case JOP_NOOP: case JOP_RETURN: case JOP_RETURN_NIL:
            case JOP_LOAD_NIL: case JOP_LOAD_TRUE: case JOP_LOAD_FALSE:
                break;
            case JOP_LOAD_UPVALUE:
                /* Environment count is instance-independent but not stored in
                 * the descriptor. Recheck its verifier obligation each epoch;
                 * captured slot C remains a per-instance execution guard. */
                if ((int32_t)((n->words[i] >> 16) & 0xFF) >= d->environments_length) return 0;
                break;
            case JOP_LOAD_INTEGER: case JOP_LOAD_CONSTANT:
            case JOP_MOVE_NEAR: case JOP_MOVE_FAR:
            case JOP_ADD: case JOP_ADD_IMMEDIATE:
            case JOP_SUBTRACT: case JOP_SUBTRACT_IMMEDIATE:
            case JOP_MULTIPLY: case JOP_MULTIPLY_IMMEDIATE:
            case JOP_LESS_THAN: case JOP_LESS_THAN_IMMEDIATE:
            case JOP_GREATER_THAN: case JOP_GREATER_THAN_IMMEDIATE:
            case JOP_LESS_THAN_EQUAL: case JOP_GREATER_THAN_EQUAL:
            case JOP_EQUALS: case JOP_EQUALS_IMMEDIATE:
            case JOP_NOT_EQUALS: case JOP_NOT_EQUALS_IMMEDIATE:
            case JOP_JUMP: case JOP_JUMP_IF: case JOP_JUMP_IF_NOT:
            case JOP_JUMP_IF_NIL: case JOP_JUMP_IF_NOT_NIL:
            /* Stage 2: exact words for guarded native ops and VM boundaries. */
            case JOP_CALL: case JOP_TAILCALL:
            case JOP_PUSH: case JOP_PUSH_2: case JOP_PUSH_3:
            case JOP_GET: case JOP_IN: case JOP_IN_IMMEDIATE: case JOP_GET_INDEX:
            case JOP_LENGTH: case JOP_NEXT:
            case JOP_PUT: case JOP_PUT_INDEX:
            case JOP_MAKE_ARRAY: case JOP_MAKE_BUFFER:
            case JOP_MAKE_TUPLE: case JOP_MAKE_SCRATCH_TUPLE:
            case JOP_MAKE_STRING: case JOP_MAKE_STRUCT:
            case JOP_MAKE_TABLE: case JOP_MAKE_BRACKET_TUPLE:
            case JOP_BAND: case JOP_BOR: case JOP_BXOR: case JOP_BNOT:
            /* Signed shifts remain emitter-only: VM C semantics are undefined
             * outside the defined signed-shift domain; do not attach them. */
            case JOP_DIVIDE: case JOP_DIVIDE_IMMEDIATE: case JOP_DIVIDE_FLOOR:
            case JOP_MODULO: case JOP_REMAINDER: break;
            default: return 0; /* Includes every breakpoint bit. */
        }
    }
    return 1;
}

int bender_native_matches(BenderFuncDef *d, const BenderNativeCode *n) {
    return native_structure_matches(d, n) && bender_verify(d) == 0;
}

/* VM region re-entry validation for a definition with a descriptor set:
 * run the exact structural compare, amortizing bender_verify to the first
 * validation of this (definition, descriptor) pair (deterministic over
 * the structurally compared fields). Updates the definition's validation
 * cache on success; a failure leaves the cache untouched so the next
 * region entry re-runs the compare. */
int bender_native_revalidate(BenderFuncDef *d) {
    const BenderNativeCode *n = d->native_code;
    if (d->native_verified == n && d->native_verified_epoch == bender_vm.native_epoch)
        return 1;
    /* A failed proof also drops the inline identity cache
     * (native_inline_epoch, code-mutation epoch): otherwise a definition
     * edited in a way only this full compare notices could keep inline
     * bodies running while region entry already refuses it. */
    if (!native_structure_matches(d, n)) { d->native_inline_epoch = 0; return 0; }
    if (d->native_verified != n && bender_verify(d) != 0) { d->native_inline_epoch = 0; return 0; }
    d->native_verified = n;
    d->native_verified_epoch = bender_vm.native_epoch;
    return 1;
}

/* Boot predicates are Bender functions with tiny, side-effect-free bodies.
 * Executors recognize the exact core function definitions and compute their
 * results inline. Identity, not the binding name, is the guard: a module
 * that shadows nil?/empty?/... has a different BenderFuncDef and therefore
 * falls back to the VM. native_init runs before boot.ben defines these
 * functions, so registration is retried lazily from the first predicate
 * call, by which point bender_vm.core_env is fully populated. */
typedef enum {
    BENDER_NATIVE_PRED_NIL,
    BENDER_NATIVE_PRED_EMPTY,
    BENDER_NATIVE_PRED_SYMBOL,
    BENDER_NATIVE_PRED_KEYWORD,
    BENDER_NATIVE_PRED_STRING,
    BENDER_NATIVE_PRED_NUMBER,
    BENDER_NATIVE_PRED_BOOLEAN,
    BENDER_NATIVE_PRED_FUNCTION,
    BENDER_NATIVE_PRED_CFUNCTION,
    BENDER_NATIVE_PRED_TABLE,
    BENDER_NATIVE_PRED_STRUCT,
    BENDER_NATIVE_PRED_ARRAY,
    BENDER_NATIVE_PRED_TUPLE,
    BENDER_NATIVE_PRED_BUFFER,
    BENDER_NATIVE_PRED_FIBER,
    BENDER_NATIVE_PRED_TRUTHY,
    BENDER_NATIVE_PRED_TRUE,
    BENDER_NATIVE_PRED_FALSE,
    BENDER_NATIVE_PRED_COUNT
} BenderNativePredicate;

static const char *const bender_native_pred_names[BENDER_NATIVE_PRED_COUNT] = {
    "nil?", "empty?", "symbol?", "keyword?", "string?", "number?",
    "boolean?", "function?", "cfunction?", "table?", "struct?", "array?",
    "tuple?", "buffer?", "fiber?", "truthy?", "true?", "false?"
};
static BenderFuncDef *bender_native_pred_defs[BENDER_NATIVE_PRED_COUNT];
static Bender bender_native_pred_keys[BENDER_NATIVE_PRED_COUNT];
static int bender_native_pred_keys_ready;
static int bender_native_preds_ready;

BENDER_API void bender_native_register_predicates(BenderTable *env) {
    int32_t i;
    int found = 0;
    if (!bender_native_pred_keys_ready) {
        for (i = 0; i < BENDER_NATIVE_PRED_COUNT; i++) {
            Bender key = bender_csymbolv(bender_native_pred_names[i]);
            bender_gcroot(key);
            bender_native_pred_keys[i] = key;
        }
        bender_native_pred_keys_ready = 1;
    }
    if (!env) return;
    for (i = 0; i < BENDER_NATIVE_PRED_COUNT; i++) {
        Bender v = bender_wrap_nil();
        BenderBindingType bt = bender_resolve(env,
            bender_unwrap_symbol(bender_native_pred_keys[i]), &v);
        bender_native_pred_defs[i] =
            (bt != BENDER_BINDING_NONE && bender_checktype(v, BENDER_FUNCTION))
                ? bender_unwrap_function(v)->def : NULL;
        if (bender_native_pred_defs[i]) found++;
    }
    /* native_init sees the pre-boot core env (no Bender-defined predicates).
     * Keep the defs unresolved so the first executor call retries against
     * the fully populated core env. Once any predicate is found, missing
     * ones are permanently left to the VM. */
    if (found > 0) bender_native_preds_ready = 1;
}

static void bender_native_predicates_lazy(void) {
    if (bender_native_preds_ready) return;
    if (bender_vm.core_env) bender_native_register_predicates(bender_vm.core_env);
}

static int bender_native_empty_p(Bender x, Bender *out) {
    switch (bender_type(x)) {
        case BENDER_ARRAY:
            *out = bender_wrap_boolean(bender_unwrap_array(x)->count == 0);
            return 1;
        case BENDER_TUPLE:
            *out = bender_wrap_boolean(bender_tuple_length(bender_unwrap_tuple(x)) == 0);
            return 1;
        case BENDER_TABLE:
            *out = bender_wrap_boolean(bender_unwrap_table(x)->count == 0);
            return 1;
        case BENDER_STRUCT:
            *out = bender_wrap_boolean(bender_struct_length(bender_unwrap_struct(x)) == 0);
            return 1;
        case BENDER_STRING:
            *out = bender_wrap_boolean(bender_string_length(bender_unwrap_string(x)) == 0);
            return 1;
        case BENDER_SYMBOL:
            *out = bender_wrap_boolean(bender_string_length(bender_unwrap_symbol(x)) == 0);
            return 1;
        case BENDER_KEYWORD:
            *out = bender_wrap_boolean(bender_string_length(bender_unwrap_keyword(x)) == 0);
            return 1;
        case BENDER_BUFFER:
            *out = bender_wrap_boolean(bender_unwrap_buffer(x)->count == 0);
            return 1;
        default:
            return 0;
    }
}

BENDER_API int bender_native_core_predicate(Bender callee, int32_t argc,
        const Bender *argv, Bender *out) {
    int32_t i;
    BenderFuncDef *d;
    Bender x;
    if (argc != 1 || !bender_checktype(callee, BENDER_FUNCTION)) return 0;
    if (!bender_native_preds_ready) bender_native_predicates_lazy();
    d = bender_unwrap_function(callee)->def;
    x = argv[0];
    for (i = 0; i < BENDER_NATIVE_PRED_COUNT; i++) {
        if (d != bender_native_pred_defs[i]) continue;
        switch (i) {
            case BENDER_NATIVE_PRED_NIL:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_NIL));
                return 1;
            case BENDER_NATIVE_PRED_EMPTY:
                return bender_native_empty_p(x, out);
            case BENDER_NATIVE_PRED_SYMBOL:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_SYMBOL));
                return 1;
            case BENDER_NATIVE_PRED_KEYWORD:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_KEYWORD));
                return 1;
            case BENDER_NATIVE_PRED_STRING:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_STRING));
                return 1;
            case BENDER_NATIVE_PRED_NUMBER:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_NUMBER));
                return 1;
            case BENDER_NATIVE_PRED_BOOLEAN:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_BOOLEAN));
                return 1;
            case BENDER_NATIVE_PRED_FUNCTION:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_FUNCTION));
                return 1;
            case BENDER_NATIVE_PRED_CFUNCTION:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_CFUNCTION));
                return 1;
            case BENDER_NATIVE_PRED_TABLE:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_TABLE));
                return 1;
            case BENDER_NATIVE_PRED_STRUCT:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_STRUCT));
                return 1;
            case BENDER_NATIVE_PRED_ARRAY:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_ARRAY));
                return 1;
            case BENDER_NATIVE_PRED_TUPLE:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_TUPLE));
                return 1;
            case BENDER_NATIVE_PRED_BUFFER:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_BUFFER));
                return 1;
            case BENDER_NATIVE_PRED_FIBER:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_FIBER));
                return 1;
            case BENDER_NATIVE_PRED_TRUTHY:
                *out = bender_wrap_boolean(bender_truthy(x));
                return 1;
            case BENDER_NATIVE_PRED_TRUE:
                *out = bender_wrap_boolean(
                    bender_checktype(x, BENDER_BOOLEAN) && bender_unwrap_boolean(x));
                return 1;
            case BENDER_NATIVE_PRED_FALSE:
                *out = bender_wrap_boolean(
                    bender_checktype(x, BENDER_BOOLEAN) && !bender_unwrap_boolean(x));
                return 1;
            default:
                return 0;
        }
    }
    return 0;
}

int bender_native_register(BenderFunction *f, const BenderNativeCode *n) {
    f->def->native_code = NULL;
#ifdef BENDER_NATIVE_EXECUTORS
    if (bender_native_matches(f->def, n)) {
        f->def->native_code = n;
        bender_vm.native_possible = 1;
        /* Validation just ran; seed the re-entry cache at this epoch. */
        f->def->native_verified = n;
        f->def->native_verified_epoch = bender_vm.native_epoch;
        return 1;
    }
#else
    (void)n;
#endif
    return 0;
}

/* ---- Stage 2: descriptor registry and lazy structural attachment ----
 * Linked descriptors are published once at module init. Definitions
 * encountered by the VM (imported image constants, unmarshaled closures,
 * later evaluation) attach lazily: the first dispatch after publication
 * tries the unique structurally-matching descriptor once per generation.
 * The registry is indexed by a cheap exact key (scalar shape fields plus
 * a rolling hash over every bytecode word, computed once at publish), so
 * an attach attempt hashes the definition once and runs the full
 * bender_native_matches exact compare only on a key hit — definitions
 * with no key hit do zero verify work. Names and keys never decide
 * attachment; bender_native_matches does. */

/* AI-authored: real programs emit hundreds of descriptors once private module
 * functions are registered (ttfx: 902). The old cap of 256 silently dropped
 * every descriptor past it, so those definitions could never attach. The
 * tables are static and small (~20 bytes per slot). */
#define BENDER_NATIVE_REGISTRY_MAX 4096
#define BENDER_NATIVE_REGISTRY_BUCKETS 4096u /* power of two */

#ifdef BENDER_NATIVE_EXECUTORS
static const BenderNativeCode *native_registry[BENDER_NATIVE_REGISTRY_MAX];
static uint64_t native_registry_keys[BENDER_NATIVE_REGISTRY_MAX];
static int32_t native_registry_buckets[BENDER_NATIVE_REGISTRY_BUCKETS]; /* head idx+1, 0 empty */
static int32_t native_registry_chain[BENDER_NATIVE_REGISTRY_MAX]; /* next idx, -1 end */
static int32_t native_registry_len;
static uint64_t native_registry_overflows; /* adds refused: registry full */
static uint32_t native_registry_gen;

/* Rolling FNV-1a over the exact scalar shape and every bytecode word.
 * Equal keys are necessary for an exact structural match, never
 * sufficient: the full bender_native_matches word compare still decides
 * (a 64-bit key collision only costs one wasted exact compare). Constant
 * entries are deliberately not hashed. Opaque descriptor entries assume
 * nothing about the live pool value, so hashing the def's actual constant
 * bits could diverge from an exactly-matching opaque descriptor — and
 * could mask the primitive/opaque ambiguity the attach search must still
 * detect. Constants are cheap to compare exactly after a key hit. */
static uint64_t native_shape_key(int32_t length, int32_t slotcount, int32_t arity,
                                 int32_t min_arity, int32_t max_arity, int32_t flags,
                                 int32_t constants_length, const uint32_t *words) {
    uint64_t h = 0xcbf29ce484222325ull;
#define NATIVE_KEY_MIX(x) do { h ^= (uint64_t)(x); h *= 0x100000001b3ull; } while (0)
    NATIVE_KEY_MIX(length);
    NATIVE_KEY_MIX(slotcount);
    NATIVE_KEY_MIX(arity);
    NATIVE_KEY_MIX(min_arity);
    NATIVE_KEY_MIX(max_arity);
    NATIVE_KEY_MIX(flags);
    NATIVE_KEY_MIX(constants_length);
    for (int32_t i = 0; i < length; i++) NATIVE_KEY_MIX(words[i]);
#undef NATIVE_KEY_MIX
    return h;
}

static uint64_t native_def_key(const BenderFuncDef *d) {
    return native_shape_key(d->bytecode_length, d->slotcount, d->arity,
                            d->min_arity, d->max_arity, d->flags,
                            d->constants_length, d->bytecode);
}

/* Cheap prefilter before whole-definition validation. */
static int native_shape_prefilter(const BenderFuncDef *d, const BenderNativeCode *n) {
    return d->bytecode_length == n->length && d->slotcount == n->slotcount &&
           d->arity == n->arity && d->min_arity == n->min_arity &&
           d->max_arity == n->max_arity && d->flags == n->flags &&
           d->constants_length == n->constants_length;
}
#endif

int bender_native_region_allowed(const BenderNativeCode *n, uint32_t pc) {
    return n && n->region_mask && pc < (uint32_t)n->length &&
           (n->region_mask[pc >> 6] & (1ull << (pc & 63)));
}

void bender_native_registry_add(const BenderNativeCode *n) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (!n || !n->execute) return;
    if (native_registry_len < BENDER_NATIVE_REGISTRY_MAX) {
        int32_t idx = native_registry_len++;
        uint64_t key = native_shape_key(n->length, n->slotcount, n->arity,
                                        n->min_arity, n->max_arity, n->flags,
                                        n->constants_length, n->words);
        uint32_t b = (uint32_t)key & (BENDER_NATIVE_REGISTRY_BUCKETS - 1);
        native_registry[idx] = n;
        native_registry_keys[idx] = key;
        native_registry_chain[idx] = native_registry_buckets[b] - 1;
        native_registry_buckets[b] = idx + 1;
    } else {
        static int warned;
        native_registry_overflows++;
        if (!warned) {
            warned = 1;
            fprintf(stderr, "bender: native descriptor registry full (%d); "
                    "further executors cannot attach\n", BENDER_NATIVE_REGISTRY_MAX);
        }
    }
    native_registry_gen++;
    bender_vm.native_possible = 1;
    bender_vm.native_epoch++; /* conservative: publication can enable attachment */
    bender_vm.native_code_epoch++;
#else
    (void)n;
#endif
}

void bender_native_invalidate(void) {
    bender_vm.native_epoch++;
    bender_vm.native_code_epoch++;
}

int bender_native_registry_count(void) {
#ifdef BENDER_NATIVE_EXECUTORS
    return native_registry_len;
#else
    return 0;
#endif
}

uint32_t bender_native_registry_generation(void) {
#ifdef BENDER_NATIVE_EXECUTORS
    return native_registry_gen;
#else
    return 0;
#endif
}

int bender_native_try_attach(BenderFuncDef *d) {
#ifdef BENDER_NATIVE_EXECUTORS
    d->native_attach_gen = native_registry_gen;
    if (d->native_code) return 1; /* explicit registration already won */
    bender_vm.native_attach_attempts++;
    uint64_t key = native_def_key(d);
    uint32_t b = (uint32_t)key & (BENDER_NATIVE_REGISTRY_BUCKETS - 1);
    const BenderNativeCode *unique = NULL;
    int ambiguous = 0, prehits = 0;
    for (int32_t ci = native_registry_buckets[b] - 1; ci >= 0 && !ambiguous;
            ci = native_registry_chain[ci]) {
        if (native_registry_keys[ci] != key) continue; /* bucket slot collision */
        const BenderNativeCode *n = native_registry[ci];
        if (!native_shape_prefilter(d, n)) continue; /* 64-bit key collision guard */
        prehits++;
        if (bender_native_matches(d, n)) {
            if (unique) ambiguous = 1;
            else unique = n;
        }
    }
    (void)prehits; /* only read by BENDER_NATIVE_ATTACH_DEBUG diagnostics */
    if (ambiguous) {
        bender_vm.native_attach_ambiguous++;
        return 0;
    }
    if (!unique) {
        bender_vm.native_attach_nomatch++;
#ifdef BENDER_NATIVE_ATTACH_DEBUG
        fprintf(stderr, "native-attach: no descriptor for def name=%s len=%d slots=%d "
                "arity=%d/%d/%d consts=%d flags=%x envs=%d prehits=%d\n",
                d->name ? (const char *)d->name : "?", d->bytecode_length, d->slotcount,
                d->arity, d->min_arity, d->max_arity, d->constants_length,
                (unsigned)d->flags, d->environments_length, prehits);
#endif
        return 0;
    }
    d->native_code = unique;
    /* Validation just ran; seed the re-entry cache at this epoch. */
    d->native_verified = unique;
    d->native_verified_epoch = bender_vm.native_epoch;
    bender_vm.native_attach_attached++;
#ifdef BENDER_NATIVE_ATTACH_DEBUG
    fprintf(stderr, "native-attach: attached def name=%s len=%d\n",
            d->name ? (const char *)d->name : "?", d->bytecode_length);
#endif
    return 1;
#else
    (void)d;
    return 0;
#endif
}

uint64_t bender_native_stat(int which) {
#ifdef BENDER_NATIVE_EXECUTORS
    switch (which) {
        case BENDER_NATIVE_STAT_ATTACH_ATTEMPTS: return bender_vm.native_attach_attempts;
        case BENDER_NATIVE_STAT_ATTACH_ATTACHED: return bender_vm.native_attach_attached;
        case BENDER_NATIVE_STAT_ATTACH_AMBIGUOUS: return bender_vm.native_attach_ambiguous;
        case BENDER_NATIVE_STAT_ATTACH_NOMATCH: return bender_vm.native_attach_nomatch;
        case BENDER_NATIVE_STAT_VM_EXITS: return bender_vm.native_vm_exits;
        case BENDER_NATIVE_STAT_CONTINUATIONS: return bender_vm.native_continuations;
        case BENDER_NATIVE_STAT_CONTINUATION_REFUSALS: return bender_vm.native_continuation_refusals;
        case BENDER_NATIVE_STAT_NATIVE_RETURNS: return bender_vm.native_returns;
        case BENDER_NATIVE_STAT_INTERP_CALLS: return bender_vm.native_interp_calls;
        case BENDER_NATIVE_STAT_INTERP_DISPATCHES: return bender_vm.native_interp_dispatches;
        case BENDER_NATIVE_STAT_ALLOCATIONS: return bender_vm.work_allocations;
        case BENDER_NATIVE_STAT_ALLOC_BYTES: return bender_vm.work_alloc_bytes;
        case BENDER_NATIVE_STAT_BARRIER_CALLS: return bender_vm.work_barrier_calls;
        case BENDER_NATIVE_STAT_GC_MAJOR: return bender_vm.work_gc_major;
        case BENDER_NATIVE_STAT_GC_MINOR: return bender_vm.work_gc_minor;
        case BENDER_NATIVE_STAT_GC_FIBER_MINOR: return bender_vm.work_gc_fiber_minor;
        case BENDER_NATIVE_STAT_GC_PROCESS_MINOR: return bender_vm.work_gc_process_minor;
        case BENDER_NATIVE_STAT_REGISTRY_OVERFLOWS: return native_registry_overflows;
        default: return 0;
    }
#else
    (void)which;
    return 0;
#endif
}

uint64_t bender_native_exit_stat(int opcode) {
#ifdef BENDER_NATIVE_EXECUTORS
    return (opcode >= 0 && opcode < 256) ? bender_vm.native_exit_opcodes[opcode] : 0;
#else
    (void)opcode;
    return 0;
#endif
}

/* Create a simple closure from a funcdef */
BenderFunction *bender_thunk(BenderFuncDef *def) {
    BenderFunction *func = bender_gcalloc(BENDER_MEMORY_FUNCTION, sizeof(BenderFunction));
    func->def = def;
    bender_assert(def->environments_length == 0, "tried to create thunk that needs upvalues");
    return func;
}

/* AI-authored: link a generated Tier-A kernel wrapper onto an existing
 * definition (tools/callgraph.ben native-linked.jdn, installed by the
 * mkimage prelude). Imported-module call sites bake the function VALUE
 * as a constant, so renaming bindings cannot reach them; this rewrites
 * the definition in place, exactly as bender_ffi_alias_install does, so
 * every holder of `f` -- baked constants, table fields, captures made
 * before the image ran -- reaches the wrapper:
 *
 *   push/push2/push3 0 .. arity-1 ; ldc arity 0 ; tcall arity
 *
 * with BENDER_FUNCDEF_FLAG_FFI_ALIAS so the VM and loop executors call the
 * wrapper directly. Unlike the FFI tier the boxed body is NOT discarded:
 * the definition's contents move (struct copy = ownership transfer of
 * every malloc'd array; d gets fresh arrays, nothing is shared or freed
 * twice) into a fresh funcdef, wrapped as a standalone function and stored
 * as the VM-owned leaf original keyed by `wrapper`
 * (bender_native_leaf_install: travels with the heap in vm_save/load,
 * refused in isolated/strict heaps). The wrapper fetches it with
 * bender_native_leaf_original for every input its guards do not prove.
 * If that storage is refused the rewrite is undone before returning.
 * The rewritten definition keeps its name, source, arity bounds and first
 * source line (arity errors and profile/site identity stay the original's).
 *
 * Refused (returns 0, definition untouched): vararg, struct-arg,
 * named-arg, already-aliased, closures (environments) or nested
 * definitions, arity mismatches, empty bodies, and a wrapper that already
 * owns an original in this VM. The caller must guarantee no frame of `f`
 * is live: the generated installer only runs in the image prelude, before
 * any program code, and is sealed afterwards. */
BENDER_API int bender_native_link_install(BenderFunction *f, BenderCFunction wrapper,
                                        int32_t arity) {
    if (NULL == f || NULL == wrapper) return 0;
    BenderFuncDef *d = f->def;
    if (NULL == d) return 0;
    if (d->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_STRUCTARG |
                    BENDER_FUNCDEF_FLAG_FFI_ALIAS | BENDER_FUNCDEF_FLAG_FFI_ALIAS_DECL))
        return 0;
    if (d->named_args_count != 0) return 0;
    if (arity < 0 || arity > 200) return 0;
    if (d->arity != arity || d->min_arity != arity || d->max_arity != arity) return 0;
    if (d->environments_length != 0 || d->defs_length != 0) return 0;
    if (NULL == d->bytecode || d->bytecode_length <= 0) return 0;
    if (bender_checktype(bender_native_leaf_original(wrapper), BENDER_FUNCTION)) return 0;
    int32_t nops = ((arity + 2) / 3) + 2;
    uint32_t *bc = bender_malloc(sizeof(uint32_t) * (size_t) nops);
    Bender *consts = bender_malloc(sizeof(Bender));
    BenderSourceMapping *sm = NULL;
    if (NULL == bc || NULL == consts) {
        BENDER_OUT_OF_MEMORY;
    }
    if (NULL != d->sourcemap) {
        sm = bender_malloc(sizeof(BenderSourceMapping) * (size_t) nops);
        if (NULL == sm) {
            BENDER_OUT_OF_MEMORY;
        }
        for (int32_t k = 0; k < nops; k++) sm[k] = d->sourcemap[0];
    }
    BenderFuncDef saved = *d;
    BenderFuncDef *o = bender_funcdef_alloc();
    {
        BenderGCObject keep = o->gc;
#ifdef BENDER_TTFX_SITE_PROFILE
        uint64_t keep_id = o->site_profile_id;
#endif
        *o = *d;
        o->gc = keep;
#ifdef BENDER_TTFX_SITE_PROFILE
        o->site_profile_id = keep_id;
#endif
    }
    o->native_code = NULL;
    o->native_attach_gen = 0;
    o->native_verified = NULL;
    o->native_inline_epoch = 0;
    o->native_verified_epoch = 0;
    int32_t w = 0;
    int32_t off = 0;
    while (off < arity) {
        int32_t n = arity - off;
        if (n > 3) n = 3;
        if (n == 3) {
            bc[w++] = (uint32_t) JOP_PUSH_3 | ((uint32_t) off << 8) |
                      ((uint32_t)(off + 1) << 16) | ((uint32_t)(off + 2) << 24);
        } else if (n == 2) {
            bc[w++] = (uint32_t) JOP_PUSH_2 | ((uint32_t) off << 8) | ((uint32_t)(off + 1) << 16);
        } else {
            bc[w++] = (uint32_t) JOP_PUSH | ((uint32_t) off << 8);
        }
        off += n;
    }
    bc[w++] = (uint32_t) JOP_LOAD_CONSTANT | ((uint32_t) arity << 8);
    bc[w++] = (uint32_t) JOP_TAILCALL | ((uint32_t) arity << 8);
    consts[0] = bender_wrap_cfunction(wrapper);
    d->bytecode = bc;
    d->bytecode_length = w;
    d->constants = consts;
    d->constants_length = 1;
    d->sourcemap = sm;
    d->defs = NULL;
    d->defs_length = 0;
    d->environments = NULL;
    d->environments_length = 0;
    d->closure_bitset = NULL;
    d->symbolmap = NULL;
    d->symbolmap_length = 0;
    d->native_code = NULL;
    d->native_verified = NULL;
    d->native_inline_epoch = 0;
    d->native_verified_epoch = 0;
    d->slotcount = arity + 1;
    bender_def_addflags(d);
    /* addflags does not manage the symbol-map bit; marshal reads it. */
    d->flags &= ~BENDER_FUNCDEF_FLAG_HASSYMBOLMAP;
    d->flags |= BENDER_FUNCDEF_FLAG_FFI_ALIAS;
    if (!bender_native_leaf_install(wrapper, bender_wrap_function(bender_thunk(o)))) {
        /* Undo: d gets its own arrays back, o is emptied so its eventual
         * collection frees nothing it no longer owns. */
        BenderGCObject g = d->gc;
#ifdef BENDER_TTFX_SITE_PROFILE
        uint64_t gid = d->site_profile_id;
#endif
        bender_free(bc);
        bender_free(consts);
        bender_free(sm);
        *d = saved;
        d->gc = g;
#ifdef BENDER_TTFX_SITE_PROFILE
        d->site_profile_id = gid;
#endif
        o->bytecode = NULL;
        o->bytecode_length = 0;
        o->constants = NULL;
        o->constants_length = 0;
        o->sourcemap = NULL;
        o->defs = NULL;
        o->defs_length = 0;
        o->environments = NULL;
        o->environments_length = 0;
        o->closure_bitset = NULL;
        o->symbolmap = NULL;
        o->symbolmap_length = 0;
        return 0;
    }
    return 1;
}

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

/* AI-authored module split: local value numbering pass. Moved verbatim from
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
                    /* The original register was overwritten. A later move
                     * can target that register again; only the surviving
                     * copy is a valid source. AI-authored by OpenAI GPT-6.3 Astra. */
                    ret.slot = (uint16_t)i;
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
            /* Exact cancellation rounds to -0 under FE_DOWNWARD. The
             * runtime mode can differ from the compiler's mode.
             * AI-authored by OpenAI GPT-6.3 Astra. */
            if (result == 0) return zero;
            break;
        case JOP_ADD:
        case JOP_ADD_IMMEDIATE:
            result = (int64_t)(b + c);
            if (result == 0 && b != 0) return zero;
            break;
        case JOP_MULTIPLY:
        case JOP_MULTIPLY_IMMEDIATE:
            result = (int64_t)(b * c);
            /* IEEE: a zero product with a negative factor is -0.0, which
             * no integer constant can represent. */
            if (result == 0 && (b < 0 || c < 0)) return zero;
            break;
        case JOP_DIVIDE_FLOOR:
            /* A fractional quotient can set FE_INEXACT even though the
             * rounded result fits LDI. AI-authored by OpenAI GPT-6.3 Astra. */
            if (c <= 0 || b <= 0 || b % c) return zero;
            result = (int64_t)(b / c);
            break;
        case JOP_REMAINDER:
            if (c <= 0) return zero;
            result = (int64_t)(b % c);
            /* fmod keeps the dividend sign: fmod(-4, 2) is -0.0. */
            if (result == 0 && b < 0) return zero;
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
        case JOP_BAND_IMMEDIATE:
            result = (int64_t)(b & c);
            break;
        case JOP_BOR:
        case JOP_BOR_IMMEDIATE:
            result = (int64_t)(b | c);
            break;
        case JOP_BXOR:
        case JOP_BXOR_IMMEDIATE:
            result = (int64_t)(b ^ c);
            break;
        case JOP_SHIFT_LEFT:
        case JOP_SHIFT_LEFT_IMMEDIATE:
            result = bender_shl32(b, c);
            break;
        case JOP_SHIFT_RIGHT:
        case JOP_SHIFT_RIGHT_IMMEDIATE:
            result = bender_shr32(b, c);
            break;
        case JOP_SHIFT_RIGHT_UNSIGNED:
        case JOP_SHIFT_RIGHT_UNSIGNED_IMMEDIATE:
            if (b < 0) return zero; /* Preserve unsigned lhs validation. */
            result = bender_ushr32((uint32_t)b, c);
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

/* Keep unfolded floating-point operations distinct, even with constant
 * operands: calls can change rounding and observe or clear exception flags.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
static int vn_fp_arithmetic(uint32_t opcode) {
    switch (opcode) {
        case JOP_ADD: case JOP_ADD_IMMEDIATE:
        case JOP_SUBTRACT: case JOP_SUBTRACT_IMMEDIATE:
        case JOP_MULTIPLY: case JOP_MULTIPLY_IMMEDIATE:
        case JOP_DIVIDE: case JOP_DIVIDE_IMMEDIATE:
        case JOP_DIVIDE_FLOOR: case JOP_MODULO: case JOP_REMAINDER:
            return 1;
        default:
            return 0;
    }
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
                case JOP_LOAD_CONSTANT:
                case JOP_CLOSURE:
                    ctx.value_numbers[A] = nextv++;
                    continue;

                /* Read D */
                case JOP_ERROR:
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

                /* A = op E w/ side effects or not idempotent */
                case JOP_BNOT:
                case JOP_LENGTH:
                case JOP_IS_LAZY_SEQ:
                case JOP_CALL: {
                    int32_t Ev = ctx.value_numbers[E];
                    E = vn_find_reg(&ctx, Ev, E);
                    code[pc] = recon_ae(opcode, A, E);
                    ctx.value_numbers[A] = nextv++;
                    continue;
                }

                /* AI-authored: an immediate index is constant, but the
                 * receiver can be mutated through an alias, and a read
                 * can invoke user code. Give every read a fresh number
                 * just like GET/IN. C is an unsigned operand, not a slot. */
                case JOP_IN_IMMEDIATE:
                case JOP_GET_INDEX:
                case JOP_CALL_K:
                case JOP_CALL_I: {
                    int32_t Bv = ctx.value_numbers[B];
                    B = vn_find_reg(&ctx, Bv, B);
                    code[pc] = recon_abc(opcode, A, B, C);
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

                /* Constructors and LOAD_SELF write the full D operand.
                 * A low-byte write would leave a stale value in a wide
                 * slot. AI-authored by OpenAI GPT-6.3 Astra. */
                case JOP_LOAD_SELF:
                case JOP_MAKE_ARRAY:
                case JOP_MAKE_BUFFER:
                case JOP_MAKE_STRING:
                case JOP_MAKE_STRUCT:
                case JOP_MAKE_TABLE:
                case JOP_MAKE_TUPLE:
                case JOP_MAKE_BRACKET_TUPLE: {
                    ctx.value_numbers[D] = nextv++;
                    continue;
                }

                case JOP_MAKE_SCRATCH_TUPLE:
                    /* E may be replaced, and both slots then hold the scratch
                     * array. Do not reuse E's incoming value number or change
                     * which slot caches the array. AI-authored by OpenAI GPT-6.2 Sol Fast. */
                    ctx.value_numbers[A] = nextv++;
                    ctx.value_numbers[E] = ctx.value_numbers[A];
                    continue;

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
                    /* Only share a comparison result if repeating it can
                     * neither invoke a hook nor raise an FP exception.
                     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
                    if (vn_fp_arithmetic(opcode) ||
                            ((Bv > -4 || Cv > -4) && bender_bytecode_overloadable(opcode)) ||
                            (bender_bytecode_comparison(opcode) == BYTECODE_COMPARE_SLOTS &&
                             !bender_bytecode_comparison_is_pure(def, block.start, pc))) {
                        B = vn_find_reg(&ctx, Bv, B);
                        C = vn_find_reg(&ctx, Cv, C);
                        code[pc] = recon_abc(opcode, A, B, C);
                        ctx.value_numbers[A] = nextv++;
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
                /* Guarded numeric aliases retain observable overload calls.
                 * No integer folding (signed zero) or CSE without proof. */
                case JOP_ADD_NUM:
                case JOP_SUBTRACT_NUM:
                case JOP_MULTIPLY_NUM:
                case JOP_DIVIDE_NUM:
                case JOP_GET:
                case JOP_IN:
                case JOP_NEXT:
                case JOP_CANCEL:
                case JOP_RESUME:
                case JOP_CALL_1:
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
                case JOP_BXOR_IMMEDIATE: {
                    int32_t Bv = ctx.value_numbers[B];
                    /* The VM zero-extends mask operands and sign-extends
                     * arithmetic and shift operands. AI-authored by OpenAI GPT-6.3 Astra. */
                    int mask = opcode == JOP_BAND_IMMEDIATE || opcode == JOP_BOR_IMMEDIATE ||
                               opcode == JOP_BXOR_IMMEDIATE;
                    int16_t C_imm = mask ? (int16_t)C : (int8_t)C;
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
                    if (vn_fp_arithmetic(opcode) || (Bv > -4 && bender_bytecode_overloadable(opcode)) ||
                            (bender_bytecode_comparison(opcode) == BYTECODE_COMPARE_IMMEDIATE &&
                             !bender_bytecode_comparison_is_pure(def, block.start, pc))) {
                        B = vn_find_reg(&ctx, Bv, B);
                        code[pc] = recon_abc(opcode, A, B, C);
                        ctx.value_numbers[A] = nextv++;
                        continue;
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

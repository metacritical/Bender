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
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "gc.h"
#include "util.h"
#include "vector.h"
#endif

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
    JINT_SS, /* JOP_MAKE_SCRATCH_TUPLE, */
    JINT_SSC, /* JOP_CALL_K, */
    JINT_SSU, /* JOP_CALL_I, */
    JINT_SSS, /* JOP_CALL_1, */
    JINT_SSS, /* JOP_ADD_NUM, */
    JINT_SSS, /* JOP_SUBTRACT_NUM, */
    JINT_SSS, /* JOP_MULTIPLY_NUM, */
    JINT_SSS, /* JOP_DIVIDE_NUM, */
    JINT_SS /* JOP_IS_LAZY_SEQ (AI-authored) */
};

/* Keep track of how large corelib is. Useful
 * for minimizing code bloat. */
#ifdef BENDER_BOOTSTRAP
int64_t total_instruction_count = 0;
int64_t total_optimize_fixpoint_loops = 0;
int64_t total_funcdefs_optimized = 0;
#endif

/* AI-authored split: debug data must be checked live even when instruction
 * well-formedness was proved on an immutable descriptor at registration. */
int bender_verify_symbolmap(const BenderFuncDef *def) {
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

/* Verify some bytecode */
int bender_verify(BenderFuncDef *def) {
    int vargs = !!(def->flags & BENDER_FUNCDEF_FLAG_VARARG);
    int32_t i;
    int32_t sc = def->slotcount;

    if (def->environments_length > 256) return 15;
    if (def->bytecode_length <= 0) return 1;

    /* AI-authored (verifier safety): frame setup (fiber.c funcframe and
     * funcframe_tail) does int32 arithmetic on slotcount and arity, the
     * vararg tuple lands at frame + arity, and fiber/new pushes min_arity
     * nils. No slot operand can name a slot past 2^24 (JINT_S's field). */
    if (def->arity < 0 || (int64_t) def->arity + vargs > sc) return 2;
    if (sc > (1 << 24)) return 18;
    if (def->min_arity < 0) return 19;
    if (def->constants_length < 0 || def->defs_length < 0 ||
            def->environments_length < 0 || def->symbolmap_length < 0) return 22;
    /* The optimizer keeps the first named_args_count constants (the &named
     * keys) and sizes its bitset by constants_length; the compiler only
     * sets STRUCTARG and NAMEDARGS together with VARARG. */
    if (def->named_args_count < 0 || def->named_args_count > def->constants_length) return 20;
    if ((def->flags & (BENDER_FUNCDEF_FLAG_STRUCTARG | BENDER_FUNCDEF_FLAG_NAMEDARGS)) &&
            !vargs) return 21;

    /* AI-authored (verifier safety): JOP_CLOSURE reads func->envs[inherit]
     * for every environment index of a nested def, where func is a closure
     * of THIS def. An index is -1 (capture the current stack frame) or an
     * index into this def's environments; the compiler and asm emit only
     * those. Anything else used to reach the VM unchecked. */
    for (i = 0; i < def->defs_length; i++) {
        const BenderFuncDef *sub = def->defs[i];
        if (sub == NULL) return 16;
        for (int32_t j = 0; j < sub->environments_length; j++) {
            int32_t inherit = sub->environments[j];
            if (inherit < -1 || inherit >= def->environments_length) return 16;
        }
    }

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
                /* AI-authored (verifier safety): USER8 and USER9 are the
                 * scheduler's INTERRUPT and EVENT. The compiler only emits
                 * DEBUG and YIELD here, so bytecode may not raise them. */
                if ((instr & 0x7F) == JOP_SIGNAL &&
                        (instr >> 24) > BENDER_SIGNAL_USER7) return 17;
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
            case JINT_SSC: {
                /* AI-authored (bytecode increment 2): JOP_CALL_K. */
                if ((int32_t)((instr >> 8) & 0xFF) >= sc ||
                        (int32_t)((instr >> 16) & 0xFF) >= sc) return 4;
                if ((int32_t)(instr >> 24) >= def->constants_length) return 7;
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

    return bender_verify_symbolmap(def);
}

/* AI-authored (verifier safety): human-readable text for a nonzero
 * bender_verify status, so asm and unmarshal errors say what was wrong. */
const char *bender_verify_message(int status) {
    switch (status) {
        case 1: return "empty bytecode";
        case 2: return "negative arity, or arity exceeds slot count";
        case 3: return "unknown opcode";
        case 4: return "slot operand out of range";
        case 5: return "jump target out of range";
        case 6: return "closure def index out of range";
        case 7: return "constant index out of range";
        case 8: return "upvalue environment index out of range";
        case 9: return "bytecode does not end in a return, jump, error or tail call";
        case 10: return "symbolmap upvalue environment out of range";
        case 11: return "symbolmap slot out of range";
        case 12: return "symbolmap birth pc out of range";
        case 13: return "symbolmap death pc out of range";
        case 14: return "symbolmap entry without a symbol";
        case 15: return "too many environments";
        case 16: return "nested def environment index must be -1 or an environment of the enclosing def";
        case 17: return "sig immediate above user7 (the sig opcode raises ok, error, debug, yield and user0-user7; the signal function raises :interrupt and :await by name)";
        case 18: return "slot count out of range";
        case 19: return "negative min-arity";
        case 20: return "named-argument count out of range";
        case 21: return "structarg or namedargs without vararg";
        case 22: return "negative table length";
        default: return "invalid funcdef";
    }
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
    def->native_known_code = NULL;
    def->native_known_registry_gen = 0;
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

/* Create a simple closure from a funcdef */
BenderFunction *bender_thunk(BenderFuncDef *def) {
    BenderFunction *func = bender_gcalloc(BENDER_MEMORY_FUNCTION, sizeof(BenderFunction));
    func->def = def;
    bender_assert(def->environments_length == 0, "tried to create thunk that needs upvalues");
    return func;
}

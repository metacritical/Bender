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

/* AI-authored: self tail calls compiled as jumps.
 *
 * A named fn, (fn name [params] body), binds `name` to a local slot loaded
 * by JOP_LOAD_SELF. A call through that slot in tail position calls the
 * running closure itself, so instead of JOP_TAILCALL the compiler moves the
 * arguments into the parameter slots and jumps back to the instruction just
 * after the JOP_LOAD_SELF (the loop header). JOP_JUMP polls on a backward
 * edge exactly as a while loop does, so the loop stays preemptible.
 *
 * The rewrite is used only when it is provably the same call:
 *   - the callee slot is the fn's own self slot (envindex -1, same index),
 *     so shadowing by a parameter, let or var resolves elsewhere, and a
 *     `def`/`varfn` redefinition at top level is not seen inside the body;
 *     the self slot is not mutable, so `set` on it is a compile error;
 *   - every parameter is a plain symbol: no &, &opt, &keys, &named or
 *     destructuring (benderc_selftail_begin is not called otherwise);
 *   - the call has no splice and exactly `arity` arguments;
 *   - no closure has captured this function's frame so far (the function
 *     scope has no BENDER_SCOPE_ENV). Code executed earlier in the same
 *     iteration is always emitted earlier (a tail call cannot sit inside a
 *     loop body), so a closure that could see this frame's slots forces the
 *     ordinary tail call, which detaches the environment as before.
 * Everything else keeps JOP_TAILCALL.
 *
 * Visible changes compared with the tail call:
 *   - a frame entered by an ordinary call no longer shows "(tail call)" in
 *     stack traces after it loops (no tail call ever replaced it);
 *   - a self-recursive fn whose `ldself` becomes dead can now be inlined
 *     at :optimize 2 (function_can_inline rejects only `ldself`);
 *   - run-time call profiles count the entry into the loop once, not one
 *     call per iteration.
 * The callgraph tools see a loop instead of a self call site:
 * tools/infer.ben binds every value written into a parameter slot of a
 * self-tail-looping function into that parameter's type, with the same
 * bind-arg rule it applied to the tcall's arguments, and resets parameter
 * slots to their entry types after each unconditional terminator (it is a
 * single forward pass, and the moves must not reach the next branch);
 * callgraph-emit-native keeps such loops boxed. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "emit.h"
#include "vector.h"
#include "regalloc.h"
#endif

/* Parameters above this cannot be moved with near moves; not worth it. */
#define BENDERC_SELFTAIL_MAX_ARITY 64

BENDERC_PRIVATE void benderc_selftail_begin(BenderCompiler *c, BenderSlot self, int32_t arity) {
    BenderScope *fs = c->scope;
    if (!fs || !(fs->flags & BENDER_SCOPE_FUNCTION)) return;
    if (arity < 0 || arity > BENDERC_SELFTAIL_MAX_ARITY) return;
    if (self.envindex >= 0 || self.index < arity) return;
    fs->selftail_slot = self.index;
    fs->selftail_arity = arity;
    fs->selftail_header = bender_v_count(c->buffer);
}

static int selftail_is_param(BenderSlot s, int32_t arity) {
    return !(s.flags & (BENDER_SLOT_CONSTANT | BENDER_SLOT_REF)) &&
           s.envindex < 0 && s.index >= 0 && s.index < arity;
}

/* Slot effects of a whitelisted straight-line instruction: the written
 * slot (always operand A) and up to two read slots. Returns 0 for any other
 * instruction (control flow, calls, pushes, stores, signals...). */
static int selftail_decode(uint32_t ins, int32_t *out, int32_t *rd, int *nrd) {
    int32_t a = (int32_t)((ins >> 8) & 0xFF);
    int32_t b = (int32_t)((ins >> 16) & 0xFF);
    int32_t cc = (int32_t)(ins >> 24);
    int32_t e = (int32_t)(ins >> 16);
    *out = a;
    switch (ins & 0x7F) {
        /* A = B op C */
        case JOP_ADD: case JOP_SUBTRACT: case JOP_MULTIPLY: case JOP_DIVIDE:
        case JOP_DIVIDE_FLOOR: case JOP_MODULO: case JOP_REMAINDER:
        case JOP_BAND: case JOP_BOR: case JOP_BXOR:
        case JOP_SHIFT_LEFT: case JOP_SHIFT_RIGHT: case JOP_SHIFT_RIGHT_UNSIGNED:
        case JOP_GREATER_THAN: case JOP_LESS_THAN: case JOP_EQUALS: case JOP_COMPARE:
        case JOP_GREATER_THAN_EQUAL: case JOP_LESS_THAN_EQUAL: case JOP_NOT_EQUALS:
        case JOP_GET: case JOP_IN:
        case JOP_ADD_NUM: case JOP_SUBTRACT_NUM: case JOP_MULTIPLY_NUM: case JOP_DIVIDE_NUM:
            rd[0] = b;
            rd[1] = cc;
            *nrd = 2;
            return 1;
        /* A = B op immediate */
        case JOP_ADD_IMMEDIATE: case JOP_SUBTRACT_IMMEDIATE:
        case JOP_MULTIPLY_IMMEDIATE: case JOP_DIVIDE_IMMEDIATE:
        case JOP_SHIFT_LEFT_IMMEDIATE: case JOP_SHIFT_RIGHT_IMMEDIATE:
        case JOP_SHIFT_RIGHT_UNSIGNED_IMMEDIATE:
        case JOP_GREATER_THAN_IMMEDIATE: case JOP_LESS_THAN_IMMEDIATE:
        case JOP_EQUALS_IMMEDIATE: case JOP_NOT_EQUALS_IMMEDIATE:
        case JOP_IN_IMMEDIATE: case JOP_GET_INDEX:
        case JOP_BAND_IMMEDIATE: case JOP_BOR_IMMEDIATE: case JOP_BXOR_IMMEDIATE:
            rd[0] = b;
            *nrd = 1;
            return 1;
        /* A = f(E) */
        case JOP_MOVE_NEAR: case JOP_BNOT: case JOP_LENGTH:
            rd[0] = e;
            *nrd = 1;
            return 1;
        /* A = constant. ldn/ldt/ldf are JINT_S: A is 24 bits wide, so a
         * far destination is not the 8-bit A decoded above. */
        case JOP_LOAD_NIL: case JOP_LOAD_TRUE: case JOP_LOAD_FALSE:
            if ((ins >> 8) > 0xFF) return 0;
            *nrd = 0;
            return 1;
        case JOP_LOAD_INTEGER: case JOP_LOAD_CONSTANT: case JOP_LOAD_UPVALUE:
            *nrd = 0;
            return 1;
        default:
            return 0;
    }
}

static int selftail_is_jump(uint32_t ins, int32_t pc, int32_t *target) {
    switch (ins & 0x7F) {
        case JOP_JUMP:
            *target = pc + ((int32_t) ins >> 8);
            return 1;
        case JOP_JUMP_IF: case JOP_JUMP_IF_NOT:
        case JOP_JUMP_IF_NIL: case JOP_JUMP_IF_NOT_NIL:
            *target = pc + ((int32_t) ins >> 16);
            return 1;
        default:
            return 0;
    }
}

/* Make the instruction that computed argument temp `t` write parameter
 * `p` directly, so no move is needed. The writer W must be the last write
 * of t in a straight-line run after the loop header: no jump into (W, end],
 * every instruction after W whitelisted, none of them reading or writing p
 * or reading t. The caller guarantees no other argument reads p.
 * Observable difference: p now changes at W, before the rest of the
 * argument window runs. If a later instruction in that window raises an
 * error (a type error in arithmetic, say), debug/stack and the debugger
 * show p already holding its next-iteration value, not the old one. */
static int selftail_retarget(BenderCompiler *c, BenderScope *fs, int32_t t, int32_t p) {
    int32_t end = bender_v_count(c->buffer);
    int32_t lo = fs->selftail_header;
    if (lo < fs->bytecode_start) lo = fs->bytecode_start;
    int32_t w = -1;
    for (int32_t pc = end - 1; pc >= lo; pc--) {
        int32_t out, rd[2], nrd;
        if (!selftail_decode(c->buffer[pc], &out, rd, &nrd)) return 0;
        if (out == t) {
            w = pc;
            break;
        }
        if (out == p) return 0;
        for (int k = 0; k < nrd; k++)
            if (rd[k] == p || rd[k] == t) return 0;
    }
    if (w < 0) return 0;
    for (int32_t pc = fs->bytecode_start; pc < end; pc++) {
        int32_t target;
        if (selftail_is_jump(c->buffer[pc], pc, &target) && target > w && target <= end)
            return 0;
    }
    c->buffer[w] = (c->buffer[w] & ~((uint32_t) 0xFF << 8)) | ((uint32_t) p << 8);
    return 1;
}

BENDERC_PRIVATE int benderc_selftail_try(BenderFopts opts, BenderSlot *slots, BenderSlot fun) {
    BenderCompiler *c = opts.compiler;
    if (!(opts.flags & BENDER_FOPTS_TAIL)) return 0;
    if (c->scope->flags & BENDER_SCOPE_TOP) return 0;
    if (fun.flags & (BENDER_SLOT_CONSTANT | BENDER_SLOT_REF)) return 0;
    if (fun.envindex >= 0) return 0;
    BenderScope *fs = c->scope;
    while (fs && !(fs->flags & BENDER_SCOPE_FUNCTION)) fs = fs->parent;
    if (!fs || fs->selftail_slot < 0 || fun.index != fs->selftail_slot) return 0;
    if (fs->flags & BENDER_SCOPE_ENV) return 0;
    int32_t arity = fs->selftail_arity;
    if (bender_v_count(slots) != arity) return 0;
    for (int32_t i = 0; i < arity; i++)
        if (slots[i].flags & BENDER_SLOT_SPLICED) return 0;

    /* Parallel assignment, parameters written in order 0..arity-1. An
     * argument reading parameter p < i would see the new value, so it is
     * first saved in a temporary. Reads of p >= i happen before p's write. */
    BenderSlot src[BENDERC_SELFTAIL_MAX_ARITY];
    int istemp[BENDERC_SELFTAIL_MAX_ARITY];
    BenderSlot dest;
    dest.envindex = -1;
    dest.flags = BENDER_SLOTTYPE_ANY;
    dest.constant = bender_wrap_nil();
    dest.ssa_value = 0;
    for (int32_t i = 0; i < arity; i++) {
        src[i] = slots[i];
        istemp[i] = 0;
        /* An unnamed near temporary nobody else reads: compute it straight
         * into its parameter when the writer allows (selftail_retarget). */
        BenderSlot s = slots[i];
        if (!(s.flags & (BENDER_SLOT_CONSTANT | BENDER_SLOT_REF | BENDER_SLOT_NAMED)) &&
                s.envindex < 0 && s.index >= arity && s.index <= 0xFF) {
            int shared = 0;
            for (int32_t j = 0; j < arity; j++) {
                if (j == i) continue;
                if (selftail_is_param(slots[j], arity) && slots[j].index == i) shared = 1;
                if (!(slots[j].flags & (BENDER_SLOT_CONSTANT | BENDER_SLOT_REF)) &&
                        slots[j].envindex < 0 && slots[j].index == s.index) shared = 1;
            }
            if (!shared && selftail_retarget(c, fs, s.index, i)) {
                dest.index = i;
                src[i] = dest;
                continue;
            }
        }
        if (selftail_is_param(slots[i], arity) && slots[i].index < i) {
            BenderSlot t = benderc_farslot(c);
            benderc_copy(c, t, slots[i]);
            src[i] = t;
            istemp[i] = 1;
        }
    }
    for (int32_t i = 0; i < arity; i++) {
        dest.index = i;
        benderc_copy(c, dest, src[i]);
    }
    for (int32_t i = 0; i < arity; i++)
        if (istemp[i]) benderc_freeslot(c, src[i]);

    int32_t here = bender_v_count(c->buffer);
    check_24bit_jump(c, here, fs->selftail_header);
    benderc_emit(c, JOP_JUMP | ((uint32_t)(fs->selftail_header - here) << 8));
    return 1;
}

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

/* AI-authored (bytecode increment 3, codegen generation 3): kill-aware
 * liveness for the dead-store pass (bytecode_movopt.c), and the debug
 * symbol-map maintenance for the stores it removes.
 *
 * The generation-2 pass propagated each block's upward-exposed uses into
 * every predecessor without subtracting the slots a block writes, so a slot
 * that any later block reads before writing counted as live everywhere and
 * its earlier dead writes survived (a for-loop binding copy that value
 * numbering made dead, for example). Here live-in(b) = use(b) | (live-out(b)
 * & ~def(b)) and live-out(b) is the union of the successors' live-in; the
 * removal scan of each block starts from live-out(b). Both scans use the
 * same captured-slot and pinning rules in bytecode_movopt.c. Only
 * definitions stamped generation 3 or later use kill-aware liveness.
 *
 * Debug locals (debug/stack): a symbol-map entry shows a slot over a pc
 * range. When a store to a named slot is removed, the binding would show a
 * stale value, so the entry is fixed instead:
 * - a copy `movn d s` that starts the binding (birth right after it, birth
 *   not a jump target) redirects the binding to s for as long as s and d
 *   provably hold the copied value: up to and including the first
 *   instruction that writes s or d, and never past a pc that control can
 *   reach other than by falling or jumping forward from inside the range;
 * - any other store that starts the binding hides it until the slot's next
 *   store, from which control only flows on (or for the rest of its range);
 * - a store in the middle of a binding's range ends the range at the store.
 * A redirected entry is anchored by no store, so while one exists a store to
 * its slot before its birth is kept (it may provide the shown value). */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "util.h"
#include "vector.h"
#include "bytecode_internal.h"
#endif

int bender_bytecode_dse_killaware(const BenderFuncDef *def) {
    uint32_t gen = ((uint32_t) def->flags & BENDER_FUNCDEF_FLAG_CODEGEN_MASK) >> BENDER_FUNCDEF_FLAG_CODEGEN_SHIFT;
    return gen >= 3;
}

/* Only these instructions can be removed using kill-aware deadness.
 * Other removable instructions (arithmetic, compares, get/in, ...) still
 * use generation-2 deadness. Pinned instructions such as LEN are kept
 * regardless of which liveness result is used. */
int bender_bytecode_dse_cannot_fault(uint32_t op) {
    switch (op) {
        case JOP_MOVE_NEAR:
        case JOP_MOVE_FAR:
        case JOP_LOAD_NIL:
        case JOP_LOAD_TRUE:
        case JOP_LOAD_FALSE:
        case JOP_LOAD_INTEGER:
        case JOP_LOAD_CONSTANT:
        case JOP_LOAD_UPVALUE:
        case JOP_LOAD_SELF:
        case JOP_CLOSURE:
            return 1;
        default:
            return 0;
    }
}

/* live-in starts as use(b) (ins); outs receive live-out(b). */
void bender_bytecode_liveness_solve(const BytecodeBB *blocks, int32_t nblocks, int32_t wordlen,
                                    uint32_t **ins, uint32_t **const uses, uint32_t **const kills,
                                    uint32_t **outs) {
    int changed = 1;
    while (changed) {
        changed = 0;
        for (int32_t b = nblocks - 1; b >= 0; b--) {
            for (int32_t w = 0; w < wordlen; w++) {
                uint32_t out = 0;
                for (int k = 0; k < 2; k++) {
                    int32_t s = blocks[b].next[k];
                    if (s >= 0 && s < nblocks) out |= ins[s][w];
                }
                outs[b][w] = out;
                uint32_t in = uses[b][w] | (out & ~kills[b][w]);
                if (in != ins[b][w]) {
                    ins[b][w] = in;
                    changed = 1;
                }
            }
        }
    }
}

/* Slot an instruction writes, or -1 (the outputs of the movopt pass). */
static int32_t dse_out(uint32_t I) {
    switch (I & 0x7F) {
        case JOP_LOAD_NIL:
        case JOP_LOAD_TRUE:
        case JOP_LOAD_FALSE:
        case JOP_LOAD_SELF:
        case JOP_MAKE_ARRAY:
        case JOP_MAKE_BUFFER:
        case JOP_MAKE_STRING:
        case JOP_MAKE_STRUCT:
        case JOP_MAKE_TABLE:
        case JOP_MAKE_TUPLE:
        case JOP_MAKE_BRACKET_TUPLE:
            return (int32_t)(I >> 8);
        case JOP_MOVE_FAR:
            return (int32_t)(I >> 16);
        case JOP_NOOP:
        case JOP_ERROR:
        case JOP_TYPECHECK:
        case JOP_RETURN:
        case JOP_RETURN_NIL:
        case JOP_JUMP:
        case JOP_JUMP_IF:
        case JOP_JUMP_IF_NOT:
        case JOP_JUMP_IF_NIL:
        case JOP_JUMP_IF_NOT_NIL:
        case JOP_SET_UPVALUE:
        case JOP_PUSH:
        case JOP_PUSH_2:
        case JOP_PUSH_3:
        case JOP_PUSH_ARRAY:
        case JOP_TAILCALL:
        case JOP_PUT:
        case JOP_PUT_INDEX:
            return -1;
        default:
            return (int32_t)((I >> 8) & 0xFF);
    }
}

static int dse_jump_target(uint32_t I, int32_t pc, int32_t *target) {
    switch (I & 0x7F) {
        case JOP_JUMP:
            *target = pc + (((int32_t) I) >> 8);
            return 1;
        case JOP_JUMP_IF:
        case JOP_JUMP_IF_NOT:
        case JOP_JUMP_IF_NIL:
        case JOP_JUMP_IF_NOT_NIL:
            *target = pc + (((int32_t) I) >> 16);
            return 1;
        default:
            return 0;
    }
}

/* Is the entry's value established by a store at or just before its
 * birth (a binding is born at its copy, or right after its producer)? */
static int dse_anchored(const BenderFuncDef *def, const BenderSymbolMap *e) {
    if (e->birth_pc == 0) return 1;
    if (e->birth_pc >= (uint32_t) def->bytecode_length) return 1;
    return dse_out(def->bytecode[e->birth_pc]) == (int32_t) e->slot_index ||
           dse_out(def->bytecode[e->birth_pc - 1]) == (int32_t) e->slot_index;
}

/* First pc in (pc, death) that control can reach other than by falling
 * or jumping forward from inside [pc, that pc): a jump from before pc or a
 * backward jump; death if none. *target_pc is set when pc itself is a jump
 * target. */
static uint32_t dse_reach_stop(const BenderFuncDef *def, int32_t pc, uint32_t death, int *target_pc) {
    int32_t n = def->bytecode_length;
    if (death > (uint32_t) n) death = (uint32_t) n;
    uint32_t stop = death;
    *target_pc = 0;
    for (int32_t p = 0; p < n; p++) {
        int32_t t;
        if (!dse_jump_target(def->bytecode[p], p, &t)) continue;
        if (t == pc) *target_pc = 1;
        if (t <= pc || (uint32_t) t >= stop) continue;
        if (p < pc || p >= t) stop = (uint32_t) t;
    }
    return stop;
}

/* End (exclusive) of the range from the removed `movn d s` at pc over
 * which s holds the copied value: before the first later write to s or d,
 * and before the first pc control can reach other than from inside the
 * range. 0 if pc is a jump target. */
static uint32_t dse_redirect_end(const BenderFuncDef *def, int32_t pc, uint32_t death,
                                 int32_t d, int32_t s) {
    int target_pc;
    uint32_t stop = dse_reach_stop(def, pc, death, &target_pc);
    if (target_pc) return 0;
    for (uint32_t q = (uint32_t) pc + 1; q < stop; q++) {
        uint32_t word = def->bytecode[q];
        /* MKSCR can replace the cached E slot even when its A result
         * is elsewhere. This ends a redirect, but a possible write
         * cannot establish a fresh debug binding. AI-authored by OpenAI GPT-6.3 Astra. */
        if ((word & 0x7F) == JOP_MAKE_SCRATCH_TUPLE &&
                ((int32_t)(word >> 16) == d || (int32_t)(word >> 16) == s)) return q;
        int32_t o = dse_out(word);
        if (o == d || o == s) return q;
    }
    return stop;
}

/* A binding whose first store was removed becomes visible again right
 * after the next store to its slot, for as long as control only flows on
 * from that store. Sets *birth/*death; returns 0 if there is none. */
static int dse_resume(const BenderFuncDef *def, int32_t pc, uint32_t death, int32_t slot,
                      uint32_t *birth, uint32_t *end) {
    uint32_t n = (uint32_t) def->bytecode_length;
    if (death > n) death = n;
    for (uint32_t q = (uint32_t) pc + 1; q + 1 < death; q++) {
        if (dse_out(def->bytecode[q]) != slot) continue;
        int target_pc;
        uint32_t stop = dse_reach_stop(def, (int32_t) q, death, &target_pc);
        if (stop <= q + 1) return 0;
        *birth = q + 1;
        *end = stop;
        return 1;
    }
    return 0;
}

/* Called before the store at pc (writing slot; movsrc is the copied slot of
 * a movn/movf, else -1) becomes a noop. Returns 0 to keep the store. */
int bender_bytecode_dse_debuginfo(BenderFuncDef *def, int32_t pc, int32_t slot, int32_t movsrc) {
    uint32_t upc = (uint32_t) pc;
    for (int32_t i = 0; i < def->symbolmap_length; i++) {
        const BenderSymbolMap *e = def->symbolmap + i;
        if (e->birth_pc == UINT32_MAX || e->slot_index != (uint32_t) slot) continue;
        /* A later binding of this slot that no store anchors (a redirected
         * copy) may show the value this store provides. */
        if (e->birth_pc > upc + 1 && e->birth_pc < e->death_pc && !dse_anchored(def, e)) return 0;
    }
    if (movsrc == slot || (movsrc >= 0 && def->closure_bitset &&
                           (def->closure_bitset[movsrc >> 5] & ((uint32_t) 1 << (movsrc & 31)))))
        movsrc = -1; /* a captured source may change under a call */
    for (int32_t i = 0; i < def->symbolmap_length; i++) {
        BenderSymbolMap *e = def->symbolmap + i;
        if (e->birth_pc == UINT32_MAX || e->slot_index != (uint32_t) slot) continue;
        if (e->birth_pc > upc + 1) continue;
        if (e->birth_pc < upc) {
            if (e->death_pc > upc + 1) e->death_pc = upc + 1; /* visible up to the store */
            continue;
        }
        /* Born by this store. */
        uint32_t end = movsrc >= 0 ? dse_redirect_end(def, pc, e->death_pc, slot, movsrc) : 0;
        uint32_t rb, re;
        if (end > e->birth_pc) {
            e->slot_index = (uint32_t) movsrc;
            e->death_pc = end;
        } else if (dse_resume(def, pc, e->death_pc, slot, &rb, &re)) {
            e->birth_pc = rb; /* hidden until the next store */
            e->death_pc = re;
        } else {
            e->death_pc = e->birth_pc; /* hidden */
        }
    }
    return 1;
}

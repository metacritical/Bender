/*
* Copyright (c) 2026 Calvin Rose and contributors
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

/* AI-authored (C1, docs/internals/binary-trees-gap-design.md section 4): the
 * lazy native-attach probe, moved off run_vm's per-dispatch path to the
 * points where a definition can first become attachable or enterable in the
 * current frame. Since the native-regression fix the same points also
 * bound where native entry is tried (see vm_native_attach below).
 *
 * The current frame's definition is probed when that frame becomes current
 * or keeps looping:
 *   - after a frame push and its GC gate: JOP_CALL (also reached by the
 *     JOP_CALL_K / JOP_CALL_I / JOP_CALL_1 fallback) and JOP_TAILCALL;
 *   - on return into a caller frame: JOP_RETURN, JOP_RETURN_NIL, a
 *     JOP_TAILCALL of a C function or other non-function callee, and a
 *     native trampoline exit that left the VM in a different frame;
 *   - at run_vm entry, which every resume reaches (bender_continue and
 *     everything built on it: JOP_RESUME, pcall, bender_step, the fiber
 *     trampoline), as does every C-to-VM call (bender_call);
 *   - on every taken backward branch.
 * A definition first entered after a publication is therefore probed before
 * its first dispatch. Between two probes a frame runs only a forward,
 * loop-free path, so a publication made while a frame is live (by a C
 * callee, during a C callee parked by bender_fiber_yield, or by another
 * thread) is seen within that frame's remaining straight-line instructions.
 * The probe itself is exactly the former per-dispatch one.
 *
 * The macros expand only inside run_vm: they use its registers, vm.c's
 * bender_vm.native_gate and vm_next(). The dispatch wrappers are plain
 * statement sequences, not do/while: in the switch-based dispatch vm_next()
 * is a `continue`. Being a header, this file reaches the amalgamation
 * through the local-header list. */

#ifndef BENDER_VM_NATIVE_ATTACH_H_defined
#define BENDER_VM_NATIVE_ATTACH_H_defined

#ifndef BENDER_AMALG
#include "native_registry_internal.h"
#include "execmem.h"
#endif

#ifdef BENDER_NATIVE_EXECUTORS
/* The former per-dispatch condition, unchanged and in the same order: the
 * lock-free hint skips a generation already tried; a mismatch takes the
 * locked count/generation recheck and bender_native_try_attach (58404330c).
 * Only the hint comparison is inline: the recheck is a cold out-of-line
 * call (native_registry.c), so each attach point stays a few instructions. */
#define bender_native_attach_probe(D) do { \
    BenderFuncDef *adef_ = (D); \
    if (BENDER_UNLIKELY(NULL == adef_->native_code && \
            adef_->native_attach_gen != bender_native_registry_generation_hint())) \
        bender_native_attach_recheck(adef_); \
} while (0)
/* AI-authored (native-regression fix): deferred attach probe and
 * entry-point testing. run_vm keeps a local native_here, set at every attach point listed above
 * when the gate is open and the current frame's definition either carries
 * native code or still has an attach generation behind the registry hint
 * (exactly when the former probe-plus-entry test could do anything). The
 * attach point is only loads and compares, with no out-of-line call on the
 * frame-install path; the cold recheck (bender_native_attach_recheck) runs
 * in the native-entry slow path before the frame's next dispatch.
 *
 * Every dispatch while native_here is set goes through that slow path
 * (vm_native_body below, reached through vm_native_slow in run_vm; since
 * P3h the per-dispatch test is folded into the dispatch-table index by
 * vm_native_sync(), see vm.c, which every attach point below ends with).
 * When native_here is 1 (set by an attach
 * point) the slow path tests the first PC dispatched after the attach
 * point: entry there proceeds as before; otherwise, when the descriptor
 * admits no later PC, native_here is cleared and the frame is not tested
 * again until its next attach point (frame entry, a return into the frame,
 * a taken backward branch), else testing continues as below.
 * After a native exit the trampoline leaves it at 2: every PC is tested,
 * as before, until the frame's next attach point, because the executor's
 * next entry usually follows the VM-executed boundary instructions it
 * stopped at. Formerly every dispatch in a frame with
 * native code paid the region bitmap test, which made a large definition
 * whose mask admits only a few PCs run its VM-executed body markedly
 * slower than without the executor.
 *
 * Every native entry is optional, so the narrowing is semantics-neutral,
 * and a stale native_here is harmless both ways: a stale 1 falls into the
 * slow path, which rechecks the gate, native_code and the region bit; a
 * stale 0 (code attached by a C callee mid frame) only delays native entry
 * to the frame's next attach point, the VM running the identical bytecode
 * meanwhile. */
#define vm_native_attach() do { \
    native_here = bender_vm.native_gate && \
        (NULL != func->def->native_code || \
         func->def->native_attach_gen != bender_native_registry_generation_hint()); \
    vm_native_sync(); \
} while (0)
/* Return into a caller frame (the VM continues at pc + 1). A caller with
 * attached code sets the hint only when that code admits entry exactly at
 * pc + 1, the one PC the slow path would test, so a frame that cannot enter
 * there pays no slow path per return. A caller without code keeps the C1
 * contract: a descriptor published while its frame was live is probed
 * before the next dispatch. */
#define vm_native_reenter() do { \
    native_here = bender_vm.native_gate && \
        (NULL != func->def->native_code \
            ? bender_native_region_bit(func->def->native_code, \
                                       (uint32_t)(pc + 1 - func->def->bytecode)) \
            : func->def->native_attach_gen != bender_native_registry_generation_hint()); \
    vm_native_sync(); \
} while (0)
/* The native entry slow path, moved here from vm.c (formerly vm_native()):
 * run_vm runs it in the resume prologue and, per dispatch while
 * native_here is set, at vm_native_slow (vm.c, vm_native_sync).
 * Region gating and lazy structural attachment. Whole-definition
 * validation (bender_native_matches) runs at useful native region
 * starts recorded in the descriptor mask; consecutive VM-only
 * instructions after a boundary exit cost one bitmap check. The
 * verdict is cached per definition at the current validation epoch
 * (bumped at every resume entry, breakpoint write and publication),
 * so a long run pays full validation once per definition per resume
 * while any change to a definition between resumes is re-detected.
 * Lazy attachment is probed at frame-install points instead, never per
 * dispatch (C1): see above. */
#define vm_native_body() do { \
    if (BENDER_UNLIKELY(native_here)) { \
        BenderFuncDef *ndef_ = func->def; \
        if (!bender_vm.native_gate) { native_here = 0; break; } \
        if (NULL == ndef_->native_code) { \
            bender_native_attach_probe(ndef_); \
            if (NULL == ndef_->native_code) { native_here = 0; break; } \
        } \
        if (!bender_native_region_allowed(ndef_->native_code, (uint32_t)(pc - ndef_->bytecode))) { \
            /* Not an entry PC. After an attach point (1) stop testing \
             * this frame until its next one when no later PC is an entry; \
             * otherwise, or after a native exit (2), keep testing: the \
             * next entry PC may follow straight-line VM code \
             * (vm_native_attach.h). */ \
            if (native_here == 1) \
                native_here = bender_native_region_after(ndef_->native_code, \
                    (uint32_t)(pc - ndef_->bytecode)) ? 2 : 0; \
        } else { \
            { \
                if ((ndef_->native_verified != ndef_->native_code || \
                        ndef_->native_verified_epoch != bender_vm.native_epoch) && \
                        !bender_native_revalidate(ndef_)) break; \
                uint32_t *npc = pc; \
                if (VM_COUNTING && bender_vm.work_sites) \
                    bender_work_site_tick(ndef_, pc, BENDER_WORK_ENTER); \
                /* Opt-in executors commit their own VM-visible effects. \
                 * Entry at a pure word must not change the saved PC that \
                 * a subsequent argument push exposes to collection. */ \
                if (!(ndef_->native_code->frame_contract & BENDER_NATIVE_DEFER_PC)) vm_commit(); \
                BenderNativeStep result = bender_native_trampoline(fiber, ndef_, &npc); \
                pc = npc; \
                stack = fiber->data + fiber->frame; \
                /* The trampoline can leave us in a DIFFERENT frame (it \
                 * chains calls and returns). Reload `func` so bytecode \
                 * and constants agree, and probe the frame it returned \
                 * into: a return is a lazy-attach point (C1). */ \
                func = bender_stack_frame(stack)->func; \
                if (VM_COUNTING && bender_vm.work_sites) \
                    bender_work_site_tick(func->def, pc, result == BENDER_NATIVE_VM \
                                          ? BENDER_WORK_EXIT : BENDER_WORK_INTERRUPT); \
                vm_native_attach(); \
                native_here += native_here; \
                if (result != BENDER_NATIVE_VM || !bender_native_defers_pc(fiber)) vm_commit(); \
                if (result == BENDER_NATIVE_VM) { \
                    bender_vm.native_vm_exits++; \
                    bender_vm.native_exit_opcodes[*pc & 0xFF]++; \
                } else { \
                    vm_qrefill_or_suspend(); \
                } \
            } \
        } \
    } \
} while (0)
#else
#define vm_native_attach() ((void)0)
#define vm_native_reenter() ((void)0)
#endif

/* Only the two function-call frame-entry paths use vm_attach_next. Keep
 * ordinary return, GC, interrupt and resume handling in the VM. */
#ifdef BENDER_DIRECT_JIT
#ifdef BENDER_NATIVE_EXECUTORS
#define BJ_NOT_STEPPING (!bender_vm.native_stepping)
#else
/* AI-authored: a step also owns any frame/fiber entered by its resume.
 * Keep its depth on the thread so VM save/load cannot replace it. */
static BENDER_THREAD_LOCAL int vm_jit_step_depth;
#define BJ_NOT_STEPPING (!vm_jit_step_depth)
#endif
static inline int bj_leaf_head(uint32_t op) {
    switch (op & 255u) {
        case JOP_ADD: case JOP_SUBTRACT: case JOP_MULTIPLY:
        case JOP_ADD_IMMEDIATE: case JOP_SUBTRACT_IMMEDIATE: case JOP_MULTIPLY_IMMEDIATE:
        case JOP_ADD_NUM: case JOP_SUBTRACT_NUM: case JOP_MULTIPLY_NUM: return 1;
        default: return 0;
    }
}
#define vm_auto_jit_leaf() do { \
    if (bender_vm.auto_jit_entry && (unsigned)func->def->bytecode_length - 9u <= 24u && \
        !func->def->native_code && bj_leaf_head(*pc) && !bender_vm.profile_table && \
        !bender_vm.sandbox_flags && !bender_native_force_deopt && BJ_NOT_STEPPING && \
        !fiber->stack_overflowed && !(func->gc.flags & BENDER_FUNCFLAG_TRACE) && \
        !(fiber->flags & BENDER_FIBER_BREAKPOINT) && pc == func->def->bytecode) \
        pc += bender_vm.auto_jit_entry(func->def, stack); \
} while (0)
#else
#define vm_auto_jit_leaf() ((void)0)
#endif

/* AI-authored loop experiment. Only taken backedges after their original
 * poll and profile hook. Leave the entire target to AOT when attachment
 * is pending; no VM locals are borrowed across a call or allocation. */
#if defined(BENDER_JIT_LOOP_PROBE) && defined(BJ_NOT_STEPPING)
#ifdef BENDER_DIRECT_X86
#define BJ_ARITHMETIC_SLOTS 8
#else
#define BJ_ARITHMETIC_SLOTS 32
#endif
#ifdef BENDER_NATIVE_EXECUTORS
#define BJ_NO_PENDING_AOT (!native_here)
#else
#define BJ_NO_PENDING_AOT 1
#endif
#if defined(__APPLE__) && defined(BENDER_DIRECT_ARM64) && defined(__clang__)
#define BJ_MIN_LOOP_DELTA (-4)
extern volatile BenderAtomicInt bender_jit_capture_bound_enabled;
extern volatile BenderAtomicInt bender_jit_array_copy_enabled;

static inline int bj_fill_head(const uint32_t *target, int32_t delta) {
    return delta == -5 && (target[0] & 255u) == JOP_LESS_THAN &&
           (target[2] & 255u) == JOP_LOAD_INTEGER && (target[3] & 255u) == JOP_PUT;
}

static inline int bj_vector_update_head(const uint32_t *target, int32_t delta) {
    return delta == -6 && (target[0] & 255u) == JOP_LESS_THAN &&
           ((target[2] & 255u) == JOP_IN_IMMEDIATE || (target[2] & 255u) == JOP_GET_INDEX) &&
           (target[4] & 255u) == JOP_PUT_INDEX;
}

static inline int bj_reduction_word(uint32_t word) {
    switch (word & 255u) {
        case JOP_ADD: case JOP_ADD_NUM: case JOP_ADD_IMMEDIATE:
        case JOP_MULTIPLY: case JOP_MULTIPLY_NUM:
        case JOP_DIVIDE: case JOP_DIVIDE_NUM:
        case JOP_LOAD_INTEGER:
            return 1;
        default:
            return 0;
    }
}

static inline int bj_counted_head(const uint32_t *target, int32_t delta) {
    if (delta > BJ_MIN_LOOP_DELTA || delta < -32) return 0;
    unsigned op = target[0] & 255u;
    if (op == JOP_LOAD_UPVALUE)
        return bender_atomic_load_relaxed(&bender_jit_capture_bound_enabled) &&
               (target[1] & 255u) == JOP_LESS_THAN &&
               (target[2] & 255u) == JOP_JUMP_IF_NOT && (target[-delta] & 255u) == JOP_JUMP;
    if (delta > -5 ||
        (op != JOP_LESS_THAN && op != JOP_LESS_THAN_IMMEDIATE && op != JOP_GREATER_THAN_IMMEDIATE) ||
        (target[1] & 255u) != JOP_JUMP_IF_NOT || (target[-delta] & 255u) != JOP_JUMP) return 0;
    if (bj_fill_head(target, delta)) {
#if BENDER_GC_PRESSURE_ORACLE || BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
        return 0;
#else
        return 1;
#endif
    }
    if (delta == -5 && op == JOP_LESS_THAN &&
        (target[2] & 255u) == JOP_CALL_1 && (target[3] & 255u) == JOP_PUT)
        return bender_atomic_load_relaxed(&bender_jit_array_copy_enabled) != 0;
    unsigned last = target[-delta - 1] & 255u;
    if (op != JOP_LESS_THAN)
        return last == JOP_ADD_IMMEDIATE || last == JOP_SUBTRACT_IMMEDIATE ||
               last == JOP_MULTIPLY_IMMEDIATE;
    if (last != JOP_ADD_IMMEDIATE) return 0;
    if (bj_vector_update_head(target, delta))
        return bender_atomic_load_relaxed(&bender_jit_vector_update_enabled) != 0;
    /* The launcher separately opts the guarded indexed pilot in. */
    if (delta == -9 && op == JOP_LESS_THAN && (target[2] & 255u) == JOP_PUSH_2 &&
        (target[4] & 255u) == JOP_CALL && (target[5] & 255u) == JOP_CALL_1)
        return bender_atomic_load_relaxed(&bender_jit_indexed_enabled) != 0;
    return bj_reduction_word(target[2]) && bj_reduction_word(target[4]);
}
/* A negative advance identifies a poll that already tripped in the batch.
 * Commit and process the first unexecuted original operation in run_vm. */
#define vm_jit_loop_poll_exit(advance) do { \
    if ((advance) < 0) { \
        pc -= (advance); \
        vm_qrefill_or_suspend(); \
    } \
} while (0)
#else
#define BJ_MIN_LOOP_DELTA (-16)
#define bj_counted_head(target, delta) 0
#define bj_fill_head(target, delta) 0
#define bj_vector_update_head(target, delta) 0
#define vm_jit_loop_poll_exit(advance) ((void)0)
#endif
#define vm_jump_to(offset) do { \
    int32_t delta_ = (offset); \
    pc += delta_; \
    if (delta_ <= BJ_MIN_LOOP_DELTA && bender_vm.auto_jit_loop && BJ_NO_PENDING_AOT && \
        !func->def->native_code && !bender_vm.profile_table && \
        !bender_vm.sandbox_flags && !bender_native_force_deopt && BJ_NOT_STEPPING && \
        !fiber->stack_overflowed && !(func->gc.flags & BENDER_FUNCFLAG_TRACE) && \
        !(fiber->flags & BENDER_FIBER_BREAKPOINT) && \
        ((delta_ <= -16 && (unsigned)func->def->slotcount <= BJ_ARITHMETIC_SLOTS && bj_leaf_head(*pc)) || \
         ((unsigned)func->def->slotcount <= 64 && bj_counted_head(pc, delta_)))) { \
        int advance_ = bender_vm.auto_jit_loop(pc, (unsigned)-delta_, (unsigned)func->def->slotcount, stack); \
        vm_jit_loop_poll_exit(advance_); \
        /* PUT and PUT_INDEX commit their own PC even without collection. */ \
        if (advance_ && bj_fill_head(pc, delta_)) bender_stack_frame(stack)->pc = pc + 3; \
        if (advance_ && bj_vector_update_head(pc, delta_)) bender_stack_frame(stack)->pc = pc + 4; \
        pc += advance_; \
    } \
} while (0)
#else
#define vm_jump_to(offset) (pc += (offset))
#endif
#define vm_attach_next() vm_native_attach(); vm_auto_jit_leaf(); vm_next()
#define vm_attach_pcnext() vm_native_reenter(); vm_pcnext()
/* Every taken jump polls on a backward offset, as before; it also probes. */
#define vm_backedge_poll(COND) do { \
    vm_maybe_auto_suspend(COND); \
    if (COND) vm_native_attach(); \
} while (0)

#endif

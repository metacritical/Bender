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
 * in vm_native()'s slow path before the frame's next dispatch.
 *
 * vm_native() tests native_here (one register compare per dispatch, no
 * TLS, func->def or native_code loads). When it is 1 (set by an attach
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
#define vm_native_attach() \
    (native_here = bender_vm.native_gate && \
        (NULL != func->def->native_code || \
         func->def->native_attach_gen != bender_native_registry_generation_hint()))
/* Return into a caller frame (the VM continues at pc + 1). A caller with
 * attached code sets the hint only when that code admits entry exactly at
 * pc + 1, the one PC the slow path would test, so a frame that cannot enter
 * there pays no slow path per return. A caller without code keeps the C1
 * contract: a descriptor published while its frame was live is probed
 * before the next dispatch. */
#define vm_native_reenter() \
    (native_here = bender_vm.native_gate && \
        (NULL != func->def->native_code \
            ? bender_native_region_bit(func->def->native_code, \
                                       (uint32_t)(pc + 1 - func->def->bytecode)) \
            : func->def->native_attach_gen != bender_native_registry_generation_hint()))
#else
#define vm_native_attach() ((void)0)
#define vm_native_reenter() ((void)0)
#endif

/* Only the two function-call frame-entry paths use vm_attach_next. Keep
 * ordinary return, GC, interrupt and resume handling in the VM. */
#if defined(__APPLE__) && defined(__aarch64__) && defined(BENDER_NANBOX_64) && \
    !defined(BENDER_NO_JIT) && !defined(BENDER_NO_FFI_JIT) && \
    !defined(BENDER_BOOTSTRAP) && !defined(BENDER_DEBUG) && !defined(BENDER_TTFX_SITE_PROFILE) && \
    !defined(BENDER_CALLPROF) && !defined(BENDER_OPCODE_HISTOGRAM) && !defined(BENDER_NATIVE_V2_TEST) && \
    !defined(BENDER_NATIVE_RETIRE_CENSUS) && !defined(BENDER_NATIVE_COMMIT_PROBE) && \
    !defined(BENDER_GC_PRESSURE_ORACLE) && !defined(__FAST_MATH__)
#ifdef BENDER_NATIVE_EXECUTORS
#define BJ_NOT_STEPPING (!bender_vm.native_stepping)
#else
#define BJ_NOT_STEPPING 1
#endif
static inline int bj_leaf_head(uint32_t op) {
    switch (op & 255u) {
        case JOP_ADD: case JOP_SUBTRACT: case JOP_MULTIPLY:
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
#define vm_attach_next() vm_native_attach(); vm_auto_jit_leaf(); vm_next()
#define vm_attach_pcnext() vm_native_reenter(); vm_pcnext()
/* Every taken jump polls on a backward offset, as before; it also probes. */
#define vm_backedge_poll(COND) do { \
    vm_maybe_auto_suspend(COND); \
    if (COND) vm_native_attach(); \
} while (0)

#endif

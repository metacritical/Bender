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
 * current frame. vm_native()'s per-dispatch native-entry branch, for
 * definitions that already carry native_code, is unchanged.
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
 * static native_stepping and vm_next(). The dispatch wrappers are plain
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
#define vm_native_attach() do { \
    if (BENDER_UNLIKELY(bender_vm.native_possible) && !native_stepping) \
        bender_native_attach_probe(func->def); \
} while (0)
#else
#define vm_native_attach() ((void)0)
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
#define BJ_NOT_STEPPING (!native_stepping)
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
#define vm_attach_pcnext() vm_native_attach(); vm_pcnext()
/* Every taken jump polls on a backward offset, as before; it also probes. */
#define vm_backedge_poll(COND) do { \
    vm_maybe_auto_suspend(COND); \
    if (COND) vm_native_attach(); \
} while (0)

#endif

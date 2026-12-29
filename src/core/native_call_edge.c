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

/* AI-authored (Phase 3h step 6): direct native-to-native call edges.
 *
 * A boxed executor calling a statically resolved callee that has its own
 * executor used to hand the edge to the flat trampoline (vm.c): the caller
 * returned BENDER_NATIVE_FRAME after bender_native_call_enter pushed the
 * callee frame, the trampoline ran the callee's executor, popped the frame at
 * its unexecuted return (bender_native_ret_pop_deferred), ran JOP_RETURN's GC
 * check and RE-ENTERED the caller's executor at the call PC + 1 (prologue
 * dispatch, poll-view fill, fresh per-entry caches).
 *
 * bender_native_edge_call performs exactly that sequence of steps itself, in
 * C, and lets the caller continue in place at the call PC + 1:
 *
 *   1. bender_native_call_enter: the whole JOP_CALL proof, all-or-nothing,
 *      with JOP_CALL's single poll, the caller-PC commit, funcframe and the
 *      GC check. A refusal (0) or a tripped poll (2) touched nothing and is
 *      returned as is: the caller exits at the call PC and the VM performs
 *      the call exactly once.
 *   2. The trampoline's re-gate of the new frame at PC 0, then the callee's
 *      executor, called directly.
 *   3. When the callee stopped at an unexecuted return in ITS frame, the
 *      trampoline's return step: ret_pop, JOP_RETURN's GC check with the
 *      committed CALL still visible, then the caller frame's PC.
 *   4. The trampoline's re-gate of the caller at the call PC + 1.
 *
 * Whenever a step cannot be completed in place (the callee stopped anywhere
 * else, was interrupted, pushed another frame, refused entry; the caller's
 * re-gate would fail; an epoch moved, which would also void the caller's
 * per-invocation caches; the C nesting cap is reached; private dispatch is
 * on) the function reports EDGE_STOP with the step and PC the trampoline
 * would have seen at that point. The caller returns them unchanged, and since
 * every executor runner (vm_native_body, the trampoline) already accepts a
 * current frame different from the one it entered, the trampoline or the VM
 * resumes in the callee frame with the caller frame below it, exactly as if
 * the trampoline had chained the call. In particular interrupts unwind by
 * plain C returns: no executor ever yields from C, so no C frame is pinned
 * across a fiber switch.
 *
 * C stack: each direct edge nests one executor C frame. The nesting depth
 * is capped per trampoline invocation (bender_vm.native_edge_depth, saved
 * and reset by the trampoline); at the cap the edge stops with
 * BENDER_NATIVE_FRAME and the trampoline chains it flat, as before. A panic
 * unwinding through direct edges can leave the counter raised; the next
 * trampoline exit restores it, and a raised counter only refuses direct
 * nesting sooner (never correctness).
 *
 * Between the call and the continuation no Bender code runs except native
 * executor code (which itself leaves at anything that could run arbitrary
 * code) and the VM's own frame push/pop and GC checks, so the caller's
 * per-invocation caches (helper proofs, poll view) stay valid; the epoch
 * comparison in step 4 is the belt-and-braces check of that. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "native_return.h"
#include "native_registry_internal.h"
#include "native_fib_frame.h"
#endif
#include <bender-native-private.h>

/* C nesting cap for direct edges inside one trampoline invocation. Each
 * level is one executor C frame plus this function's. */
#ifndef BENDER_NATIVE_EDGE_DEPTH
#define BENDER_NATIVE_EDGE_DEPTH 16
#endif

enum { EDGE_REFUSE = 0, EDGE_DONE = 1, EDGE_INTERRUPT = 2, EDGE_STOP = 3 };

/* Kill switch (BENDER_NATIVE_NO_DIRECT_EDGE, read once at init): every edge
 * then stops right after call_enter, i.e. behaves exactly like the
 * trampoline-chained continuation. */
int bender_native_direct_edges = 1;

#if defined(__GNUC__) || defined(__clang__)
#define EDGE_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define EDGE_UNLIKELY(x) (x)
#endif

BENDER_API int bender_native_edge_call(BenderFiber *f, Bender callee, int32_t argc,
                                       uint32_t *callpc, uint32_t **io_pc,
                                       BenderNativeStep *out_step) {
#ifdef BENDER_NATIVE_EXECUTORS
    BenderVM *vm = &bender_vm;
    uint32_t *npc = NULL;
    /* The caller's verdict and caches date from its entry; nothing has run
     * since, so these are the epochs they were proven at. */
    uint64_t epoch = vm->native_epoch, code_epoch = vm->native_code_epoch;
    int r = bender_native_call_enter(f, callee, argc, callpc, &npc);
    if (r != 1) return r; /* EDGE_REFUSE or EDGE_INTERRUPT, nothing touched */
    *io_pc = npc;
    *out_step = BENDER_NATIVE_FRAME;
    /* Step 2: the trampoline's gate for the new current frame. */
    if (EDGE_UNLIKELY(!bender_native_direct_edges)) return EDGE_STOP;
    if (vm->native_edge_depth >= BENDER_NATIVE_EDGE_DEPTH) return EDGE_STOP;
    if (bender_native_private_enabled()) return EDGE_STOP;
    {
        int32_t cframe = f->frame;
        BenderFuncDef *cd = bender_stack_frame(f->data + cframe)->func->def;
        const BenderNativeCode *code = cd->native_code;
        BenderNativeStep step;
        if (NULL == code) return EDGE_STOP;
#ifdef BENDER_NATIVE_FIB_FRAME_SUPPORTED
        if (code == &bender_native_fib_frame_code) return EDGE_STOP;
#endif
        /* call_enter proved region entry at PC 0 and the verdict; only the
         * GC check it ran since could in principle have moved an epoch. */
        if (cd->native_verified != code || cd->native_verified_epoch != vm->native_epoch) return EDGE_STOP;
        vm->native_edge_depth++;
        step = code->execute(f, cd, &npc);
        vm->native_edge_depth--;
        *io_pc = npc;
        *out_step = step;
        /* Interrupted, or chained further down: the callee's frame (or a
         * deeper one) is current; the runner resumes there. */
        if (step != BENDER_NATIVE_VM) return EDGE_STOP;
        /* Stopped somewhere other than this callee's own frame (a deeper
         * direct edge stopped), or not at a return the native path owns:
         * the trampoline makes the same ret_pop attempt and the VM runs
         * the instruction. */
        if (f->frame != cframe) return EDGE_STOP;
        if (!bender_native_ret_pop_deferred(f, &npc)) return EDGE_STOP;
        /* Step 3: JOP_RETURN's GC check, the committed CALL still visible
         * to the collector, then the caller's resume PC. */
#ifdef BENDER_NATIVE_EDGE_RETURN_GC_HOOK
        BENDER_NATIVE_EDGE_RETURN_GC_HOOK(f, 0);
#endif
        bender_native_maybe_collect();
#ifdef BENDER_NATIVE_EDGE_RETURN_GC_HOOK
        BENDER_NATIVE_EDGE_RETURN_GC_HOOK(f, 1);
#endif
        if (!bender_native_defers_pc(f)) bender_fiber_frame(f)->pc = npc;
        *io_pc = npc;
        *out_step = BENDER_NATIVE_FRAME;
        /* Step 4: the caller's re-gate at the call PC + 1. Its verdict was
         * proven at native_epoch when it was entered; both epochs unchanged
         * keep that verdict and the caller's per-invocation caches valid. */
        if (vm->native_epoch != epoch || vm->native_code_epoch != code_epoch) return EDGE_STOP;
        {
            BenderFuncDef *d = bender_fiber_frame(f)->func->def;
            if (NULL == d->native_code ||
                    !bender_native_region_allowed(d->native_code, (uint32_t)(npc - d->bytecode)))
                return EDGE_STOP;
        }
        return EDGE_DONE;
    }
#else
    (void) f; (void) callee; (void) argc; (void) callpc; (void) io_pc; (void) out_step;
    return EDGE_REFUSE;
#endif
}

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

/* AI-authored extraction of native return handling from vm.c. The public
 * helper preserves its original saved-PC commit; the internal variant leaves
 * the caller at the call PC while the trampoline performs return collection. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "layout.h"
#include "superops.h"
#include "native_return.h"
#include "native_frame.h"
#endif

BENDER_HOT static int native_ret_pop_impl(BenderFiber *fiber, uint32_t **pc,
                                         int commit_saved_pc) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (!bender_vm.native_continuation) return 0;
    if (fiber->flags & BENDER_FIBER_BREAKPOINT) return 0;
    /* P10 Phase C: profiling no longer refuses here; the return is
     * recorded after the pop-store below. */
    {
        uint32_t word = **pc;
        Bender retval;
        if ((word & 0xFF) == JOP_RETURN) {
            retval = (fiber->data + fiber->frame)[(word >> 8) & 0xFFFFFF];
        } else if ((word & 0xFF) == JOP_RETURN_NIL) {
            retval = bender_wrap_nil();
        } else {
            return 0;
        }
        {
            Bender *s = fiber->data + fiber->frame;
            BenderStackFrame *frame = bender_stack_frame(s);
            /* Everything is decided BEFORE the pop, so a refusal leaves the
             * fiber untouched and JOP_RETURN performs the return itself.
             *
             * An ENTRANCE frame belongs to bender_call: returning from it is a
             * signal out of run_vm, not a frame pop. A TAILCALL frame's
             * caller word is a JOP_TAILCALL and its own caller frame is not
             * the one this return unwinds to. The root frame has no caller. */
            if (frame->flags & (BENDER_STACKFRAME_ENTRANCE | BENDER_STACKFRAME_TAILCALL)) return 0;
            if (fiber->frame == 0) return 0;
            /* prevframe 0 is "no caller frame": its header would sit at a
             * negative stack index. Valid frame bases are >= BENDER_FRAME_SIZE. */
            if (frame->prevframe < BENDER_FRAME_SIZE) return 0;
            {
                BenderStackFrame *cframe =
                    (BenderStackFrame *)(fiber->data + frame->prevframe - BENDER_FRAME_SIZE);
                uint32_t *cpc = cframe->pc;
                /* A C frame has no bytecode to resume into. */
                if (NULL == cframe->func || NULL == cpc) return 0;
                /* The caller's committed word decides the result slot. Refuse
                 * anything that is not a plain JOP_CALL -- a breakpoint bit,
                 * a resumed signal op, an unexpected shape: the VM owns it. */
                if ((*cpc & 0xFF) != JOP_CALL && !bender_superop_is_call_op(*cpc & 0xFF)) return 0;
                {
                    BenderFunction *retfunc = frame->func;
                    bender_fiber_popframe(fiber);
                    (fiber->data + fiber->frame)[(*cpc >> 8) & 0xFF] = retval;
                    /* P10 Phase C: record after the pop-store. */
                    if (NULL != bender_vm.profile_table && NULL != retfunc)
                        bender_profile_record_return(retfunc, retval);
                }
                if (commit_saved_pc) cframe->pc = cpc + 1;
                *pc = cpc + 1;
            }
        }
        bender_vm.native_returns++;
        return 1;
    }
#else
    (void) fiber;
    (void) pc;
    (void) commit_saved_pc;
    return 0;
#endif
}

BENDER_HOT BENDER_API int bender_native_ret_pop(BenderFiber *fiber, uint32_t **pc) {
    return native_ret_pop_impl(fiber, pc, 1);
}

BENDER_HOT int bender_native_ret_pop_deferred(BenderFiber *fiber, uint32_t **pc) {
    return native_ret_pop_impl(fiber, pc, 0);
}

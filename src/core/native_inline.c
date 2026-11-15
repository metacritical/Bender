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

/* AI-authored (S1-b): runtime support for call-tree inlining beyond S1-a.
 *
 * S1-a (src/core/vm.c, bender_native_inline_ok) lets an executor evaluate
 * one pure, identity-proven callee inline at a non-tail call site. S1-b
 * extends the generated inline bodies (tools/native-inline-tree.ben) with
 *   - nested pure Bender callees inside an inline body
 *     (bender_native_inline_nested_ok),
 *   - calls to link-installed Tier-A kernels
 *     (bender_native_linked_shim_ok), and
 *   - tail sites: a `tcall` whose callee is evaluated inline and whose
 *     result is returned from the executor's own frame exactly as the
 *     callee's JOP_RETURN would (bender_native_tail_return_ok /
 *     bender_native_tail_return).
 * Every check here is a refusal-only guard: a 0 leaves all state untouched
 * and the caller takes the ordinary VM path at the original PC. */

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "superops.h"
#endif

/* Run-time kill switch (BENDER_NATIVE_S1B=<mask>, read once by the VM with
 * the other native masks): bit 1 enables every S1-b inline site -- tail
 * sites, and ordinary sites whose bodies need nested/linked callees or the
 * extended pure ops (get, len, mktup). No other bit is used. */
BENDER_API int bender_native_s1b = 3;

/* Identity of a callee called from INSIDE an inline body: the same proof
 * as bender_native_inline_ok, minus the fiber checks, which the outermost
 * site already made with the whole tree's frame headroom. */
BENDER_API int bender_native_inline_nested_ok(Bender callee, const BenderNativeCode *code,
                                              int32_t argc) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (bender_native_force_deopt) return 0;
    if (!bender_checktype(callee, BENDER_FUNCTION)) return 0;
    BenderFunction *fn = bender_unwrap_function(callee);
    BenderFuncDef *def = fn->def;
    if (NULL == def || def->native_code != code) return 0;
    if (fn->gc.flags & BENDER_FUNCFLAG_TRACE) return 0;
    if (NULL != bender_vm.profile_table) return 0;
    if (def->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NEEDSENV |
                      BENDER_FUNCDEF_FLAG_STRUCTARG | BENDER_FUNCDEF_FLAG_NAMEDARGS)) return 0;
    if (def->environments_length != 0) return 0;
    if (argc != def->arity || argc < def->min_arity || argc > def->max_arity) return 0;
    if (def->native_verified != code || def->native_inline_epoch == 0 ||
            def->native_inline_epoch != bender_vm.native_code_epoch + 1) {
        if (!bender_native_revalidate(def) || def->native_verified != code) return 0;
        def->native_inline_epoch = bender_vm.native_code_epoch + 1;
    }
    return 1;
#else
    (void) callee; (void) code; (void) argc;
    return 0;
#endif
}

/* 1 when `callee` is exactly a bender_native_link_install shim whose
 * wrapper is `wrapper`, called with its own arity: then JOP_CALL takes its
 * FFI-alias fast path (vm.c: FFI_ALIAS flag, no profile, not traced, argc
 * == arity, one cfunction constant) and calls `wrapper` directly with a
 * single poll -- the call's own. The caller has proven the arguments are
 * numbers, for which a linked wrapper is exactly its kernel. */
BENDER_API int bender_native_linked_shim_ok(Bender callee, BenderCFunction wrapper, int32_t argc) {
    if (bender_native_force_deopt) return 0;
    if (!bender_checktype(callee, BENDER_FUNCTION)) return 0;
    BenderFunction *fn = bender_unwrap_function(callee);
    BenderFuncDef *def = fn->def;
    if (NULL == def || !(def->flags & BENDER_FUNCDEF_FLAG_FFI_ALIAS)) return 0;
    if (NULL != bender_vm.profile_table) return 0;
    if (fn->gc.flags & BENDER_FUNCFLAG_TRACE) return 0;
    if (def->arity != argc || def->constants_length != 1) return 0;
    if (!bender_checktype(def->constants[0], BENDER_CFUNCTION)) return 0;
    return bender_unwrap_cfunction(def->constants[0]) == wrapper;
}

/* The caller frame a tail return would resume, or NULL. Exactly the
 * refusal set of bender_native_ret_pop (vm.c): the native-continuation
 * switch off, a breakpoint, an active
 * profile (bender_profile_return must run), an ENTRANCE frame (its return
 * is a signal out of run_vm), a TAILCALL frame, the root frame, a C caller
 * frame, and a caller whose committed word is not a call. */
static uint32_t *tail_return_cpc(BenderFiber *f) {
    /* BENDER_NATIVE_NO_CONTINUATION stops every native frame crossing. */
    if (!bender_vm.native_continuation) return NULL;
    if (f->flags & BENDER_FIBER_BREAKPOINT) return NULL;
    if (NULL != bender_vm.profile_table) return NULL;
    if (f->frame == 0) return NULL;
    BenderStackFrame *frame = bender_stack_frame(f->data + f->frame);
    if (frame->flags & (BENDER_STACKFRAME_ENTRANCE | BENDER_STACKFRAME_TAILCALL)) return NULL;
    if (frame->prevframe < BENDER_FRAME_SIZE) return NULL;
    BenderStackFrame *cframe = (BenderStackFrame *)(f->data + frame->prevframe - BENDER_FRAME_SIZE);
    uint32_t *cpc = cframe->pc;
    if (NULL == cframe->func || NULL == cpc) return NULL;
    if ((*cpc & 0xFF) != JOP_CALL && !bender_superop_is_call_op(*cpc & 0xFF)) return NULL;
    return cpc;
}

BENDER_API int bender_native_tail_return_ok(BenderFiber *f) {
    if (bender_native_force_deopt) return 0;
    return NULL != tail_return_cpc(f);
}

/* Return `value` from the current frame, exactly as JOP_RETURN of the
 * tail-called callee would: (the tail call replaced this frame, so the
 * callee's return pops it) pop the frame, store into the caller's call
 * destination, resume after the call word, then JOP_RETURN's GC check --
 * after the store, so `value` is rooted by the caller's frame. Only valid
 * after bender_native_tail_return_ok with nothing changed since. */
BENDER_API void bender_native_tail_return(BenderFiber *f, Bender value, uint32_t **pc) {
    uint32_t *cpc = tail_return_cpc(f);
    BenderStackFrame *frame = bender_stack_frame(f->data + f->frame);
    BenderStackFrame *cframe = (BenderStackFrame *)(f->data + frame->prevframe - BENDER_FRAME_SIZE);
    bender_fiber_popframe(f);
    (f->data + f->frame)[(*cpc >> 8) & 0xFF] = value;
    cframe->pc = cpc + 1;
    *pc = cpc + 1;
    bender_native_maybe_collect();
}

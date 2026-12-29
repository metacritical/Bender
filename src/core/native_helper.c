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

/* AI-authored (Phase 3b): runtime guards for statically resolved helper
 * calls from native executors (tools/native-helper.ben).
 *
 * callgraph resolves a call site of an executor to a unit definition; the
 * generator translates that callee (and the helpers it calls) into a pure C
 * body. Static resolution only chooses WHICH body is tried. Every call
 * proves the live callee at run time, exactly like an S1-a inline site
 * (vm.c bender_native_inline_ok): the callee is a Bender function whose
 * definition carries the expected descriptor (attached by exact structural
 * match: every bytecode word, primitive constants, arity, flags), proven at
 * the current code-mutation epoch, not traced, no profile recorded. Unlike
 * S1-a, closures are allowed: the body reads the live closure's upvalues
 * with the VM's own JOP_LOAD_UPVALUE checks, so a rebinding of a captured
 * name is seen by the next call. A refusal (0) touches nothing and the
 * executor performs the ordinary call at the original PC.
 *
 * Poll accounting: the body charges one poll per call it evaluates and per
 * taken backward jump, which is what the VM would charge; it refuses (a
 * deopt, before any effect) as soon as the count would exceed the budget
 * (bender_native_helper_budget, bender-native-helper.h), so no interrupt point can be
 * hidden inside a body.
 *
 * Stack headroom (the frames the VM would push) and the trace flag are
 * checked inline at the site; the profiler, breakpoints and the epoch can
 * only change while Bender code runs, never inside one executor invocation,
 * which is why the site may cache a proven definition for the invocation. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#endif
#include <bender-native-helper.h>

#ifdef BENDER_NATIVE_EXECUTORS
#if defined(__GNUC__) || defined(__clang__)
__attribute__((always_inline))
#endif
static inline int helper_identity(BenderFunction *fn, const BenderNativeCode *code, int32_t argc) {
    BenderFuncDef *def = fn->def;
    if (NULL == def) return 0;
    if (def->native_code != code) {
        /* The callee may never have reached a VM attach point (it is only
         * ever called from native code): try the lazy attachment once per
         * registry generation, as the VM would at frame entry. */
        if (NULL != def->native_code) return 0;
        if (!bender_native_registry_count() ||
                def->native_attach_gen == bender_native_registry_generation()) return 0;
        bender_native_try_attach(def);
        if (def->native_code != code) return 0;
    }
    if (fn->gc.flags & BENDER_FUNCFLAG_TRACE) return 0;
    if (NULL != bender_vm.profile_table) return 0;
    if (def->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NEEDSENV |
                      BENDER_FUNCDEF_FLAG_STRUCTARG | BENDER_FUNCDEF_FLAG_NAMEDARGS)) return 0;
    if (argc != def->arity || argc != def->min_arity || argc != def->max_arity) return 0;
    if (def->native_verified != code || def->native_inline_epoch == 0 ||
            def->native_inline_epoch != bender_vm.native_code_epoch + 1) {
        if (!bender_native_revalidate(def) || def->native_verified != code) return 0;
        def->native_inline_epoch = bender_vm.native_code_epoch + 1;
    }
    return 1;
}
#endif

BENDER_API int32_t bender_native_poll_budget(void) {
#ifdef BENDER_NO_INTERPRETER_INTERRUPT
    return INT32_MAX;
#else
    BenderVM *vm = &bender_vm;
    if (bender_atomic_load_relaxed(&vm->auto_suspend)) return 0;
    if (!vm->quantum) return INT32_MAX;
    /* bender_native_poll_room(n) is quantum_remaining > n. */
    return vm->quantum_remaining > 1 ? vm->quantum_remaining - 1 : 0;
#endif
}

BENDER_API int bender_native_suspend_pending(void) {
#ifdef BENDER_NO_INTERPRETER_INTERRUPT
    return 0;
#else
    return 0 != bender_atomic_load_relaxed(&bender_vm.auto_suspend);
#endif
}

BENDER_API int bender_native_helper_prove(BenderFiber *fiber, Bender callee,
        const BenderNativeCode *code, int32_t argc, BenderNativeHelperGate *gate) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (bender_native_force_deopt) return 0;
    if (!bender_checktype(callee, BENDER_FUNCTION)) return 0;
    if (fiber->flags & BENDER_FIBER_BREAKPOINT) return 0;
    if (!helper_identity(bender_unwrap_function(callee), code, argc)) return 0;
    /* A zero view (unsupported here) makes the inline budget and charge fall
     * back to the runtime calls. */
    gate->view.auto_suspend = NULL;
    gate->view.quantum = NULL;
    gate->view.remaining = NULL;
    (void) bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, (uint32_t) sizeof(gate->view),
                                   &gate->view);
    gate->epoch1 = bender_vm.native_code_epoch + 1;
    return 1;
#else
    (void) fiber; (void) callee; (void) code; (void) argc; (void) gate;
    return 0;
#endif
}

BENDER_API int bender_native_helper_nested_ok(Bender callee, const BenderNativeCode *code,
        int32_t argc) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (bender_native_force_deopt) return 0;
    if (!bender_checktype(callee, BENDER_FUNCTION)) return 0;
    return helper_identity(bender_unwrap_function(callee), code, argc);
#else
    (void) callee; (void) code; (void) argc;
    return 0;
#endif
}

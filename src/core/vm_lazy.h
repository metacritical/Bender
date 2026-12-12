/* AI-authored: interpreter hooks that realize lazy-seq elements by calling
 * the puller (lazyseq_pull.c) in place of the current instruction. Included
 * by vm.c only; uses run_vm's registers (fiber, func, pc, stack).
 *
 * The instruction's pc is committed, so the puller frame returns into the
 * instruction's destination slot A and execution continues after it,
 * exactly as for a JOP_CALL. The hooks sit on paths a non-lazy value never
 * takes: the abstract-type branch of the read instructions, and behind
 * JOP_NEXT's sentinel test (one fixed pointer value that no `next` method
 * returns). Each hook is one out-of-line call (bender_lazyseq_vm_push,
 * which pushes the puller's arguments when a step is due) and a jump to the
 * single shared VM_LAZY_ENTER block, so run_vm's hot code is not disturbed.
 * When arguments are already being pushed for a call (stacktop !=
 * stackstart) the request is answered from C instead.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_VM_LAZY_H
#define BENDER_VM_LAZY_H

#ifndef BENDER_AMALG
#include "lazyseq.h"
#endif

/* JOP_GET / JOP_IN and the index forms, after their abstract fast read. */
#define vm_lazy_read(DS, KEY, MODE) do { \
    if (BENDER_UNLIKELY(bender_checktype((DS), BENDER_ABSTRACT))) { \
        vm_commit(); \
        if (bender_lazyseq_vm_push(fiber, (DS), (KEY), (MODE))) goto label_vm_lazy_enter; \
    } \
} while (0)

/* JOP_NEXT after bender_next_impl returned TEMP (pc committed). */
#define vm_lazy_next(TEMP) do { \
    if (BENDER_UNLIKELY(bender_lazyseq_sentinel_p(TEMP))) { \
        if (bender_lazyseq_vm_push(fiber, stack[B], stack[C], BENDER_LAZY_NEXT)) goto label_vm_lazy_enter; \
        (TEMP) = bender_next(stack[B], stack[C]); \
        stack = fiber->data + fiber->frame; \
    } \
} while (0)

/* The one place run_vm enters the puller, with its arguments pushed. */
#define VM_LAZY_ENTER \
    label_vm_lazy_enter: { \
        func = bender_lazyseq_puller(); \
        if (bender_fiber_funcframe(fiber, func)) vm_throw("lazy-seq/pull frame"); \
        bender_lazyseq_begin_frame(fiber); \
        stack = fiber->data + fiber->frame; \
        pc = func->def->bytecode; \
        vm_checkgc_next(); \
    }

#endif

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

/* AI-authored (bytecode increment 2): interpreter handlers of the
 * one-argument call superinstructions JOP_CALL_K / JOP_CALL_I / JOP_CALL_1.
 * See docs/internals/bytecode-inc2-superops.md.
 *
 * The handlers must run inside run_vm (they use its registers and the
 * vm_* macros), so they are written as macros that vm.c expands exactly
 * once: BENDER_VM_SUPEROPS() among the opcode handlers and
 * BENDER_VM_SUPEROP_CALL_ENTRY(callee) inside JOP_CALL. Being a header,
 * this file reaches the amalgamation through the local-header list.
 *
 * Semantics: each op is exactly `ld* T K; push T; call A B` without the
 * write of the temp T.
 *   1. The argument is materialized first, as the load would (callk keeps
 *      ldc's "invalid constant" check, before any poll).
 *   2. JOP_CALL's prologue: the native-stack overflow check and the single
 *      quantum poll. An interrupt here re-executes the whole op on resume;
 *      nothing has been pushed yet, so the argument is pushed once.
 *   3. Container fast path -- the callee is a TABLE, STRUCT, ARRAY, TUPLE,
 *      STRING or BUFFER (or, for CALL_K and CALL_1, a record whose field
 *      read hits record_fast.h's probe), no argument is pending (stacktop == stackstart) and
 *      the one push would not exceed maxstack. This is exactly JOP_CALL's
 *      non-function branch with argc == 1: receiver profile at this PC,
 *      commit, the callable-array in-range read, else bender_in(callee,
 *      key); no GC check (JOP_CALL's container path has none either).
 *   4. Everything else (functions, cfunctions, keywords, symbols, abstract
 *      types, other values, pending arguments, a push that would overflow):
 *      push the argument and continue in JOP_CALL right after its poll, so
 *      frames, errors, error PCs, traces, profiling and call edges are the
 *      ordinary ones at this PC. */

#ifndef BENDER_VM_SUPEROPS_H_defined
#define BENDER_VM_SUPEROPS_H_defined

#ifndef BENDER_AMALG
#include "superops.h"
#endif

/* Types JOP_CALL hands to bender_method_invoke's container branch without
 * any method lookup. Abstract types are excluded: an abstract with a `call`
 * hook receives argv, so it always takes the ordinary path. */
#define BENDER_SUPEROP_CONTAINER_TYPES (BENDER_TFLAG_TABLE | BENDER_TFLAG_STRUCT | \
        BENDER_TFLAG_ARRAY | BENDER_TFLAG_TUPLE | BENDER_TFLAG_STRING | BENDER_TFLAG_BUFFER)

/* Placed in JOP_CALL right after its poll; the only entry is the goto from
 * vm_superop_call below. pc still points at the superinstruction, whose A
 * field is the destination exactly like JOP_CALL's. vm_superop_call uses
 * plain braces, not do/while: in the switch-based dispatch vm_next() is a
 * `continue`. */
#define BENDER_VM_SUPEROP_CALL_ENTRY(callee) \
    if (0) { \
    label_vm_superop_call: \
        (callee) = stack[B]; \
    }

/* AI-authored (records step 7): with REC set (CALL_K, CALL_1), a record
 * callee is also taken here when bender_record_fast_call hits: the field
 * read JOP_CALL's abstract branch would make through the record's `call`
 * hook (record_call with argc == 1), with the same receiver profile. A
 * miss (unknown field, non-record abstract, a 64-bit field past 2^53)
 * changes nothing and takes the ordinary path below. CALL_I passes 0: an
 * integer key never names a field. */
#define BENDER_SUPEROP_RECORD_TYPES (BENDER_SUPEROP_CONTAINER_TYPES | BENDER_TFLAG_ABSTRACT)

#define vm_superop_call(KEY, REC) { \
    Bender sup_key_ = (KEY); \
    vm_maybe_overflow(); \
    vm_maybe_auto_suspend(1); \
    Bender sup_callee_ = stack[B]; \
    Bender sup_ret_; \
    if (bender_checktypes(sup_callee_, (REC) ? BENDER_SUPEROP_RECORD_TYPES \
                                             : BENDER_SUPEROP_CONTAINER_TYPES) && \
            fiber->stacktop == fiber->stackstart && \
            fiber->stacktop < fiber->maxstack && \
            (!(REC) || !bender_checktype(sup_callee_, BENDER_ABSTRACT) || \
             bender_record_fast_call(sup_callee_, sup_key_, &sup_ret_))) { \
        vm_profile_receiver(sup_callee_); \
        vm_commit(); \
        if ((REC) && bender_checktype(sup_callee_, BENDER_ABSTRACT)) { \
            /* sup_ret_ is the record field */ \
        } else if (bender_checktype(sup_callee_, BENDER_ARRAY) && bender_checkint(sup_key_)) { \
            int32_t sup_index_ = bender_unwrap_integer(sup_key_); \
            BenderArray *sup_array_ = bender_unwrap_array(sup_callee_); \
            sup_ret_ = (sup_index_ >= 0 && sup_index_ < sup_array_->count) \
                       ? sup_array_->data[sup_index_] \
                       : bender_in(sup_callee_, sup_key_); \
        } else { \
            sup_ret_ = bender_in(sup_callee_, sup_key_); \
        } \
        stack = fiber->data + fiber->frame; \
        stack[A] = sup_ret_; \
        vm_pcnext(); \
    } \
    bender_fiber_push(fiber, sup_key_); \
    stack = fiber->data + fiber->frame; \
    goto label_vm_superop_call; \
}

#define BENDER_VM_SUPEROPS() \
    VM_OP(JOP_CALL_K) { \
        if (BENDER_UNLIKELY((int32_t) C >= func->def->constants_length)) \
            vm_throw("invalid constant"); \
        vm_superop_call(func->def->constants[C], 1); \
    } \
    VM_OP(JOP_CALL_I) \
    vm_superop_call(bender_wrap_integer((int32_t) CU), 0); \
    VM_OP(JOP_CALL_1) \
    vm_superop_call(stack[C], 1);

#endif

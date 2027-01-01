/* Probe an existing string key using the bytes of a temporary slice.
 * Refusal leaves both CALLs and their polls to the ordinary executor.
 * AI-authored by OpenAI GPT-6.3 Astra. SPDX-License-Identifier: MIT */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "gc.h"
#include "gc_charge.h"
#include "native_registry_internal.h"
#include "native_fill_primitive.h"
#include "native_slice_hit.h"
#endif

extern Bender cfun_string_slice(int32_t, Bender *);

BENDER_API BenderKV *bender_native_slice_hit(BenderFiber *f, Bender slice, Bender table,
        Bender update, const BenderNativeCode *code, uintptr_t sp) {
#if defined(BENDER_NATIVE_LINKED_PRIMS) && !defined(BENDER_NATIVE_RETIRE_CENSUS) && \
        !defined(BENDER_ALLOC_COUNT)
    if (!bender_checktype(slice, BENDER_CFUNCTION) ||
            bender_unwrap_cfunction(slice) != cfun_string_slice ||
            !bender_checktype(table, BENDER_TABLE) || f->stacktop - f->stackstart != 3 ||
            (int64_t) f->stacktop + BENDER_FRAME_SIZE > f->capacity) return NULL;
    BenderTable *t = bender_unwrap_table(table);
    if (!bender_table_plain_own(t)) return NULL;
    const Bender *args = f->data + f->stackstart;
    if (!bender_checktype(args[0], BENDER_STRING) ||
            !bender_checkint(args[1]) || !bender_checkint(args[2])) return NULL;
    BenderString text = bender_unwrap_string(args[0]);
    int32_t start = bender_unwrap_integer(args[1]);
    int32_t end = bender_unwrap_integer(args[2]);
    if (start < 0 || end <= start || end > bender_string_length(text) ||
            end - start > 256) return NULL;

    /* The CALL, PUSH2, CALL and frame transitions are unobservable only
     * with room for both frames and all intervening GC gates. The branch
     * reservation covers more than one charged birth of this size. */
    /* An ordinary boxed executor can run before the first light-frame
     * entry refreshes native_calls_ok. Check its live inputs here; the
     * array-write gate independently excludes activation-v2 observers. */
    if (!bender_vm.native_gate || !bender_vm.native_continuation ||
            bender_vm.native_traced || bender_vm.native_code_mutated || bender_native_work_counting ||
            (bender_vm.sandbox_flags & ~(uint32_t) BENDER_SANDBOX_FFI_JIT) ||
            (bender_fiber_frame(f)->func->gc.flags & BENDER_FUNCFLAG_TRACE) ||
            !bender_native_array_write_ok(f, update, code, 2, sp) ||
            !bender_native_branch_room(f)) return NULL;
    return bender_string_window_hit(t, text + start, end - start);
#else
    (void)f; (void)slice; (void)table; (void)update; (void)code; (void)sp;
    return NULL;
#endif
}

BENDER_API void bender_native_slice_commit(BenderKV *hit, Bender number) {
    /* No key store on an existing-key PUT. The original key stays rooted
     * by the strong table. Replacing a number with a number adds no edge;
     * the entry gate excludes runtimes that observe immediate barriers. */
    size_t length = (size_t) bender_string_length(bender_unwrap_string(hit->key));
    bender_gc_charge_birth(sizeof(BenderStringHead) + length + 1);
    hit->value = number;
}

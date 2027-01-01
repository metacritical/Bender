/* Admit one frameless captured call. The caller separately guards all
 * live numbers and reserves the CALL poll before any visible effect.
 * AI-authored by OpenAI GPT-6.3 Astra. SPDX-License-Identifier: MIT */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "native_frame.h"
#include "native_captured_state.h"
#endif
#include <bender-native-helper.h>
#include <bender-native-inline.h>

/* A successful frameless edge replaces one interpreted call. Charge the
 * edge and its poll together after all speculative guards have passed. */
BENDER_API int bender_native_state_commit(void) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (!bender_native_poll_room(1)) return 0;
    bender_native_poll_consume(1);
    bender_vm.native_continuations++;
    return 1;
#else
    return 0;
#endif
}

BENDER_API Bender *bender_native_state_call(BenderFiber *f, Bender callee,
        const BenderNativeCode *code, int32_t last_slot, uintptr_t sp) {
#if defined(BENDER_NATIVE_EXECUTORS) && !BENDER_NATIVE_DIVIDE_AVAILABLE && \
    !defined(BENDER_NATIVE_RETIRE_CENSUS) && !defined(BENDER_ALLOC_COUNT)
    if (!(bender_native_s1a & 1) || !f || !code ||
            code->frame_contract != (BENDER_NATIVE_CAPTURED_NUMERIC | BENDER_NATIVE_DEFER_PC) ||
            !bender_checktype(callee, BENDER_FUNCTION) || !bender_native_array_elision_ok() ||
            !bender_native_machine_stack_room(f, sp, 32u * 1024u)) return NULL;
    BenderFunction *fn = bender_unwrap_function(callee);
    BenderFuncDef *d = fn->def;
    /* Cold callees take the ordinary ladder, which owns registry lookup.
     * Never trigger lazy attachment or bytecode verification in this gate. */
    if (!d || d->native_code != code || d->native_verified != code ||
            d->environments_length != 1 || !d->environments || d->environments[0] != -1 ||
            (d->flags & (BENDER_FUNCDEF_FLAG_FFI_ALIAS | BENDER_FUNCDEF_FLAG_FFI_ALIAS_DECL |
                         BENDER_FUNCDEF_FLAG_TAG))) return NULL;
    bender_native_calls_refresh();
    if (!bender_native_leaf_frame_room(f, code->slotcount) ||
            (d->native_verified_epoch != bender_vm.native_epoch && !bender_native_revalidate(d)) ||
            !bender_native_helper_nested_ok(callee, code, 0)) return NULL;
    return bender_native_capture_storage(f, fn->envs[0], last_slot);
#else
    (void)f; (void)callee; (void)code; (void)last_slot; (void)sp;
    return NULL;
#endif
}

/* The outer call already has two VM arguments. Prove both live definitions
 * without attaching new code or allowing either environment to point into
 * the virtual frames. Include the indexed tail argument and the temporary
 * C frame used by a unary primitive in the headroom bound.
 * AI-authored by OpenAI GPT-6.3 Astra. */
BENDER_API Bender *bender_native_state_chain(BenderFiber *f, Bender outer,
        const BenderNativeCode *parent, int32_t binding,
        const BenderNativeCode *leaf, int32_t last_slot, uintptr_t sp) {
#if defined(BENDER_NATIVE_EXECUTORS) && !BENDER_NATIVE_DIVIDE_AVAILABLE && \
    !defined(BENDER_NATIVE_RETIRE_CENSUS) && !defined(BENDER_ALLOC_COUNT)
    if (!(bender_native_s1a & 1) || !(bender_native_s1b & 1) || !f ||
            !parent || !leaf || parent->frame_contract != BENDER_NATIVE_CAPTURE_READ ||
            leaf->frame_contract != (BENDER_NATIVE_CAPTURED_NUMERIC | BENDER_NATIVE_DEFER_PC) ||
            (uint32_t)parent->slotcount > 32 || (uint32_t)leaf->slotcount > 32 ||
            !bender_native_array_elision_ok() || !bender_native_machine_stack_room(f, sp, 32768) ||
            !bender_native_region_allowed(parent, 0) || !bender_native_region_allowed(leaf, 0))
        return NULL;
    bender_native_calls_refresh();
    /* The two existing arguments become the first two parent slots.
     * call_frame_room already charges one header above stacktop. The
     * leaf frame also covers a one-argument primitive's temporary frame. */
    if (parent->slotcount < 3 || leaf->slotcount < 1 ||
            !bender_native_call_frame_room(f,
                parent->slotcount - 2 + leaf->slotcount + BENDER_FRAME_SIZE, 2)) return NULL;
    Bender current = outer;
    for (int i = 0; i < 2; ++i) {
        const BenderNativeCode *code = i ? leaf : parent;
        if (!bender_checktype(current, BENDER_FUNCTION)) return NULL;
        BenderFunction *fn = bender_unwrap_function(current);
        BenderFuncDef *d = fn->def;
        if (!d || d->native_code != code || d->native_verified != code ||
                d->environments_length != 1 || !d->environments || d->environments[0] != -1 ||
                (d->flags & (BENDER_FUNCDEF_FLAG_FFI_ALIAS | BENDER_FUNCDEF_FLAG_FFI_ALIAS_DECL |
                             BENDER_FUNCDEF_FLAG_TAG)) ||
                (d->native_verified_epoch != bender_vm.native_epoch && !bender_native_revalidate(d)) ||
                !bender_native_helper_nested_ok(current, code, i ? 0 : 2)) return NULL;
        Bender *env = bender_native_capture_storage(f, fn->envs[0], i ? last_slot : binding);
        if (!env || i) return env;
        current = env[binding];
    }
#else
    (void)f; (void)outer; (void)parent; (void)binding;
    (void)leaf; (void)last_slot; (void)sp;
#endif
    return NULL;
}

BENDER_API int bender_native_state_chain_commit(int32_t ticks, unsigned pairs) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (!pairs || pairs > 64 || ticks < 3 * (int32_t)pairs || ticks > 8192 ||
            !bender_native_poll_room(ticks)) return 0;
    bender_native_poll_consume(ticks);
    bender_vm.native_continuations += 2 * pairs;
    return 1;
#else
    (void)ticks; (void)pairs;
    return 0;
#endif
}

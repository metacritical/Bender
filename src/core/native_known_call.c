/* AI-authored opt-in known registered executor transition. Core call effects
 * stay in bender_native_call_enter; all gates here precede its one poll. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "compile.h"
#endif
#include <bender-native-known-call.h>
int bender_native_captured_call_enter(BenderFiber *,Bender,int32_t,uint32_t *,uint32_t **);

int bender_native_known_call_enter(BenderFiber *fiber, BenderFuncDef *caller,
        Bender callee, int32_t argc, int32_t proved_argc,
        uint32_t *callpc, uint32_t **out_pc) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (!fiber || !caller || !callpc || !out_pc || !bender_vm.native_continuation)
        return 0;
    /* P10 Phase C: profiling no longer refuses here; the delegated
     * bender_native_call_enter records the call after its push. */
    if (fiber->flags & BENDER_FIBER_BREAKPOINT)
        return 0;
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    if (!frame->func || frame->func->def != caller) return 0;
    /* Avoid pointer subtraction until membership in this definition is known.
     * Active bytecode allocation has immutable extent under executor ABI. */
    uintptr_t address = (uintptr_t)callpc, base = (uintptr_t)caller->bytecode;
    if (address < base || (address-base) % sizeof(uint32_t) ||
            (address-base)/sizeof(uint32_t) >= (uint32_t)caller->bytecode_length)
        return 0;
    uint32_t callee_slot = (*callpc >> 16) & 0xFFFF;
    if ((*callpc & 0xFF) != JOP_CALL || callee_slot >= (uint32_t)caller->slotcount)
        return 0;
    Bender actual = (fiber->data + fiber->frame)[callee_slot];
    if (!bender_checktype(actual,BENDER_FUNCTION) ||
            !bender_checktype(callee,BENDER_FUNCTION) ||
            bender_unwrap_function(actual) != bender_unwrap_function(callee))
        return 0;
    if (argc != fiber->stacktop-fiber->stackstart || argc != proved_argc || argc < 0)
        return 0;
    if (!bender_checktype(callee,BENDER_FUNCTION)) return 0;
    BenderFunction *function = bender_unwrap_function(callee);
    BenderFuncDef *def = function->def;
    uint32_t call_index = (uint32_t)((address-base)/sizeof(uint32_t));
    const BenderNativeCode *caller_code = caller->native_code;
    int captured_site = bender_vm.native_main_region && caller_code &&
        caller_code->shift_boundary_contract && caller_code->known_capture_mask &&
        caller_code->length == caller->bytecode_length &&
        (call_index >> 6) < (uint32_t)caller_code->region_mask_words &&
        bender_native_region_allowed(caller_code,(int32_t)call_index) &&
        (caller_code->known_capture_mask[call_index >> 6] & (UINT64_C(1) << (call_index & 63))) && proved_argc == 2;
    if (captured_site && (caller->native_verified != caller_code ||
            caller->native_verified_epoch != bender_vm.native_epoch) &&
            !bender_native_revalidate(caller)) return 0;
    if (function->gc.flags & BENDER_FUNCFLAG_TRACE ||
            (def->environments_length && !captured_site) ||
            def->arity != argc || def->min_arity != argc || def->max_arity != argc)
        return 0;
    uint32_t generation = bender_native_registry_generation();
    if (!def->native_code && def->native_attach_gen != generation)
        bender_native_try_attach(def);
    const BenderNativeCode *code = def->native_code;
    if (!code) return 0;
    /* Registry uniqueness is immutable only within one publication generation.
     * Keep proof on the GC-owned definition, never an unrooted site cache. */
    if (def->native_known_registry_gen != generation || def->native_known_code != code) {
        if (bender_native_unique_lookup(def) != code) return 0;
        def->native_known_code = code;
        def->native_known_registry_gen = generation;
    }
    if (!bender_native_region_allowed(code,0)) return 0;
    if ((def->native_verified != code || def->native_verified_epoch != bender_vm.native_epoch) &&
            !bender_native_revalidate(def)) return 0;
#ifdef BENDER_NATIVE_KNOWN_WARM_HOOK
    BENDER_NATIVE_KNOWN_WARM_HOOK(def);
#endif
    int result = captured_site ?
        bender_native_captured_call_enter(fiber,callee,argc,callpc,out_pc) :
        bender_native_call_enter(fiber,callee,argc,callpc,out_pc);
    if (result == 1) bender_vm.native_known_calls++;
    return result;
#else
    (void)fiber;(void)caller;(void)callee;(void)argc;(void)proved_argc;
    (void)callpc;(void)out_pc;
    return 0;
#endif
}

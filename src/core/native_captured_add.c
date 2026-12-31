/* Check a unary closure's live instructions and its own detached environment
 * at the call, keeping no proof or pointer across calls. A poll refusal
 * leaves both source operands intact. AI-authored by OpenAI GPT-6.2 Astra. */
#ifndef BENDER_AMALG
#include <bender.h>
#include "fp_order.h"
#include "native_frame.h"
#endif
#include <math.h>

BENDER_API int bender_native_captured_add(BenderFiber *f, Bender callee, Bender arg, Bender *out) {
    if (!bender_checktype(callee, BENDER_FUNCTION) || !bender_checktype(arg, BENDER_NUMBER))
        return 0;
    BenderFunction *fn = bender_unwrap_function(callee);
    BenderFuncDef *d = fn->def;
    if (!d || d->bytecode_length != 3 || !d->bytecode || d->slotcount != 3 ||
            d->arity != 1 || d->min_arity != 1 || d->max_arity != 1 ||
            d->environments_length != 1 || !d->environments || d->environments[0] != -1 ||
            d->defs_length || d->constants_length || d->named_args_count || d->native_code ||
            (fn->gc.flags & BENDER_FUNCFLAG_TRACE) ||
            (d->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NEEDSENV |
                         BENDER_FUNCDEF_FLAG_STRUCTARG | BENDER_FUNCDEF_FLAG_NAMEDARGS |
                         BENDER_FUNCDEF_FLAG_FFI_ALIAS | BENDER_FUNCDEF_FLAG_FFI_ALIAS_DECL |
                         BENDER_FUNCDEF_FLAG_TAG)))
        return 0;
    /* LDU r1 env0 slot; ADD r2 r0 r1 (or r1 r0); RET r2. Compare the
     * full words including breakpoint bits, before accessing the captured slot. */
    uint32_t load = d->bytecode[0], op = d->bytecode[1];
    const uint32_t add = JOP_ADD | (2u << 8);
    if ((load & 0xFFFFFFu) != (JOP_LOAD_UPVALUE | (1u << 8)) ||
            (op != (add | (1u << 24)) && op != (add | (1u << 16))) ||
            d->bytecode[2] != (JOP_RETURN | (2u << 8)))
        return 0;
    BenderFuncEnv *env = fn->envs[0];
    int32_t slot = (int32_t)(load >> 24);
    if (!env || env->offset != 0 || slot >= env->length || !env->as.values) return 0;
    Bender value = env->as.values[slot];
    if (!bender_checktype(value, BENDER_NUMBER)) return 0;
    double x = bender_unwrap_number(arg), y = bender_unwrap_number(value);
    if (!isfinite(x) || !isfinite(y) || !bender_native_leaf_frame_room(f, 3)) return 0;
    if (bender_native_poll(1)) return 2;
    *out = bender_wrap_number(op == (add | (1u << 24)) ? BENDER_FP_ADD(x, y) : BENDER_FP_ADD(y, x));
    return 1;
}

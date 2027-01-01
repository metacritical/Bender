/* AI-authored exact admission for the bounded mutable captured-state leaf. */
#ifndef BENDER_AMALG
#include <bender.h>
#include <string.h>
#include "compile.h"
#include "gc.h"
#include "gc_fast.h"
#include "native_captured_state.h"
#endif

int bender_native_captured_state_matches(const BenderFuncDef *d, const BenderNativeCode *n) {
    static const uint32_t words[14] = {
        67108909, 33554733, 16777738, 50331949, 16908294, 16777517, 16777743,
        67109423, 65835, 67109677, 50397194, 16778029, 50331916, 259
    };
    if (!d || !n || !n->execute || !d->bytecode || !n->words ||
        d->bytecode_length != 14 || n->length != 14 ||
        d->slotcount != 4 || n->slotcount != 4 ||
        d->arity || d->min_arity || d->max_arity ||
        n->arity || n->min_arity || n->max_arity ||
        d->flags != 0x60dc0000 || n->flags != 0x60dc0000 ||
        d->constants_length || n->constants_length || d->defs_length ||
        d->named_args_count || d->environments_length != 1 ||
        !d->environments || d->environments[0] != -1 || !d->sourcemap ||
        !d->source || !d->name ||
        d->symbolmap_length < 0 || (d->symbolmap_length && !d->symbolmap) ||
        !n->region_mask || n->region_mask_words != 1 || n->region_mask[0] != 1 ||
        n->shift_boundary_contract || n->known_capture_mask ||
        memcmp(d->bytecode, words, sizeof words) ||
        memcmp(n->words, words, sizeof words)) return 0;
    return bender_verify_symbolmap(d) == 0;
}

/* Called after the registry compares the descriptor and live definition.
 * Only a single straight-line prefix may run natively; the first other word
 * is a pre-effect exit. Later words cannot be native entries in this contract. */
int bender_native_captured_numeric_matches(const BenderFuncDef *d, const BenderNativeCode *n) {
    if (n->frame_contract != (BENDER_NATIVE_CAPTURED_NUMERIC | BENDER_NATIVE_DEFER_PC) ||
            n->shift_boundary_contract || n->known_capture_mask ||
            n->region_mask_words != 1 || n->region_mask[0] != 1 ||
            n->length > 64 || n->slotcount <= 0 || n->slotcount > 32 ||
            n->min_arity != n->arity || n->max_arity != n->arity ||
            d->environments_length != 1 || !d->environments || d->environments[0] != -1)
        return 0;
    int has_math = 0, has_store = 0, boundary = 0;
    for (int32_t i = 0; i < n->length; ++i) {
        uint32_t word = n->words[i];
        if (word & 0x80u) return 0; /* breakpoint, even in the interpreted suffix */
        if (boundary) continue;
        switch (word & 0xFFu) {
            case JOP_SET_UPVALUE:
                has_store |= has_math;
                /* fall through */
            case JOP_LOAD_UPVALUE:
                if ((word >> 16) & 0xFFu) return 0;
                break;
            case JOP_LOAD_INTEGER: case JOP_MOVE_NEAR: case JOP_MOVE_FAR:
                break;
            case JOP_ADD: case JOP_ADD_NUM: case JOP_ADD_IMMEDIATE:
            case JOP_SUBTRACT: case JOP_SUBTRACT_NUM: case JOP_SUBTRACT_IMMEDIATE:
            case JOP_MULTIPLY: case JOP_MULTIPLY_NUM: case JOP_MULTIPLY_IMMEDIATE:
            case JOP_DIVIDE: case JOP_DIVIDE_NUM: case JOP_DIVIDE_IMMEDIATE:
            case JOP_REMAINDER:
                has_math = 1;
                break;
            default:
                boundary = 1;
                break;
        }
    }
    return boundary && has_math && has_store && bender_verify_symbolmap(d) == 0;
}

/* Borrow exactly the same slots as the VM, from this closure instance. A
 * pending/foreign frame cannot be borrowed without invoking VM behavior.
 * Only numbers are written; honor builds that require the VM barrier call
 * even for a numeric immediate by refusing before any environment access. */
Bender *bender_native_captured_values(BenderFiber *f, BenderFuncDef *d, int32_t last_slot) {
#if BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE || BENDER_NATIVE_DIVIDE_AVAILABLE
    (void)f;
    (void)d;
    (void)last_slot;
    return NULL;
#else
    if (!f || !d || d->environments_length != 1 || d->slotcount <= 0 || !f->data ||
            f->frame < BENDER_FRAME_SIZE || f->frame > f->capacity ||
            d->slotcount > f->capacity - f->frame) return NULL;
    Bender *stack = f->data + f->frame;
    BenderStackFrame *frame = (BenderStackFrame *)(stack - BENDER_FRAME_SIZE);
    if (!frame->func || frame->func->def != d) return NULL;
    return bender_native_capture_storage(f, frame->func->envs[0], last_slot);
#endif
}

/* The current frame and its header are never eligible as storage. Both
 * executors can borrow a live ancestor or detached, non-stack values.
 * AI-authored by OpenAI GPT-6.3 Astra. */
Bender *bender_native_capture_storage(BenderFiber *f, BenderFuncEnv *env, int32_t last_slot) {
    if (!f || !f->data || f->frame < BENDER_FRAME_SIZE || f->frame > f->capacity ||
            (size_t) f->capacity > SIZE_MAX / sizeof(Bender)) return NULL;
    BenderStackFrame *frame = (BenderStackFrame *)(f->data + f->frame - BENDER_FRAME_SIZE);
    if (!env || last_slot < 0 || env->length <= last_slot || env->offset < 0) return NULL;
    if (env->offset) {
        if (env->as.fiber != f || env->offset < BENDER_FRAME_SIZE ||
                env->offset > f->frame - BENDER_FRAME_SIZE ||
                env->length > f->frame - BENDER_FRAME_SIZE - env->offset) return NULL;
        for (int32_t pos = frame->prevframe; pos >= BENDER_FRAME_SIZE && pos < f->frame;) {
            BenderStackFrame *owner = (BenderStackFrame *)(f->data + pos - BENDER_FRAME_SIZE);
            if (pos == env->offset) {
                if (owner->env == env && owner->func && owner->func->def &&
                        owner->func->def->slotcount == env->length) return f->data + pos;
                return NULL;
            }
            if (owner->prevframe >= pos) break;
            pos = owner->prevframe;
        }
        return NULL;
    }
    Bender *values = env->as.values;
    if (!values || (size_t)env->length > SIZE_MAX / sizeof(Bender)) return NULL;
    uintptr_t vb = (uintptr_t)(void *)values, sb = (uintptr_t)(void *)f->data;
    size_t env_bytes = (size_t)env->length * sizeof(Bender);
    size_t stack_bytes = (size_t)f->capacity * sizeof(Bender);
    if (vb > UINTPTR_MAX - env_bytes || sb > UINTPTR_MAX - stack_bytes ||
            (vb < sb + stack_bytes && sb < vb + env_bytes)) return NULL;
    return values;
}

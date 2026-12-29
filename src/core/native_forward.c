/* AI-authored: exact child-aware admission and live borrowing for linked
 * AOT forwarding. CLOSURE and PUSH remain original VM instructions. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "compile.h"
#include "fiber.h"
#include "native_activation_v2.h"
#include "native_registry_internal.h"
#include "vm_gc_gate_impl.h"
#endif

#if defined(BENDER_NATIVE_EXECUTORS) && defined(BENDER_NANBOX_64)
/* The semantic planner proves operand/CFG correspondence. This independent
 * runtime allowlist bounds what a registered descriptor can bypass. */
static int native_forward_child_matches(BenderFuncDef *d,
                                        const BenderNativeForwardChild *child,
                                        int proved) {
    if (!d || !child || !child->words || !d->bytecode ||
            child->length < 1 || child->length > 64 ||
            child->arity < 0 || child->slotcount < child->arity || child->slotcount > 64 ||
            (child->flags & ~0x60dc0000) ||
            d->flags != child->flags || d->slotcount != child->slotcount ||
            d->arity != child->arity || d->min_arity != d->arity || d->max_arity != d->arity ||
            d->constants_length || d->environments_length || d->defs_length || d->named_args_count ||
            d->symbolmap_length < 0 || (d->symbolmap_length && !d->symbolmap) ||
            d->bytecode_length != child->length ||
            memcmp(d->bytecode, child->words, (size_t)child->length * sizeof(uint32_t)))
        return 0;
    /* The live shape and every word match a previously verified descriptor.
     * Debug metadata is definition-specific, including on a different child
     * with the same words. Never borrow a proof about its symbol map. */
    if (proved) return bender_verify_symbolmap(d) == 0;
    for (int32_t i = 0; i < child->length; i++) {
        switch (child->words[i] & 255u) {
            case JOP_RETURN:
            case JOP_LOAD_NIL: case JOP_LOAD_TRUE: case JOP_LOAD_FALSE:
            case JOP_LOAD_INTEGER:
            case JOP_MOVE_NEAR: case JOP_MOVE_FAR:
            case JOP_ADD: case JOP_ADD_IMMEDIATE:
            case JOP_SUBTRACT: case JOP_SUBTRACT_IMMEDIATE:
            case JOP_MULTIPLY: case JOP_MULTIPLY_IMMEDIATE:
            case JOP_DIVIDE: case JOP_DIVIDE_IMMEDIATE:
            case JOP_LESS_THAN: case JOP_LESS_THAN_IMMEDIATE:
            case JOP_GREATER_THAN: case JOP_GREATER_THAN_IMMEDIATE:
            case JOP_LESS_THAN_EQUAL: case JOP_GREATER_THAN_EQUAL:
            case JOP_EQUALS: case JOP_EQUALS_IMMEDIATE:
            case JOP_NOT_EQUALS: case JOP_NOT_EQUALS_IMMEDIATE:
            case JOP_JUMP: case JOP_JUMP_IF: case JOP_JUMP_IF_NOT:
                break;
            default: return 0;
        }
    }
    return bender_verify(d) == 0;
}

/* Used both for publication/attachment proof and for the pending live
 * arguments. Even a resumed or debug-edited frame must supply the same
 * boxed arguments the generated caller forwards, bit for bit. */
static int native_forward_pushes_match(const BenderNativeCode *code, int32_t argc,
                                       const Bender *slots, const Bender *args) {
    int32_t count = 0;
    for (int32_t i = 1; i < code->length - 1; i++) {
        uint32_t word = code->words[i];
        uint32_t sources[3];
        int32_t pushed;
        switch (word & 255u) {
            case JOP_PUSH:
                sources[0] = word >> 8;
                pushed = 1;
                break;
            case JOP_PUSH_2:
                sources[0] = (word >> 8) & 255u;
                sources[1] = word >> 16;
                pushed = 2;
                break;
            case JOP_PUSH_3:
                sources[0] = (word >> 8) & 255u;
                sources[1] = (word >> 16) & 255u;
                sources[2] = word >> 24;
                pushed = 3;
                break;
            default: return 0;
        }
        if (pushed > argc - count) return 0;
        for (int32_t j = 0; j < pushed; j++, count++) {
            uint32_t source = sources[j];
            if (source >= (uint32_t)code->arity) return 0;
            if (slots && bender_u64(slots[source]) != bender_u64(args[count])) return 0;
        }
    }
    return count == argc;
}

static int native_forward_shape(BenderFuncDef *d, const BenderNativeCode *code,
                                const BenderNativeForwardCode *proved) {
    if (!d || !code || !code->execute || !code->words || !d->bytecode ||
            code->frame_contract != (BENDER_NATIVE_FORWARD | BENDER_NATIVE_DEFER_PC) ||
            code->shift_boundary_contract || code->known_capture_mask || code->constants_length ||
            code->length < 2 || code->length > 64 || code->arity < 0 ||
            code->slotcount <= code->arity || code->slotcount > 64 ||
            !(code->flags & BENDER_FUNCDEF_FLAG_HASDEFS) || (code->flags & ~0x60fc0000) ||
            !code->region_mask || code->region_mask_words != 1 ||
            *code->region_mask != (UINT64_C(1) << (code->length - 1)) ||
            d->bytecode_length != code->length || d->slotcount != code->slotcount ||
            d->arity != code->arity || d->min_arity != d->arity || d->max_arity != d->arity ||
            d->min_arity != code->min_arity || d->max_arity != code->max_arity ||
            d->flags != code->flags || d->constants_length || d->environments_length ||
            d->named_args_count || d->defs_length != 1 || !d->defs ||
            memcmp(d->bytecode, code->words, (size_t)code->length * sizeof(uint32_t)))
        return 0;
    uint32_t closure = code->words[0];
    uint32_t slot = (closure >> 8) & 255u;
    if ((closure & 255u) != JOP_CLOSURE || closure >> 16 ||
            slot < (uint32_t)code->arity || slot >= (uint32_t)code->slotcount ||
            code->words[code->length - 1] != (JOP_TAILCALL | (slot << 8)))
        return 0;
    if (proved) return native_forward_child_matches(d->defs[0], &proved->child, 1);
    const BenderNativeForwardCode *forward = bender_native_forward_descriptor(d, code);
    return forward && native_forward_child_matches(d->defs[0], &forward->child, 0) &&
           native_forward_pushes_match(code, d->defs[0]->arity, NULL, NULL);
}

int bender_native_forward_matches(BenderFuncDef *d, const BenderNativeCode *code) {
    return native_forward_shape(d, code, NULL);
}

typedef struct {
    const BenderNativeForwardCode *descriptor;
    uint32_t unclaimed_generation; /* zero: no successful absence check */
} NativeForwardProof;

/* AI-authored: cache typed publication and static verification of an
 * immutable process-lifetime descriptor. A miss checks the typed registry
 * before treating the base code as the first member of a larger object.
 * Every use still matches the two live definitions. */
static NativeForwardProof *native_forward_live_proof(BenderFuncDef *d, const BenderNativeCode *code) {
    static BENDER_THREAD_LOCAL NativeForwardProof verified[4];
    static BENDER_THREAD_LOCAL unsigned next;
    for (unsigned i = 0; i < 4; i++) {
        NativeForwardProof *entry = verified + i;
        if (entry->descriptor && &entry->descriptor->code == code)
            return native_forward_shape(d, code, entry->descriptor) ? entry : NULL;
    }
    if (!bender_native_forward_matches(d, code)) return NULL;
    NativeForwardProof *entry = verified + (next++ & 3u);
    entry->descriptor = (const BenderNativeForwardCode *)code;
    entry->unclaimed_generation = 0;
    return entry;
}
#else
int bender_native_forward_matches(BenderFuncDef *d, const BenderNativeCode *code) {
    (void)d; (void)code;
    return 0;
}
#endif

BenderFunction *bender_native_forward_enter(BenderFiber *f, BenderFuncDef *d,
                                            const BenderNativeCode *code, const uint32_t *pc,
                                            uint32_t *generation) {
#if defined(BENDER_NATIVE_EXECUTORS) && defined(BENDER_NANBOX_64)
    if (!generation || !f || f != bender_vm.fiber || !d || !d->bytecode ||
            !code || d->native_code != code ||
            d->bytecode_length != code->length || code->length < 2 ||
            pc != d->bytecode + (code->length - 1) ||
            f->frame < BENDER_FRAME_SIZE || f->stack_overflowed || bender_vm.native_stepping ||
            NV2_FRAME_ENABLED() || !bender_native_tail_return_ok(f) || vm_gc_due_at(&bender_vm, f))
        return NULL;

    NativeForwardProof *proof = native_forward_live_proof(d, code);
    if (!proof) return NULL;

    Bender *slots = f->data + f->frame;
    const BenderStackFrame *frame = bender_stack_frame(slots);
    BenderFuncDef *child = d->defs[0];
    if (!frame->func || frame->func->def != d || frame->env ||
            (frame->func->gc.flags & BENDER_FUNCFLAG_TRACE) ||
            f->stackstart != (int64_t)f->frame + d->slotcount + BENDER_FRAME_SIZE ||
            f->stacktop != (int64_t)f->stackstart + child->arity ||
            f->stacktop > f->maxstack || f->stacktop > f->capacity ||
            (int64_t)f->frame + child->slotcount + BENDER_FRAME_SIZE > f->capacity)
        return NULL;
    Bender callee = slots[*pc >> 8];
    if (!bender_checktype(callee, BENDER_FUNCTION)) return NULL;
    BenderFunction *fn = bender_unwrap_function(callee);
    if (fn->def != child || (fn->gc.flags & BENDER_FUNCFLAG_TRACE) || child->native_code ||
            !native_forward_pushes_match(code, child->arity, slots, f->data + f->stackstart))
        return NULL;

    /* The exact live child match fixed every input to its registry key.
     * A successful locked absence check therefore applies to any matching
     * child at that generation. Publication advances the hint until it
     * saturates; a poisoned or saturated registry never grants a proof.
     * Preserve the original entry lock's publication ordering. A hint
     * alone can miss a cross-thread change before entry. The adapter
     * also checks for subsequent changes before committing. */
    uint32_t cached_generation = proof->unclaimed_generation;
    if (cached_generation && cached_generation == bender_native_registry_generation()) {
        *generation = cached_generation;
        return fn;
    }
    /* Leave any potential child executor to the VM's own attach probe. */
    if (!bender_native_child_unclaimed(child, generation)) {
        proof->unclaimed_generation = 0;
        return NULL;
    }
    proof->unclaimed_generation = *generation;
    return fn;
#else
    (void)f; (void)d; (void)code; (void)pc; (void)generation;
    return NULL;
#endif
}

int bender_native_forward_commit_ok(uint32_t generation) {
#if defined(BENDER_NATIVE_EXECUTORS) && defined(BENDER_NANBOX_64)
    /* A publication or V2 activation since the entry proof leaves the
     * still-unexecuted tail call, and its frame effects, to the interpreter. */
    return !NV2_FRAME_ENABLED() && generation == bender_native_registry_generation_hint();
#else
    (void)generation;
    return 0;
#endif
}

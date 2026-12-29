/* AI-authored optional private numeric-call protocol. Boxed fiber state is
 * authoritative; the automatic scalar packet is invalidated at every failed
 * proof. Static sidecars never retain functions, definitions or stack data. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include <bender-native-private.h>
#include "state.h"
#include "fiber.h"
#include "compile.h"
#endif
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Compile-only collection-boundary observation; absent in normal builds. */
#ifndef BENDER_NATIVE_PRIVATE_GATE_HOOK
#define BENDER_PRIVATE_GATE_DEFAULTED
#define BENDER_NATIVE_PRIVATE_GATE_HOOK(fiber, stage, phase) ((void)0)
#endif

#ifdef BENDER_NATIVE_EXECUTORS
#define PRIVATE_LIMIT 64
static BENDER_THREAD_LOCAL const BenderNativePrivateSpec *private_specs[PRIVATE_LIMIT];
static BENDER_THREAD_LOCAL unsigned char private_poison[PRIVATE_LIMIT];
static BENDER_THREAD_LOCAL uint32_t private_count;
static BENDER_THREAD_LOCAL int private_enabled;
static BENDER_THREAD_LOCAL int private_proof_reuse;

static uint64_t private_bits(double value) {
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static const BenderNativePrivateSpec *private_lookup(const BenderNativeCode *code) {
    for (uint32_t i = 0; i < private_count; i++)
        if (private_specs[i]->code == code)
            return private_poison[i] ? NULL : private_specs[i];
    return NULL;
}

static int private_spec_valid(const BenderNativePrivateSpec *s) {
    if (!s || s->version != BENDER_NATIVE_PRIVATE_ABI_VERSION ||
            s->size != sizeof(*s) || !s->execute || !s->code) return 0;
    const BenderNativeCode *n = s->code;
    /* Same known-only flag mask as the independent bytecode certificate. */
    if (!n->execute || !n->words || n->slotcount < n->arity || n->slotcount <= 0 ||
            n->slotcount > 64 || n->constants_length ||
            ((uint32_t)n->flags & ~UINT32_C(0x60dcffff))) return 0;
    const uint32_t *w = n->words;
    if (s->role == BENDER_NATIVE_PRIVATE_LEAF) {
        if (n->length != 2 || n->arity != 2 || n->min_arity != 2 || n->max_arity != 2 ||
                s->prefix_pc || s->push_pc || s->call_pc || s->post_pc || s->ret_pc != 1 ||
                s->arg_slot[0] != 0 || s->arg_slot[1] != 1 || s->result_slot < 2 ||
                s->result_slot >= (uint32_t)n->slotcount) return 0;
        return ((w[0] & 255) == JOP_ADD || (w[0] & 255) == JOP_SUBTRACT ||
                (w[0] & 255) == JOP_MULTIPLY) && ((w[0] >> 8) & 255) == s->result_slot &&
                ((w[0] >> 16) & 255) == 0 && (w[0] >> 24) == 1 &&
                (w[1] & 255) == JOP_RETURN && (w[1] >> 8) == s->result_slot;
    }
    if (s->role != BENDER_NATIVE_PRIVATE_CALLER || n->length != 5 ||
            n->arity != 3 || n->min_arity != 3 || n->max_arity != 3 ||
            s->prefix_pc != 0 || s->push_pc != 1 || s->call_pc != 2 ||
            s->post_pc != 3 || s->ret_pc != 4 || s->arg_slot[0] < 3 ||
            s->arg_slot[0] >= (uint32_t)n->slotcount || s->arg_slot[1] != 2 ||
            s->result_slot < 3 || s->result_slot >= (uint32_t)n->slotcount) return 0;
    uint32_t post_dest = (w[3] >> 8) & 255;
    return (w[0] & 255) == JOP_ADD_IMMEDIATE && ((w[0] >> 8) & 255) == s->arg_slot[0] &&
        ((w[0] >> 16) & 255) == 1 && (w[1] & 255) == JOP_PUSH_2 &&
        ((w[1] >> 8) & 255) == s->arg_slot[0] && (w[1] >> 16) == 2 &&
        (w[2] & 255) == JOP_CALL && ((w[2] >> 8) & 255) == s->result_slot &&
        (w[2] >> 16) == 0 && (w[3] & 255) == JOP_ADD_IMMEDIATE &&
        ((w[3] >> 16) & 255) == s->result_slot && post_dest >= 3 &&
        post_dest < (uint32_t)n->slotcount && (w[4] & 255) == JOP_RETURN &&
        (w[4] >> 8) == post_dest;
}

/* AI-authored registration certificate. ABI v1 already requires immutable
 * executable-lifetime spec, descriptor and backing words. Only those static
 * facts are reused; no live definition, frame, epoch or symbol map is cached.
 * The verifier's non-debug inputs are length, words, slots, arity, flags,
 * environment/definition/constant counts. Bind descriptor fields by a fresh
 * exact compare at use; the private live gates require zero environments,
 * definitions and named args; the descriptor has zero constants. If the
 * verifier acquires another non-debug input, revisit both this projection and
 * the live checks. The temporary definition never escapes registration. */
static int private_certify_words(const BenderNativeCode *n) {
    BenderFuncDef projected = {0};
    projected.bytecode = (uint32_t *)n->words; /* bender_verify is read-only */
    projected.bytecode_length = n->length;
    projected.slotcount = n->slotcount;
    projected.arity = n->arity;
    projected.min_arity = n->min_arity;
    projected.max_arity = n->max_arity;
    projected.flags = n->flags;
    projected.constants_length = n->constants_length;
    projected.environments_length = 0;
    projected.defs_length = 0;
    return bender_verify(&projected) == 0;
}

/* Only callers that just obtained s from the unpoisoned registry (and
 * checked the live zero counts) may use the registered certificate. */
static int private_matches_registered(BenderFuncDef *d, const BenderNativePrivateSpec *s) {
    return private_proof_reuse ? bender_native_matches_proven_words(d, s->code)
                               : bender_native_matches(d, s->code);
}

static int private_gate(BenderFiber *f) {
    return private_enabled && bender_vm.native_continuation && !bender_native_force_deopt &&
        f && bender_vm.fiber == f && !(f->flags & BENDER_FIBER_BREAKPOINT) &&
        !f->stack_overflowed && f->stacktop <= f->maxstack && !bender_vm.profile_table;
}

static BenderFuncDef *private_frame(BenderFiber *f, uint32_t index,
                                   const BenderNativePrivateSpec *s) {
    if (!private_gate(f) || !s || private_lookup(s->code) != s ||
            index < BENDER_FRAME_SIZE || f->stacktop < 0 || f->stacktop > f->capacity ||
            index > (uint32_t)f->stacktop ||
            (int64_t)index + s->code->slotcount > f->stacktop) return NULL;
    BenderStackFrame *frame = bender_stack_frame(f->data + index);
    if (!frame->func || frame->env || (frame->func->gc.flags & BENDER_FUNCFLAG_TRACE)) return NULL;
    BenderFuncDef *d = frame->func->def;
    if (!d || d->native_code != s->code || d->environments_length || d->defs_length ||
            d->named_args_count || !private_matches_registered(d, s)) return NULL;
    return d;
}

static int private_number(Bender x, uint64_t bits) {
    return bender_checktype(x, BENDER_NUMBER) && private_bits(bender_unwrap_number(x)) == bits;
}

static int private_packet_args(BenderNativePrivateContext *c) {
    return isfinite(c->args[0]) && isfinite(c->args[1]) &&
        private_bits(c->args[0]) == c->arg_bits[0] &&
        private_bits(c->args[1]) == c->arg_bits[1];
}

static int private_caller_shape(BenderNativePrivateContext *c, BenderFiber *f) {
    BenderStackFrame *frame = bender_stack_frame(f->data + c->caller_frame);
    return frame->prevframe == (int32_t)c->caller_prevframe &&
        frame->flags == (int32_t)c->caller_flags;
}

static int private_pending(BenderNativePrivateContext *c, BenderFiber *f, uint32_t *pc,
                           uint32_t saved_offset) {
    if (!private_packet_args(c)) return 0;
    BenderFuncDef *d = private_frame(f, c->caller_frame, c->caller);
    return d && private_caller_shape(c, f) && f->frame == (int32_t)c->caller_frame &&
        bender_stack_frame(f->data + f->frame)->pc == d->bytecode + saved_offset &&
        pc == d->bytecode + c->caller->call_pc &&
        f->stackstart == (int32_t)c->arg_base && f->stacktop == (int32_t)c->arg_top &&
        c->arg_top == c->arg_base + 2 && c->arg_top <= (uint32_t)f->capacity &&
        private_number(f->data[c->arg_base], c->arg_bits[0]) &&
        private_number(f->data[c->arg_base + 1], c->arg_bits[1]);
}

static int private_child(BenderNativePrivateContext *c, BenderFiber *f, uint32_t *pc) {
    if (!private_packet_args(c)) return 0;
    BenderFuncDef *d = private_frame(f, c->callee_frame, c->callee);
    BenderFuncDef *parent = private_frame(f, c->caller_frame, c->caller);
    if (!d || !parent || f->frame != (int32_t)c->callee_frame || pc != d->bytecode ||
            c->callee_frame != c->arg_base) return 0;
    BenderStackFrame *child = bender_stack_frame(f->data + f->frame);
    BenderStackFrame *caller = bender_stack_frame(f->data + c->caller_frame);
    int64_t expected_top = (int64_t)c->callee_frame + c->callee->code->slotcount + BENDER_FRAME_SIZE;
    return private_caller_shape(c, f) && child->flags == 0 && child->pc == d->bytecode &&
        f->stackstart == expected_top && f->stacktop == expected_top &&
        child->prevframe == (int32_t)c->caller_frame &&
        caller->pc == parent->bytecode + c->caller->call_pc &&
        private_number(f->data[f->frame], c->arg_bits[0]) &&
        private_number(f->data[f->frame + 1], c->arg_bits[1]);
}

static int private_returned(BenderNativePrivateContext *c, BenderFiber *f, uint32_t *pc) {
    if (!isfinite(c->result) || private_bits(c->result) != c->result_bits) return 0;
    BenderFuncDef *d = private_frame(f, c->caller_frame, c->caller);
    return d && private_caller_shape(c, f) && f->frame == (int32_t)c->caller_frame &&
        f->stackstart == (int32_t)c->arg_base && f->stacktop == (int32_t)c->arg_base &&
        bender_stack_frame(f->data + f->frame)->pc == d->bytecode + c->caller->post_pc &&
        pc == d->bytecode + c->caller->post_pc &&
        private_number(f->data[f->frame + c->caller->result_slot], c->result_bits);
}
#endif

BENDER_API void bender_native_private_context_init(BenderNativePrivateContext *ctx) {
    memset(ctx, 0, sizeof(*ctx));
}

BENDER_API void bender_native_private_init(void) {
#ifdef BENDER_NATIVE_EXECUTORS
    const char *value = getenv("BENDER_NATIVE_PRIVATE_CALLS");
    private_enabled = value && !strcmp(value, "1");
    value = getenv("BENDER_NATIVE_PRIVATE_PROOF_REUSE");
    private_proof_reuse = value && !strcmp(value, "1");
#endif
}

BENDER_API int bender_native_private_enabled(void) {
#ifdef BENDER_NATIVE_EXECUTORS
    return private_enabled;
#else
    return 0;
#endif
}

BENDER_API void bender_native_private_set_enabled(int enabled) {
#ifdef BENDER_NATIVE_EXECUTORS
    private_enabled = !!enabled;
#else
    (void)enabled;
#endif
}

BENDER_API int bender_native_private_register(const BenderNativePrivateSpec *s) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (!s || s->version != BENDER_NATIVE_PRIVATE_ABI_VERSION || s->size != sizeof(*s)) return 0;
    for (uint32_t i = 0; i < private_count; i++) {
        if (private_specs[i]->code != s->code) continue;
        if (private_specs[i] != s) private_poison[i] = 1;
        return !private_poison[i];
    }
    if (!private_spec_valid(s) || private_count == PRIVATE_LIMIT || !private_certify_words(s->code)) return 0;
    private_specs[private_count++] = s;
    return 1;
#else
    (void)s;
    return 0;
#endif
}

BENDER_API int bender_native_private_dispatch(BenderFiber *f, BenderFuncDef *d,
        uint32_t **pc, BenderNativePrivateContext *c, BenderNativeStep *step) {
#ifdef BENDER_NATIVE_EXECUTORS
    const BenderNativePrivateSpec *s = d ? private_lookup(d->native_code) : NULL;
    int accepted = 0;
    if (s && private_gate(f)) {
        if (c->state == BENDER_NATIVE_PRIVATE_ARGS)
            accepted = s == c->callee && private_child(c, f, *pc);
        else if (c->state == BENDER_NATIVE_PRIVATE_RESULT)
            accepted = s == c->caller && private_returned(c, f, *pc);
        else if (c->state == BENDER_NATIVE_PRIVATE_EMPTY)
            accepted = s->role == BENDER_NATIVE_PRIVATE_CALLER &&
                private_frame(f, (uint32_t)f->frame, s) == d && *pc == d->bytecode;
    }
    if (accepted) { *step = s->execute(f, d, pc, c); return 1; }
#else
    (void)f; (void)d; (void)pc; (void)step;
#endif
    bender_native_private_context_init(c);
    return 0;
}

BENDER_API int bender_native_private_prepare(BenderNativePrivateContext *c,
        BenderFiber *f, uint32_t **pc, double a, double b) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (c->state != BENDER_NATIVE_PRIVATE_EMPTY || !private_gate(f) ||
            f->frame < BENDER_FRAME_SIZE || f->frame > f->stacktop ||
            !isfinite(a) || !isfinite(b)) goto refuse;
    BenderStackFrame *frame = bender_stack_frame(f->data + f->frame);
    const BenderNativePrivateSpec *s = frame->func && frame->func->def ?
        private_lookup(frame->func->def->native_code) : NULL;
    if (!s || s->role != BENDER_NATIVE_PRIVATE_CALLER) goto refuse;
    BenderFuncDef *d = private_frame(f, (uint32_t)f->frame, s);
    if (!d || *pc != d->bytecode + s->push_pc || f->stacktop != f->stackstart ||
            !private_number(f->data[f->frame + s->arg_slot[0]], private_bits(a)) ||
            !private_number(f->data[f->frame + s->arg_slot[1]], private_bits(b))) goto refuse;
    c->caller = s; c->caller_frame = (uint32_t)f->frame;
    c->caller_prevframe = (uint32_t)frame->prevframe; c->caller_flags = (uint32_t)frame->flags;
    c->arg_base = (uint32_t)f->stackstart;
    c->args[0] = a; c->args[1] = b;
    c->arg_bits[0] = private_bits(a); c->arg_bits[1] = private_bits(b);
    c->state = BENDER_NATIVE_PRIVATE_PRODUCED;
    return 1;
refuse:
#else
    (void)f; (void)pc; (void)a; (void)b;
#endif
    bender_native_private_context_init(c);
    return 0;
}

BENDER_API int bender_native_private_push2(BenderNativePrivateContext *c,
        BenderFiber *f, uint32_t **pc, void (*committed)(void)) {
#ifdef BENDER_NATIVE_EXECUTORS
    BenderFuncDef *d = private_frame(f, c->caller_frame, c->caller);
    if (c->state != BENDER_NATIVE_PRIVATE_PRODUCED || !d ||
            f->frame != (int32_t)c->caller_frame || !private_caller_shape(c, f) ||
            !private_packet_args(c) || *pc != d->bytecode + c->caller->push_pc ||
            f->stackstart != (int32_t)c->arg_base || f->stacktop != f->stackstart ||
            !private_number(f->data[f->frame + c->caller->arg_slot[0]], c->arg_bits[0]) ||
            !private_number(f->data[f->frame + c->caller->arg_slot[1]], c->arg_bits[1])) goto refuse;
    c->arg_base = (uint32_t)f->stackstart;
    bender_native_set_pc(f, *pc);
    bender_fiber_push2(f, f->data[f->frame + c->caller->arg_slot[0]],
                          f->data[f->frame + c->caller->arg_slot[1]]);
    c->arg_top = (uint32_t)f->stacktop;
    *pc = d->bytecode + c->caller->call_pc;
    c->state = BENDER_NATIVE_PRIVATE_PUSHED;
    if (committed) committed();
    BENDER_NATIVE_PRIVATE_GATE_HOOK(f, 0, 0);
    bender_native_maybe_collect();
    BENDER_NATIVE_PRIVATE_GATE_HOOK(f, 0, 1);
    if (!private_pending(c, f, *pc, c->caller->push_pc))
        bender_native_private_context_init(c);
    else bender_native_set_pc(f, *pc);
    return 1;
refuse:
#else
    (void)f; (void)pc; (void)committed;
#endif
    bender_native_private_context_init(c);
    return 0;
}

BENDER_API int bender_native_private_call(BenderNativePrivateContext *c,
        BenderFiber *f, uint32_t **pc) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (c->state != BENDER_NATIVE_PRIVATE_PUSHED ||
            !private_pending(c, f, *pc, c->caller->call_pc)) goto refuse;
    Bender target = f->data[f->frame];
    if (!bender_checktype(target, BENDER_FUNCTION)) goto refuse;
    BenderFunction *fun = bender_unwrap_function(target);
    if (!fun->def) goto refuse;
    const BenderNativePrivateSpec *s = private_lookup(fun->def->native_code);
    if (!s || s->role != BENDER_NATIVE_PRIVATE_LEAF || (fun->gc.flags & BENDER_FUNCFLAG_TRACE) ||
            fun->def->environments_length || fun->def->defs_length || fun->def->named_args_count ||
            !private_matches_registered(fun->def, s)) goto refuse;
    c->callee = s;
    uint32_t *next = NULL;
    int status = bender_native_call_enter(f, target, 2, *pc, &next);
    if (status == 1) {
        c->callee_frame = (uint32_t)f->frame;
        c->state = BENDER_NATIVE_PRIVATE_ARGS;
        *pc = next;
        return 1;
    }
    bender_native_private_context_init(c);
    return status;
refuse:
#else
    (void)f; (void)pc;
#endif
    bender_native_private_context_init(c);
    return 0;
}

BENDER_API int bender_native_private_args(BenderNativePrivateContext *c,
        BenderFiber *f, uint32_t **pc, double *a, double *b) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (c->state == BENDER_NATIVE_PRIVATE_ARGS && private_child(c, f, *pc)) {
        *a = c->args[0]; *b = c->args[1];
        return 1;
    }
#else
    (void)f; (void)pc; (void)a; (void)b;
#endif
    bender_native_private_context_init(c);
    return 0;
}

BENDER_API int bender_native_private_result(BenderNativePrivateContext *c,
        BenderFiber *f, uint32_t **pc, double value) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (c->state == BENDER_NATIVE_PRIVATE_ARGS && private_child(c, f, *pc)) {
        f->data[f->frame + c->callee->result_slot] = bender_wrap_number(value);
        if (isfinite(value)) {
            c->result = value; c->result_bits = private_bits(value);
            c->state = BENDER_NATIVE_PRIVATE_RESULT;
        } else bender_native_private_context_init(c);
        return 1;
    }
#else
    (void)f; (void)pc; (void)value;
#endif
    bender_native_private_context_init(c);
    return 0;
}

BENDER_API int bender_native_private_take(BenderNativePrivateContext *c,
        BenderFiber *f, uint32_t **pc, double *value) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (c->state == BENDER_NATIVE_PRIVATE_RESULT && private_returned(c, f, *pc)) {
        *value = c->result;
        bender_native_private_context_init(c);
        return 1;
    }
#else
    (void)f; (void)pc; (void)value;
#endif
    bender_native_private_context_init(c);
    return 0;
}

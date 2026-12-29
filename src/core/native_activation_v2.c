/* AI-authored, dormant v2 activation and one-pending-exit ledger. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "native_activation_v2.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#endif
#ifdef BENDER_NATIVE_EXECUTORS
#ifdef BENDER_NATIVE_V2_TEST
static int nv2_test_exhausted;
void bender_native_activation_v2_test_exhaust(int exhausted) {
    nv2_test_exhausted = exhausted;
}
static uint64_t nv2_issue(void) {
    return nv2_test_exhausted ? 0 : bender_poll_v2_generation_issue();
}
#else
#define nv2_issue bender_poll_v2_generation_issue
#endif
#ifdef BENDER_NATIVE_V2_TEST
static int nv2_allocation_fail;
void bender_native_activation_v2_test_allocation_fail(int fail) { nv2_allocation_fail = fail; }
#endif
static void *nv2_allocate(size_t size) {
#ifdef BENDER_NATIVE_V2_TEST
    bender_native_v2_test_effect();
    if (nv2_allocation_fail) return NULL;
#endif
    return calloc(1, size);
}
static BENDER_THREAD_LOCAL BenderNativeActivationV2 *nv2_owned;
static BENDER_THREAD_LOCAL BenderNativeActivationV2 *nv2_top;
static BENDER_THREAD_LOCAL char nv2_thread;
static void nv2_fatal(void) {
    fputs("native v2 activation protocol failure\n", stderr);
    abort();
}
static int nv2_reserve_recovery(BenderFiber *);
static uint64_t nv2_fiber_lookup(BenderFiber *);
static void nv2_recovery_free(void);
static void nv2_recovery_abandon(BenderNativeActivationV2 *a);
#ifndef BENDER_AMALG
#include "native_recovery_v2.inc"
#include "native_frame_v2.inc"
#endif
static int nv2_begin(BenderNativeActivationV2 *, BenderNativeInvocationV2 *,
    const BenderNativeObservationV2 *);
BenderNativeActivationV2 *bender_native_activation_v2_reserve(
        BenderNativeInvocationV2 *i, const BenderNativeObservationV2 *o) {
    BenderNativeActivationV2 *a;
    const BenderNativeBindingV2 *binding;
    if (!i || !o || !o->definition || !(binding = bender_native_v2_bind(o->definition)) ||
        bender_native_v2_binding_id(binding) != o->descriptor) return NULL;
#ifdef BENDER_NATIVE_V2_MUTATE_FAILURE
    nv2_allocation_fail = 0; nv2_test_exhausted = 0;
#endif
    a = nv2_allocate(sizeof(*a));
    if (!a) return NULL;
    a->owned = 1;
    a->activation = nv2_issue(); a->invocation = nv2_issue();
    if (!a->activation || !a->invocation || !nv2_reserve_recovery(o->fiber) ||
        !nv2_begin(a, i, o)) { free(a); return NULL; }
    a->owned = 1; a->owned_next = nv2_owned; nv2_owned = a;
    a->binding = binding;
    a->code = bender_native_v2_binding_code(binding);
    a->execute = a->code->execute;
    return a;
}
void bender_native_activation_v2_discard(BenderNativeActivationV2 *a) {
    if (!a || !a->owned || a->running ||
        (a->phase != NV2_RETIRED && a->phase != NV2_ABANDONED)) nv2_fatal();
    BenderNativeActivationV2 **p = &nv2_owned;
    while (*p && *p != a) p = &(*p)->owned_next;
    if (!*p) nv2_fatal();
    *p = a->owned_next;
    free(a);
}
uint64_t bender_native_activation_v2_vm(void) {
    if (!bender_vm.native_v2_vm_id)
        bender_vm.native_v2_vm_id = nv2_issue();
    return bender_vm.native_v2_vm_id;
}
static void nv2_owner(BenderNativeActivationV2 *a) {
    if (a->thread != &nv2_thread || !a->origin.vm ||
        a->origin.vm != bender_vm.native_v2_vm_id) nv2_fatal();
}
void bender_native_activation_v2_snapshot(BenderVM *other) {
    if (nv2_top || bender_vm.native_v2_activations ||
        (other && other->native_v2_activations)) nv2_fatal();
}
static void nv2_detach(BenderNativeActivationV2 *a) {
    BenderNativeActivationV2 **p = (BenderNativeActivationV2 **)&bender_vm.native_v2_activations;
    while (*p && *p != a) p = &(*p)->registry_next;
    if (!*p) nv2_fatal();
    *p = a->registry_next;
    a->registry_next = NULL;
}
static int nv2_same(const BenderNativeObservationV2 *a,
                    const BenderNativeObservationV2 *b) {
    return a->fiber == b->fiber && a->definition == b->definition &&
        a->frame_offset == b->frame_offset && a->pc == b->pc &&
        a->vm == b->vm && a->owner == b->owner && a->generation == b->generation &&
        a->stack == b->stack && a->frame == b->frame &&
        a->descriptor == b->descriptor && a->epoch == b->epoch;
}
static BenderNativeActivationV2 *nv2_resolve(BenderNativeInvocationV2 *i) {
    /* Pointer comparison precedes every facade access (none is needed). */
    if (!nv2_top || !i || nv2_top->facade != i || !nv2_top->running)
        nv2_fatal();
    nv2_owner(nv2_top);
    if (nv2_top->parked) nv2_fatal();
    return nv2_top;
}
static void nv2_origin(BenderNativeActivationV2 *a,
                       const BenderNativeObservationV2 *o) {
    if (!o || !nv2_same(&a->origin, o)) nv2_fatal();
}
static int nv2_begin(BenderNativeActivationV2 *a,
        BenderNativeInvocationV2 *i, const BenderNativeObservationV2 *o) {
    uint64_t activation, invocation;
    BenderNativeActivationV2 *cursor;
    for (cursor = nv2_top; cursor; cursor = cursor->previous)
        if (cursor == a) {
            fputs("native v2 activation already in TLS chain\n", stderr);
            nv2_fatal();
        }
    if (a && (a->running || (a->phase != NV2_FRESH && a->phase != NV2_RETIRED)))
        nv2_fatal();
    if (nv2_top && nv2_top->phase != NV2_SUSPENDED) nv2_fatal();
    if (!a || !i || !o || !o->vm || !o->owner || !o->generation ||
        !o->stack || !o->frame || !o->descriptor || !o->definition ||
        o->pc >= (uint32_t)o->definition->bytecode_length) return 0;
    if (o->vm != bender_native_activation_v2_vm()) nv2_fatal();
    if (o->fiber && o->owner != nv2_fiber_lookup(o->fiber)) nv2_fatal();
    activation = a->owned ? a->activation : nv2_issue();
    invocation = a->owned ? a->invocation : nv2_issue();
    if (!activation || !invocation) return 0;
    memset(a, 0, sizeof(*a));
    a->previous = nv2_top; a->facade = i; a->origin = *o;
    a->activation = activation; a->invocation = a->last_invocation = invocation;
    a->last_generation = o->generation; a->phase = NV2_READY; a->running = 1;
    a->thread = &nv2_thread;
    a->registry_next = bender_vm.native_v2_activations;
    bender_vm.native_v2_activations = a;
    nv2_top = a;
    return 1;
}
#ifdef BENDER_NATIVE_V2_TEST
int bender_native_activation_v2_begin(BenderNativeActivationV2 *a,
        BenderNativeInvocationV2 *i, const BenderNativeObservationV2 *o) {
    return nv2_begin(a, i, o);
}
#endif
int bender_native_activation_v2_authority(BenderNativeInvocationV2 *i) {
    BenderNativeActivationV2 *a = nv2_resolve(i);
    return a->phase == NV2_READY && a->invocation != 0 && !a->emitted;
}
void bender_native_activation_v2_publish(BenderNativeInvocationV2 *i,
        const BenderNativeObservationV2 *o) {
    BenderNativeActivationV2 *a = nv2_resolve(i);
    BenderNativeObservationV2 prior = a->origin;
    if (!o || o->definition != a->origin.definition || a->phase != NV2_READY || a->emitted ||
        o->pc >= (uint32_t)o->definition->bytecode_length) nv2_fatal();
    prior.pc = o->pc;
    if (!nv2_same(&prior, o)) nv2_fatal();
    a->origin.pc = o->pc;
}
void bender_native_activation_v2_pending(BenderNativeInvocationV2 *i,
        const BenderNativeObservationV2 *o, BenderNativeTokenV2 *out) {
    BenderNativeActivationV2 *a = nv2_resolve(i);
    nv2_origin(a, o);
    if (!out || a->phase != NV2_READY || !a->invocation || a->emitted) nv2_fatal();
    a->pending.invocation_id = a->invocation;
    a->pending.generation = a->last_generation;
    a->pending.frame_serial = o->frame; a->pending.descriptor_id = o->descriptor;
    a->pending.sequence = 1; a->pending.activation_id = a->activation;
    a->pending_pc = o->pc; a->phase = NV2_PENDING;
    *out = a->pending;
}
void bender_native_activation_v2_frame(BenderNativeInvocationV2 *i,
        const BenderNativeObservationV2 *origin, const BenderNativeObservationV2 *target) {
    BenderNativeActivationV2 *a = nv2_resolve(i);
    nv2_origin(a, origin);
    if (a->phase != NV2_READY || a->emitted || !target || !target->frame || target->pc ||
        !target->definition || target->frame == origin->frame ||
        target->vm != origin->vm || target->owner != origin->owner ||
        target->generation != origin->generation || target->stack != origin->stack)
        nv2_fatal();
    a->target = *target; a->phase = NV2_FRAME_READY;
}
BenderNativeCookieV2 bender_native_activation_v2_suspend(BenderNativeInvocationV2 *i,
        const BenderNativeObservationV2 *o) {
    BenderNativeActivationV2 *a = nv2_resolve(i);
    BenderNativeCookieV2 c;
    nv2_origin(a, o);
    if (a->phase != NV2_READY || a->emitted || !a->invocation) nv2_fatal();
    c.serial = nv2_issue();
    if (!c.serial) nv2_fatal();
    c.activation = a->activation;
    a->suspension = c.serial; a->phase = NV2_SUSPENDED; a->invocation = 0;
    return c;
}
int bender_native_activation_v2_resume(BenderNativeCookieV2 c,
        BenderNativeInvocationV2 *i, const BenderNativeObservationV2 *o) {
    BenderNativeActivationV2 *a = nv2_top;
    uint64_t id;
    if (!a || !i) nv2_fatal();
    nv2_owner(a);
    if (!a->running || a->parked || a->phase != NV2_SUSPENDED ||
        !c.serial || c.serial != a->suspension || c.activation != a->activation)
        nv2_fatal();
    /* The trusted observation seam stands in for later runtime reacquisition. */
    if (!o || o->vm != a->origin.vm || o->owner != a->origin.owner ||
        o->stack != a->origin.stack) nv2_fatal();
    a->suspension = 0; a->facade = i;
    if (!nv2_same(&a->origin, o)) {
        if (!o->definition || o->pc >= (uint32_t)o->definition->bytecode_length)
            nv2_fatal();
        a->origin = *o; a->phase = NV2_DEOPT_ONLY; return 0;
    }
    id = nv2_issue();
    a->invocation = id;
    if (!id) { a->phase = NV2_DEOPT_ONLY; return 0; }
    a->last_invocation = id; a->last_generation = o->generation;
    a->phase = NV2_READY;
    return 1;
}
void bender_native_activation_v2_park(void) {
    BenderNativeActivationV2 *a;
    if (!nv2_top) nv2_fatal();
    for (a = nv2_top; a; a = a->previous) {
        nv2_owner(a);
        if (a->phase != NV2_SUSPENDED || a->parked) nv2_fatal();
        a->parked = 1;
    }
    nv2_top = NULL;
}
void bender_native_activation_v2_unpark(BenderNativeActivationV2 *top) {
    BenderNativeActivationV2 *a;
    if (nv2_top || !top) nv2_fatal();
    for (a = top; a; a = a->previous) {
        nv2_owner(a);
        if (!a->parked || !a->running || a->phase != NV2_SUSPENDED) nv2_fatal();
        a->parked = 0;
    }
    nv2_top = top;
}
void bender_native_activation_v2_abandon(BenderNativeActivationV2 *a) {
    if (!a) nv2_fatal();
    nv2_owner(a);
    if (!a->running || (!a->parked && a != nv2_top)) nv2_fatal();
    {
        BenderNativeActivationV2 *p = bender_vm.native_v2_activations;
        for (; p; p = p->registry_next)
            if (p->previous == a) nv2_fatal();
    }
    if (!a->parked) nv2_top = a->previous;
    else nv2_recovery_abandon(a);
    nv2_detach(a);
    a->running = 0; a->suspension = 0; a->invocation = 0;
    a->phase = NV2_ABANDONED;
#ifdef BENDER_NATIVE_V2_MUTATE_LIFETIME
    if (a->owned) free(a);
#endif
}
static void nv2_record(BenderNativeActivationV2 *a, uint32_t reason,
        const BenderNativeObservationV2 *o, const BenderNativeTokenV2 *token,
        BenderNativeExitV2 *out) {
    const BenderNativeObservationV2 *expected = &a->origin;
    if (reason > 3) nv2_fatal();
    if (reason == 2) {
        if (a->phase != NV2_PENDING || !token ||
            memcmp(token, &a->pending, sizeof(*token))) nv2_fatal();
    } else {
        if (token || a->phase == NV2_PENDING) nv2_fatal();
        if (reason == 1) {
            if (a->phase != NV2_FRAME_READY) nv2_fatal();
            expected = &a->target;
        } else if (a->phase != NV2_READY &&
                   !(reason == 0 && a->phase == NV2_DEOPT_ONLY)) nv2_fatal();
    }
    if (!o || !nv2_same(o, expected)) nv2_fatal();
    memset(out, 0, sizeof(*out));
    out->abi = 2; out->size = sizeof(*out); out->reason = reason; out->pc = o->pc;
    out->invocation_id = a->last_invocation; out->generation = a->last_generation;
    out->frame_serial = o->frame; out->descriptor_id = o->descriptor;
    if (reason == 2) { out->token_sequence = 1; out->cause = 1; }
}
void bender_native_activation_v2_emit(BenderNativeInvocationV2 *i, uint32_t reason,
        const BenderNativeObservationV2 *o, const BenderNativeTokenV2 *token,
        BenderNativeExitV2 *out) {
    BenderNativeActivationV2 *a = nv2_resolve(i);
    if (!out || a->emitted) nv2_fatal();
    nv2_record(a, reason, o, token, out);
    a->emitted_exit = *out; a->emitted = 1;
    /* POLL remains pending until the trampoline, not the helper, consumes. */
}
void bender_native_activation_v2_finish(BenderNativeActivationV2 *a, uint32_t status,
        const BenderNativeObservationV2 *o, const BenderNativeExitV2 *out) {
    BenderNativeExitV2 expected;
    if (!a || a != nv2_top || !a->running || status || !out || !a->emitted)
        nv2_fatal();
    nv2_record(a, out->reason, o, out->reason == 2 ? &a->pending : NULL, &expected);
    if (memcmp(out, &expected, sizeof(expected)) ||
        memcmp(out, &a->emitted_exit, sizeof(expected))) nv2_fatal();
    nv2_owner(a);
    nv2_detach(a);
    a->phase = out->reason == 2 ? NV2_CONSUMED : NV2_RETURNED;
    memset(&a->pending, 0, sizeof(a->pending));
    a->running = 0; a->phase = NV2_RETIRED; nv2_top = a->previous;
}
/* Check before invalidation: parked sidecars remain in the VM registry. */
void bender_native_activation_v2_deinit(void) {
    bender_native_activation_v2_snapshot(NULL);
    nv2_recovery_free();
    /* Quiescent teardown detaches every cookie/try reference, including
     * abandoned executors whose C frame never reached explicit discard. */
    while (nv2_owned) bender_native_activation_v2_discard(nv2_owned);
    bender_vm.native_v2_vm_id = 0;
}
void bender_native_activation_v2_init(void) {
    bender_native_activation_v2_deinit();
}
#endif

/* AI-authored Candidate A: one exact recursive CFG, ordinary fiber frames.
 * No authority is obtained until a static image publishes our descriptor. */
#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "native_activation_v2.h"
#include "native_fib_frame.h"
#include "vm_poll_impl.h"
#include "vm_gc_gate_impl.h"
#endif
/* Older runtimes predate the v2 activation ledger; there is nothing to
 * refuse when the feature does not exist. The amalgamation supplies the
 * macro from its own prelude, so this fallback must stay outside the
 * BENDER_AMALG guard. */
#ifdef NV2_FRAME_ENABLED
#define NFF_NV2_ACTIVE() (NV2_FRAME_ENABLED() || nv2_count_load(&nv2_frame_total))
#else
#define NFF_NV2_ACTIVE() 0
#endif
#include <limits.h>

#ifdef BENDER_NATIVE_FIB_FRAME_SUPPORTED
typedef char FibFrameExactHeader[
    BENDER_FRAME_SIZE == 4 && sizeof(BenderStackFrame) == 4 * sizeof(Bender) ? 1 : -1];

/* The stock trampoline may have arrived here from another descriptor;
 * only its initial dispatch grants the private 64-transition budget. */
static BenderNativeStep nff_unavailable(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    (void)f; (void)d; (void)pc;
    return BENDER_NATIVE_VM;
}

static const uint32_t nff_words[] = {
    /* lds 1; lt 2,0,2; jmpf 2,+2; ret 0; subi 3,0,1; call1 4,1,3;
     * subi 3,0,2; call1 5,1,3; add 3,4,5; ret 3 */
    302, 33554980, 131614, 3, 16777991, 50398292, 33555207, 50398548, 84148998, 771
};
static const uint64_t nff_mask = 1; /* Only an unexecuted PC 0 grants authority. */
const BenderNativeCode bender_native_fib_frame_code = {
    .execute = nff_unavailable, .words = nff_words,
    .region_mask = &nff_mask, .region_mask_words = 1, .length = 10,
    .slotcount = 6, .arity = 1, .min_arity = 1, .max_arity = 1,
    .flags = 1625030656, .constants_length = 0
};

/* Dedicated benchmark instrumentation is absent in normal archives. */
#ifndef NFF_COUNT
#define NFF_COUNT(field) ((void)0)
#define NFF_POLL(f, pc) ((void)0)
#define NFF_GATE(f, kind, phase) ((void)0)
#define NFF_CAP(capped, f, pc, kind) ((void)0)
#endif

/* Inspect the representation without touching FP, including sNaNs, -0 and
 * tagged values. The interval bounds the exponent to 0..4 before shifting. */
static inline int nff_natural(Bender value) {
    uint64_t x = bender_u64(value);
    if (x == 0) return 1;
    if (x < UINT64_C(0x3ff0000000000000) || x > UINT64_C(0x4034000000000000)) return 0;
    unsigned fractional_bits = 1075 - (unsigned)(x >> 52);
    return !(x & ((UINT64_C(1) << fractional_bits) - 1));
}

/* Per-thread mode check, not the general strict-FP capability. Every
 * accepted arithmetic operation is exact and bounded by 6765. */
static inline int nff_fp_ok(void) {
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    return fpcr == 0;
}

__attribute__((noinline, cold))
static void nff_collect(void) {
    /* Same collection and validation-epoch seam as other effectful
     * native exits. Nothing in this executor relies on proof after it. */
    bender_native_alias_after_call();
}

/* The VM has verified the linked descriptor and committed PC 0. This
 * result goes straight to vm_native, never to an opportunistic stock pop. */
__attribute__((noinline, visibility("hidden")))
BenderNativeStep bender_native_fib_frame_execute(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
#pragma STDC FP_CONTRACT OFF
#pragma clang fp reassociate(off)
#pragma clang fp exceptions(strict)
    BenderVM *v = &bender_vm;
    uint32_t *base = d->bytecode;
    int32_t root = f->frame;
    Bender *s = f->data + root;
    BenderStackFrame *frame = bender_stack_frame(s);
    BenderFunction *self = frame->func;
    if (*pc != base || !v->native_continuation || bender_native_force_deopt ||
            v->profile_table || (f->flags & BENDER_FIBER_BREAKPOINT) ||
            (self->gc.flags & BENDER_FUNCFLAG_TRACE) || frame->env ||
            (frame->flags & BENDER_STACKFRAME_TAILCALL) ||
            NFF_NV2_ACTIVE() ||
            !nff_fp_ok() || !nff_natural(s[0]))
        return BENDER_NATIVE_VM;

    NFF_COUNT(entries);
    unsigned budget = 64;
    Bender self_box = bender_wrap_function(self);
    Bender nil = bender_wrap_nil(), yes = bender_wrap_true(), no = bender_wrap_false();
    double arg = bender_unwrap_number(s[0]), child;
    Bender ret, boxed;
    int site, retpc, due;
    int32_t top, caller;
    uint32_t *callpc;

body:
    s[1] = self_box;
    if (arg < 2.0) {
        s[2] = yes;
        ret = s[0];
        retpc = 3;
        goto return_child;
    }
    s[2] = no;
    child = arg - 1.0;
    site = 0;
    goto call_child;

after_first:
    child = bender_unwrap_number(s[0]) - 2.0;
    site = 1;
    goto call_child;

after_second:
    /* Slot 4 was set by the first return and slot 5 by the second.
     * No reassociation or inferred relationship between the two calls. */
    ret = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[5]));
    s[3] = ret;
    retpc = 9;
    goto return_child;

call_child:
    boxed = bender_wrap_number(child);
    s[3] = boxed;
    callpc = base + (site ? 7 : 5);
    top = f->stacktop;
    /* Decline before the unexecuted fused call. The VM owns overflow before
     * polling, maxstack/arity after polling, and push/frame growth. */
    if (f->stack_overflowed || top != f->stackstart || top >= f->maxstack ||
            top > INT32_MAX - (6 + BENDER_FRAME_SIZE)) {
        *pc = callpc;
        return BENDER_NATIVE_VM;
    }
    if (top + 6 + BENDER_FRAME_SIZE > f->capacity) {
        NFF_COUNT(growth_exits);
        *pc = callpc;
        return BENDER_NATIVE_VM;
    }
    NFF_POLL(f, callpc);
    if (vm_poll_at(v, 1)) {
        NFF_COUNT(park[site]);
        *pc = callpc;
        return BENDER_NATIVE_INTERRUPT;
    }
    bender_stack_frame(s)->pc = callpc;
    caller = f->frame;
    s = f->data + top;
    s[0] = boxed;
    /* Match funcframe's nil fill, including space reserved for the next
     * frame header. No writes outside the already available backing store. */
    s[1] = s[2] = s[3] = s[4] = s[5] = nil;
    s[6] = s[7] = s[8] = s[9] = nil;
    *bender_stack_frame(s) = (BenderStackFrame){
        .func = self, .pc = base, .env = NULL, .prevframe = caller, .flags = 0
    };
    f->frame = top;
    f->stacktop = f->stackstart = top + 6 + BENDER_FRAME_SIZE;
    NFF_COUNT(push[site]);
    NFF_GATE(f, 1, 0);
    due = vm_gc_due_at(v, f);
    if (__builtin_expect(due, 0)) {
        NFF_COUNT(gc[0]);
        nff_collect();
    }
    NFF_GATE(f, 1, 1);
    if (--budget == 0 || __builtin_expect(due, 0)) {
        NFF_CAP(!budget, f, base, 1);
        *pc = base;
        return BENDER_NATIVE_VM;
    }
    arg = child;
    goto body;

return_child:
    if (f->frame == root) {
        *pc = base + retpc; /* Entrance and general callers: stock RETURN. */
        return BENDER_NATIVE_VM;
    }
    /* Only pop a frame installed in this entry. Its env and flags are zero
     * and its parent saved one of the two original call PCs. */
    caller = bender_stack_frame(s)->prevframe;
    f->stacktop = f->stackstart = f->frame;
    f->frame = caller;
    s = f->data + caller;
    callpc = bender_stack_frame(s)->pc;
    site = callpc == base + 7;
    s[4 + site] = ret;
    NFF_COUNT(pop[site]);
    NFF_GATE(f, 2, 0);
    due = vm_gc_due_at(v, f);
    if (__builtin_expect(due, 0)) {
        NFF_COUNT(gc[1]);
        nff_collect(); /* Caller's old call PC is still visible. */
    }
    NFF_GATE(f, 2, 1);
    if (--budget == 0 || __builtin_expect(due, 0)) {
        NFF_CAP(!budget, f, callpc + 1, 2);
        *pc = callpc + 1;
        return BENDER_NATIVE_VM;
    }
    if (site) goto after_second;
    goto after_first;
}
#else
const BenderNativeCode bender_native_fib_frame_code = {0};
#endif

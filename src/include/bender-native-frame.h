/* AI-authored (general native tier, Step 1; docs/internals/native-general-tier-design.md,
 * section 2.4): the generated-code half of the light-frame calling
 * convention.
 *
 * A "light frame" is a real VM frame (BenderStackFrame header plus slotcount
 * slots) pushed inline by generated code for a direct native-to-native call
 * to a function known at compile time (a self call through lds, or a
 * constant callee), instead of going through bender_native_call_enter and
 * the executor trampoline. The callee body is the IEP, `Bender nf_N(NfCtx *,
 * BenderFuncDef *)`: it returns its result in a register, the CALLER pops the
 * frame. Every tagged value is written through to its frame slot before any
 * safepoint, so the fiber stack is VM-exact at every call, GC gate and exit.
 *
 * Rules the helpers implement (design 2.4, 2.5):
 *  - no pointer into the value stack survives a call or safepoint: generated
 *    code re-derives `s = f->data + f->frame` after nf_call_enter, after the
 *    callee returns and after nf_gate (the stack may be realloc'ed or shrunk);
 *  - one load of the per-VM native_calls_ok word per call site;
 *  - a hard native nesting cap, NF_DEPTH_MAX, on every platform;
 *  - unwinding by plain C returns: an exit commits the innermost frame's PC,
 *    sets cx->status and returns; each caller sees the status after its call
 *    and returns in turn. Nothing yields from C.
 * Helpers here take no thread-local lookup on the call path: the VM pointer
 * and the borrowed poll view live in the NfCtx filled once per entry. */
#ifndef BENDER_NATIVE_FRAME_H_defined
#define BENDER_NATIVE_FRAME_H_defined
#include <bender.h>
#include <bender-native-inline.h>
#include <bender-native-poll.h>
#include <bender-native-alloc.h>
#ifndef BENDER_NATIVE_GC_GATE_H_defined
#include <bender-native-gc-gate.h>
#endif
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Layout/ABI version of this header; native_init-style checks may compare it
 * with bender_native_frame_version(). Version 2 (AI-authored, nursery
 * Step 2) adds NfCtx.ytop and covers BENDER_NATIVE_ALLOC_ABI 1
 * (bender-native-alloc.h). Version 3 (AI-authored, G1 Step 5) covers
 * BENDER_NATIVE_ALLOC_ABI 2: the generational header bits. Version 4
 * (AI-authored, P10 Phase C) adds NfCtx.profilep. Version 5 adds the
 * opt-in view of live GC pressure. */
#define BENDER_NATIVE_FRAME_VERSION 5u
/* Use the same entry symbol. A runtime that predates the view refuses this
 * request on version mismatch before reading or writing the context. */
#define BENDER_NATIVE_FRAME_GC_VERSION (BENDER_NATIVE_FRAME_VERSION | 0x80000000u)
/* GC view for an executor that makes no light calls and cannot run under
 * profiling. Entry checks the VM's execution guards independently of the
 * continuation switch. The layout and the meaning of okp are unchanged. */
#define BENDER_NATIVE_FRAME_LOCAL_GC_VERSION (BENDER_NATIVE_FRAME_VERSION | 0xC0000000u)
BENDER_API uint32_t bender_native_frame_version(void);

/* One depth constant for every platform (decision recorded in the design
 * doc, Q11). Native C nesting beyond it unwinds to the VM, which continues
 * the recursion without C recursion. */
#ifndef NF_DEPTH_MAX
#define NF_DEPTH_MAX 512
#endif
/* An executor entered with cx->depth already at this level (see
 * bender_native_frame_enter) cannot nest further. */
#define NF_UNWIND_VM 1u
#define NF_UNWIND_INTERRUPT 2u

#if defined(__GNUC__) || defined(__clang__)
#define NF_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define NF_UNLIKELY(x) (x)
#endif

typedef struct NfGcView {
    const size_t *next_collection; /* NULL selects the runtime diagnostic path */
    const size_t *gc_interval;
    const size_t *gc_major_live_blocks;
    const size_t *gc_minor_threshold;
    const size_t *gc_young_bytes;
    const size_t *block_count;
} NfGcView;

typedef struct NfCtx {
    BenderFiber *f;                 /* current fiber; stable within a chain */
    BenderVM *vm;                   /* this thread's VM, read once per entry */
    const volatile uint32_t *okp;   /* &vm->native_calls_ok */
    const volatile uint32_t *profilep; /* &vm->native_profile_on (P10 Phase C) */
    BenderCFunction cf_new_filled;  /* the core array/new-filled function */
    BenderNativePollCache poll;
    uint32_t *exitpc;               /* innermost exit PC after an unwind */
    uint32_t status;                /* 0 running; NF_UNWIND_VM / _INTERRUPT */
    uint32_t depth;                 /* native C nesting depth (NF_DEPTH_MAX) */
    char **ytop;                    /* f->young_top when inline young births are
                                       exactly the runtime's, else NULL
                                       (bender-native-alloc.h) */
    NfGcView gc;
} NfCtx;

/* Exported runtime half (src/core/native_frame.c). */
BENDER_API int bender_native_frame_enter(NfCtx *cx, BenderFiber *f, uint32_t version, uint32_t size);
/* AI-authored (P10 Phase C): boundary recording for native frames running
 * during profiling (vm.c). No-ops when profiling is inactive. */
BENDER_API void bender_profile_record_call(BenderFunction *func, const Bender *argv, int32_t argc);
BENDER_API void bender_profile_record_return(BenderFunction *func, Bender retval);
BENDER_API int bender_native_frame_grow(NfCtx *cx, int32_t needtop);
BENDER_API int bender_native_frame_trip(NfCtx *cx, uint32_t *pc);
BENDER_API void bender_native_gc_gate_vm(BenderVM *vm, BenderFiber *f);

/* Commit an exit: the innermost frame's saved PC, then the unwind status.
 * Cold. */
BENDER_NATIVE_INLINE_FN void nf_exit(NfCtx *cx, uint32_t *pc, uint32_t why) {
    ((BenderStackFrame *) (cx->f->data + cx->f->frame - BENDER_FRAME_SIZE))->pc = pc;
    cx->exitpc = pc;
    cx->status = why;
}

/* bender_native_poll(1) with an in-place refill of an uncontested expiry.
 * 1: the quantum is contested; the caller exits with INTERRUPT at `pc`
 * (the frame's saved PC is already committed by the refill attempt). */
BENDER_NATIVE_INLINE_FN int nf_poll(NfCtx *cx, uint32_t *pc) {
    if (!bender_native_poll_cached(&cx->poll, 1)) return 0;
    return bender_native_frame_trip(cx, pc);
}

/* JOP_CALL's / JOP_RETURN's GC check, run in place: every reference is in
 * some real frame's slots. Callers re-derive their stack pointer after. */
BENDER_NATIVE_INLINE_FN void nf_gate(NfCtx *cx) {
    bender_native_gc_gate_vm(cx->vm, cx->f);
}

#define BENDER_NF_GC_READ(view, field) (*(view)->field)
BENDER_NATIVE_INLINE_FN int nf_gc_due_live(NfCtx *cx) {
    return BENDER_GC_GATE_DUE(BENDER_NF_GC_READ, &cx->gc, cx->f);
}
#undef BENDER_NF_GC_READ

/* The original runtime probe also runs the pressure oracle when enabled. */
BENDER_NATIVE_INLINE_FN int nf_checkpoint_due(NfCtx *cx) {
    if (NF_UNLIKELY(!cx->gc.next_collection)) return bender_native_gc_due();
    return nf_gc_due_live(cx);
}

/* The caller has already published the result at the saved CALL PC.
 * Return true if the caller needs to reload its slots. Diagnostic builds
 * retain the original return gate and always reload. */
BENDER_NATIVE_INLINE_FN int nf_return_checkpoint(NfCtx *cx) {
    if (NF_UNLIKELY(!cx->gc.next_collection)) {
        nf_gate(cx);
        return 1;
    }
    if (!NF_UNLIKELY(nf_gc_due_live(cx))) return 0;
    bender_native_maybe_collect();
    return 1;
}

/* The common refusals a call site makes before it may change anything:
 * light calls switched off (trace, profile, breakpoints, NV2, continuation
 * switch), a pending stack overflow, the maxstack limit, the native depth
 * cap. All are VM-owned: the caller exits at the call PC and the VM performs
 * (or raises) the call exactly once. */
BENDER_NATIVE_INLINE_FN int nf_call_refused(NfCtx *cx) {
    BenderFiber *f = cx->f;
    return NF_UNLIKELY(!*cx->okp || f->stack_overflowed || f->stacktop > f->maxstack ||
                       cx->depth >= NF_DEPTH_MAX);
}

/* The light-frame push for a known fixed-arity, no-env callee: bender_fiber_
 * funcframe's work for this shape without its arity and vararg branches. The
 * callee's arguments are already at stackstart..stacktop (the VM's own
 * convention). Order follows bender_native_call_enter: every refusal first,
 * then JOP_CALL's one poll, then the caller-PC commit and the push.
 * 0 pushed; 1 exit VM at `callpc`; 2 exit INTERRUPT at `callpc`. */
BENDER_NATIVE_INLINE_FN int nf_call_enter_impl(NfCtx *cx, BenderFunction *fn, int32_t argc,
                                               int32_t slotcount, uint32_t *callpc,
                                               int has_arg, Bender arg) {
    BenderFiber *f = cx->f;
    int32_t base, top, i;
    Bender *d;
    BenderStackFrame *h;
    if (nf_call_refused(cx)) return 1;
    /* A call superinstruction pushes its one argument itself: pending pushed
     * arguments are the VM's case. Otherwise the call site proved that exactly
     * `argc` (the callee's arity) values are pushed. */
    /* CALL1 pushes its implicit argument before the VM's maxstack test. */
    if (has_arg && (f->stacktop != f->stackstart || f->stacktop >= f->maxstack)) return 1;
    base = f->stackstart;
    top = base + slotcount + BENDER_FRAME_SIZE;
    if (NF_UNLIKELY(top > f->capacity) && !bender_native_frame_grow(cx, top)) return 1;
    if (nf_poll(cx, callpc)) return 2;
    d = f->data;
    ((BenderStackFrame *) (d + f->frame - BENDER_FRAME_SIZE))->pc = callpc;
    if (has_arg) d[base] = arg;
    /* Nil the unset slots and the words reserved for the next frame header
     * (funcframe does the same); argc and slotcount are call-site constants,
     * so this is straight-line stores. */
    for (i = base + argc; i < top; i++) d[i] = bender_wrap_nil();
    h = (BenderStackFrame *) (d + base - BENDER_FRAME_SIZE);
    h->prevframe = f->frame;
    h->pc = fn->def->bytecode;
    h->func = fn;
    h->env = NULL;
    h->flags = 0;
    f->frame = base;
    f->stacktop = f->stackstart = top;
    cx->depth++;
    return 0;
}
BENDER_NATIVE_INLINE_FN int nf_call_enter(NfCtx *cx, BenderFunction *fn, int32_t argc,
                                          int32_t slotcount, uint32_t *callpc) {
    return nf_call_enter_impl(cx, fn, argc, slotcount, callpc, 0, bender_wrap_nil());
}
/* call1: the one argument is a slot value, pushed by the call itself. */
BENDER_NATIVE_INLINE_FN int nf_call_enter1(NfCtx *cx, BenderFunction *fn, int32_t slotcount,
                                           uint32_t *callpc, Bender arg) {
    return nf_call_enter_impl(cx, fn, 1, slotcount, callpc, 1, arg);
}

/* Pop the callee's frame after a normal return (bender_fiber_popframe for a
 * frame without an environment). */
BENDER_NATIVE_INLINE_FN void nf_pop(NfCtx *cx) {
    BenderFiber *f = cx->f;
    f->stacktop = f->stackstart = f->frame;
    f->frame = ((BenderStackFrame *) (f->data + f->frame - BENDER_FRAME_SIZE))->prevframe;
    cx->depth--;
}

/* JOP_TAILCALL to a known native callee: bender_fiber_funcframe_tail's work
 * for a fixed-arity, no-env callee. The current frame is replaced in place
 * (arguments move down to the frame base) and flagged TAILCALL. The caller
 * returns nf_G(...) from C and then decrements cx->depth; each native tail hop
 * counts against NF_DEPTH_MAX because C nesting does grow.
 * 0 replaced; 1 exit VM at `tpc`; 2 exit INTERRUPT at `tpc`. */
BENDER_NATIVE_INLINE_FN int nf_tail_enter(NfCtx *cx, BenderFunction *fn, int32_t argc,
                                          int32_t slotcount, uint32_t *tpc) {
    BenderFiber *f = cx->f;
    int32_t base, top, i;
    Bender *d;
    BenderStackFrame *h;
    if (nf_call_refused(cx)) return 1;
    base = f->frame;
    top = base + slotcount + BENDER_FRAME_SIZE;
    if (NF_UNLIKELY(top > f->capacity) && !bender_native_frame_grow(cx, top)) return 1;
    if (nf_poll(cx, tpc)) return 2;
    d = f->data;
    if (argc) memmove(d + base, d + f->stackstart, (size_t) argc * sizeof(Bender));
    for (i = base + argc; i < top; i++) d[i] = bender_wrap_nil();
    f->stacktop = f->stackstart = top;
    h = (BenderStackFrame *) (d + base - BENDER_FRAME_SIZE);
    h->func = fn;
    h->pc = fn->def->bytecode;
    h->env = NULL;
    h->flags |= BENDER_STACKFRAME_TAILCALL;
    cx->depth++;
    return 0;
}

#ifdef __cplusplus
}
#endif
#endif

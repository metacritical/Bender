/* AI-authored Candidate B for the opt-in Fibonacci descriptor: the same exact
 * ten-word CFG as Candidate A (native_fib_frame.c), executed by native C
 * recursion. Callee frames pushed inside one entry are virtual: their state
 * lives in C locals and is written to the fiber, VM-identically, only when
 * control leaves the executor. Nothing else can observe the fiber stack in
 * between; see "Why virtual frames are unobservable" below.
 *
 * Why virtual frames are unobservable. While the chain runs, this thread
 * executes only this file: no allocation, no Bender call, no callback, no
 * panic. The checks the VM performs per call are kept per call and in the
 * VM's order (overflow/maxstack refusal, stack growth, poll), and any of them
 * that would stop the VM writes every virtual frame before returning, so the
 * VM, collector, debugger, marshaller and scheduler only ever see real frames.
 *  - Poll: vm_poll_at runs before every call, exactly as JOP_CALL does, so
 *    quantum accounting and interrupt delivery are per call and in order.
 *  - Collection: the VM's push and return gates read only allocation
 *    accounting (vm_gc_due_at). This thread does not allocate inside the
 *    chain, and those counters belong to this thread's VM and fiber, so a
 *    gate that is false at entry stays false. Entry refuses when it is true.
 *  - Stack limits: maxstack and capacity are fixed inside the chain (growth
 *    is a VM exit), so the per-call checks reduce to one depth compare.
 *    stack_overflowed is set only by the red-zone handler for this thread's
 *    native stack; entry requires enough native headroom for the depth cap
 *    that this recursion cannot reach the red zone, so it too is fixed.
 *  - Observers that need real frames per call (breakpoints, tracing,
 *    profiling, NV2) are refused at entry, as in Candidate A.
 * Proof builds (NFF_AUDIT_MATERIALIZE) additionally write all frames before
 * every VM-equivalent poll and gate hook and re-run the GC gate there, so the
 * differential harness compares every intermediate state word for word. */
#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "native_activation_v2.h"
#include "native_fib_frame.h"
#include "vm_poll_impl.h"
#include "vm_gc_gate_impl.h"
#ifdef NV2_FRAME_ENABLED
#define NFF_NV2_ACTIVE() (NV2_FRAME_ENABLED() || nv2_count_load(&nv2_frame_total))
#else
#define NFF_NV2_ACTIVE() 0
#endif
#ifndef NFF_COUNT
#define NFF_COUNT(field) ((void)0)
#define NFF_POLL(f, pc) ((void)0)
#define NFF_GATE(f, kind, phase) ((void)0)
#endif
#endif

#if defined(BENDER_NATIVE_FIB_FRAME_SUPPORTED) && defined(BENDER_NATIVE_FIB_REC)

#define NFR_STRIDE (6 + BENDER_FRAME_SIZE) /* slots + header of one frame */
#define NFR_DEPTH_MAX 256                  /* virtual frames per entry */
#define NFR_STACK_NEED (128 * 1024)        /* native headroom for the cap */

enum { NFR_FRESH, NFR_AT_CALL, NFR_AFTER_RET };

typedef struct {
    BenderVM *v;
    BenderFiber *f;
    uint32_t *base;
    BenderFunction *self;
    int32_t root, top0;       /* entrance frame; index of level 1 */
    int kcall, kms, kcap;     /* calls allowed from levels below these */
    int quantum;              /* v->quantum at entry (fixed in the chain) */
    BenderNativeStep step;    /* exit kind once a level stops */
    uint32_t *exit_pc;
#ifdef NFF_AUDIT_MATERIALIZE
    struct { double n, first, second; int at, state; } lv[NFR_DEPTH_MAX + 1];
#endif
} NfrCtx;

/* A level's result and the quantum count after its calls, both doubles so
 * AArch64 returns them in two FP registers (no GPR/FP moves on the result
 * path). The count is an exact integer-valued double, int32-ranged as in the
 * VM; v->quantum_remaining is written back at every exit and, in proof
 * builds, before every hook. With no quantum the VM never decrements, so the
 * count starts at +inf and is never written back. A stop is a NaN result:
 * every real result here is a natural number. */
typedef double NfrCount;
typedef struct { double r; NfrCount q; } NfrRet;
#define NFR_STOP_RESULT __builtin_nan("")
#define NFR_STOPPED(x) ((x).r != (x).r)

/* Out of line and FP-strict: with no quantum the count is +inf, and a
 * conversion speculated above the test would raise FE_INVALID. */
__attribute__((noinline, cold))
static void nfr_sync_q(NfrCtx *c, NfrCount q) {
#pragma clang fp exceptions(strict)
    if (c->quantum) c->v->quantum_remaining = (int32_t)q;
}

static inline int32_t nfr_index(const NfrCtx *c, int k) {
    return k ? c->top0 + NFR_STRIDE * (k - 1) : c->root;
}

/* Write level k as the VM would hold it. FRESH: just pushed, PC 0 not yet
 * run. AT_CALL: suspended at (or parked before) the call at `site`; at site
 * 1 slot 4 already holds the first result. AFTER_RET: the call at `site`
 * returned and its result is stored; the old call PC is still saved.
 * The root (k = 0) is a real frame: its header and slots 0-2 are already
 * VM-exact (written at entry, or never touched since the VM ran it), and a
 * slot this chain has not yet produced keeps whatever the VM left there.
 * For the root, only the saved PC and the slots the chain itself produced
 * (3, and 4/5 once a call has returned) are written. */
__attribute__((noinline, cold))
static void nfr_write(NfrCtx *c, int k, double n, int state, int site, double first, double second) {
    Bender nil = bender_wrap_nil();
    Bender *s = c->f->data + nfr_index(c, k);
    BenderStackFrame *h = bender_stack_frame(s);
    uint32_t *pc = c->base + (site ? 7 : 5);
    if (k) {
        s[0] = bender_wrap_number(n);
        *h = (BenderStackFrame){
            .func = c->self, .pc = c->base, .env = NULL, .prevframe = nfr_index(c, k - 1), .flags = 0
        };
        if (state == NFR_FRESH) {
            s[1] = s[2] = s[3] = s[4] = s[5] = nil;
            return;
        }
        s[1] = bender_wrap_function(c->self);
        s[2] = bender_wrap_false();
        s[4] = site ? bender_wrap_number(first) : nil;
        s[5] = nil;
    }
    h->pc = pc;
    s[3] = bender_wrap_number(n - (site ? 2.0 : 1.0));
    if (site || state == NFR_AFTER_RET) s[4] = bender_wrap_number(first);
    if (site && state == NFR_AFTER_RET) s[5] = bender_wrap_number(second);
}

/* Publish level k as the current frame. */
static inline void nfr_top(NfrCtx *c, int k) {
    c->f->frame = nfr_index(c, k);
    c->f->stacktop = c->f->stackstart = k ? nfr_index(c, k) + NFR_STRIDE : c->top0;
}

#ifdef NFF_AUDIT_MATERIALIZE
/* Proof builds: write the whole chain, 0..k, and the quantum count before a
 * VM-equivalent hook. */
static void nfr_audit(NfrCtx *c, NfrCount q, int k, double n, int state, int site, double first,
                      double second) {
    nfr_sync_q(c, q);
    c->lv[k].n = n; c->lv[k].state = state; c->lv[k].at = site;
    c->lv[k].first = first; c->lv[k].second = second;
    for (int j = 0; j <= k; ++j)
        nfr_write(c, j, c->lv[j].n, c->lv[j].state, c->lv[j].at, c->lv[j].first, c->lv[j].second);
    nfr_top(c, k);
}
#define NFR_AUDIT(k, n, state, site, first, second) nfr_audit(c, q, k, n, state, site, first, second)
/* Hooks see the VM's view, so they exist only where it is materialized. */
#define NFR_POLL_HOOK(pc) NFF_POLL(c->f, pc)
/* After a return the parent is again suspended at its call, for the audit. */
#define NFR_AUDIT_RESUME(k, site) (c->lv[k].state = NFR_AT_CALL, c->lv[k].at = (site))
__attribute__((noinline, cold))
static void nfr_collect(void) { bender_native_alias_after_call(); }
/* The production chain cannot make this gate true (see the header comment);
 * the harness forces it from its hook, so re-run it here, as the VM would. */
#define NFR_AUDIT_GATE(kind, exitpc) do { \
        NFF_GATE(c->f, kind, 0); \
        int due_ = vm_gc_due_at(c->v, c->f); \
        if (due_) { NFF_COUNT(gc[(kind) - 1]); nfr_collect(); } \
        NFF_GATE(c->f, kind, 1); \
        if (due_) { c->step = BENDER_NATIVE_VM; c->exit_pc = (exitpc); goto audit_exit; } \
    } while (0)
#else
#define NFR_AUDIT(k, n, state, site, first, second) ((void)0)
#define NFR_POLL_HOOK(pc) ((void)0)
#define NFR_AUDIT_RESUME(k, site) ((void)0)
#define NFR_AUDIT_GATE(kind, exitpc) ((void)0)
#endif

/* One call site of level k, in JOP_CALL's order: overflow/maxstack refusal,
 * growth, then the poll (vm_poll_at, with the count in a register). A stop
 * before the call publishes this level at its unexecuted call PC; a stop
 * below writes it as a suspended parent. Either way the stop propagates. */
#define NFR_CALL(k, n, site, first, dst) do { \
        double child_ = (n) - ((site) ? 2.0 : 1.0); \
        uint32_t *callpc_ = c->base + ((site) ? 7 : 5); \
        (void)callpc_; \
        if (__builtin_expect((k) >= c->kcall, 0)) { \
            if ((k) < c->kms && (k) < NFR_DEPTH_MAX) NFF_COUNT(growth_exits); \
            c->step = BENDER_NATIVE_VM; \
            goto stop_here_##site; \
        } \
        NFR_AUDIT(k, n, NFR_AT_CALL, site, first, 0.0); \
        NFR_POLL_HOOK(callpc_); \
        if (bender_atomic_load_relaxed(&c->v->auto_suspend) || (q -= 1.0) <= 0.0) { \
            NFF_COUNT(park[site]); \
            c->step = BENDER_NATIVE_INTERRUPT; \
            goto stop_here_##site; \
        } \
        NFF_COUNT(push[site]); \
        NFR_AUDIT((k) + 1, child_, NFR_FRESH, 0, 0.0, 0.0); \
        NFR_AUDIT_GATE(1, c->base); \
        NfrRet r_ = nfr_level(c, (k) + 1, child_, q); \
        if (__builtin_expect(NFR_STOPPED(r_), 0)) goto stop_below_##site; \
        (dst) = r_.r; \
        q = r_.q; \
        NFF_COUNT(pop[site]); \
        NFR_AUDIT(k, n, NFR_AFTER_RET, site, first, (site) ? (dst) : 0.0); \
        NFR_AUDIT_GATE(2, callpc_ + 1); \
        NFR_AUDIT_RESUME(k, site); \
    } while (0)

/* The stop labels for both sites. Only the level that stops before its own
 * call publishes itself and the quantum count; ancestors just write. */
#define NFR_STOPS(k, n, first, STOP) \
    stop_here_0: \
        nfr_sync_q(c, q); \
        nfr_write(c, k, n, NFR_AT_CALL, 0, 0.0, 0.0); nfr_top(c, k); \
        c->exit_pc = c->base + 5; STOP; \
    stop_here_1: \
        nfr_sync_q(c, q); \
        nfr_write(c, k, n, NFR_AT_CALL, 1, first, 0.0); nfr_top(c, k); \
        c->exit_pc = c->base + 7; STOP; \
    stop_below_0: \
        nfr_write(c, k, n, NFR_AT_CALL, 0, 0.0, 0.0); STOP; \
    stop_below_1: \
        nfr_write(c, k, n, NFR_AT_CALL, 1, first, 0.0); STOP;

static NfrRet nfr_level(NfrCtx *c, int k, double n, NfrCount q) {
#pragma STDC FP_CONTRACT OFF
#pragma clang fp exceptions(strict)
    double first, second;
    if (n < 2.0) return (NfrRet){n, q};
    NFR_CALL(k, n, 0, first, first);
    NFR_CALL(k, n, 1, first, second);
    /* Same single addition, same operand order, as `add 3 4 5`. */
    return (NfrRet){first + second, q};
    NFR_STOPS(k, n, first, return ((NfrRet){NFR_STOP_RESULT, 0}))
#ifdef NFF_AUDIT_MATERIALIZE
audit_exit: /* the audit already wrote every frame, the count and the top */
    return (NfrRet){NFR_STOP_RESULT, 0};
#endif
}

/* Root level: a real frame, entered at PC 0 (start 0) or resumed after its
 * first call returned `first` (start 1). Returns 1 after a stop. */
static int nfr_root(NfrCtx *c, double n, int start, double first, NfrCount *qp,
                    double *firstp, double *secondp) {
#pragma STDC FP_CONTRACT OFF
#pragma clang fp exceptions(strict)
    const int k = 0;
    NfrCount q = *qp;
    double second;
    if (!start) NFR_CALL(k, n, 0, first, first);
    NFR_CALL(k, n, 1, first, second);
    *firstp = first;
    *secondp = second;
    *qp = q;
    return 0;
    NFR_STOPS(k, n, first, return 1)
#ifdef NFF_AUDIT_MATERIALIZE
audit_exit:
    return 1;
#endif
}

/* Native headroom: the chain must not reach this thread's red zone, whose
 * handler would set stack_overflowed where the VM would not. On a stack the
 * fiber does not map (the thread's own stack) the cap alone bounds use. */
static inline int nfr_stack_ok(BenderFiber *f) {
    char *base = f->shared_stack ? (char *)bender_vm.shared_stack_base : (char *)f->native_stack_base;
    char *lo = f->shared_stack ? (char *)bender_vm.shared_stack : (char *)f->native_stack;
    char *hi = f->shared_stack
        ? (char *)bender_vm.shared_stack_base + bender_vm.shared_stack_size
        : (char *)f->native_stack_base + f->native_stack_size;
    char *sp = (char *)__builtin_frame_address(0);
    if (!base || !lo || sp < base || sp >= hi) return 1; /* not this fiber's mapping */
    /* Inside the mapping: the red zone and hard guard [base, lo) refuse. */
    return sp >= lo && (size_t)(sp - lo) >= NFR_STACK_NEED;
}

static inline int nfr_count(int64_t room, int64_t need) {
    /* Levels k >= 0 with top0 + STRIDE*k + need <= room, clamped to the cap. */
    if (room < need) return 0;
    int64_t n = (room - need) / NFR_STRIDE + 1;
    return n > NFR_DEPTH_MAX ? NFR_DEPTH_MAX + 1 : (int)n;
}

__attribute__((noinline, visibility("hidden")))
BenderNativeStep bender_native_fib_frame_execute(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
#pragma STDC FP_CONTRACT OFF
/* The adoption add reads a real slot a debugger may have set to any number:
 * keep it the single, unmoved IEEE add the VM performs (no measured cost). */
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
            NFF_NV2_ACTIVE() || f->stack_overflowed ||
            f->stacktop != f->stackstart || vm_gc_due_at(v, f) ||
            !nff_fp_ok() || !nff_natural(s[0]) || !nfr_stack_ok(f))
        return BENDER_NATIVE_VM;
    NFF_COUNT(entries);
    Bender self_box = bender_wrap_function(self);
    double n = bender_unwrap_number(s[0]), first = 0.0, second = 0.0;
    int start = 0, retpc;
    Bender ret;
    NfrCtx c = {.v = v, .f = f, .base = base, .self = self};
    c.quantum = v->quantum != 0;
    NfrCount q = c.quantum ? (NfrCount)v->quantum_remaining : __builtin_inf();
    int64_t ms = (int64_t)f->maxstack < (int64_t)INT32_MAX - NFR_STRIDE + 1
        ? (int64_t)f->maxstack : (int64_t)INT32_MAX - NFR_STRIDE + 1;
    s[1] = self_box; /* lds 1 */
    if (n < 2.0) {
        s[2] = bender_wrap_true();
        ret = s[0];
        retpc = 3; /* ret 0 */
        goto return_root;
    }
    s[2] = bender_wrap_false(); /* lt 2 0 2 */

chain:
    c.root = root;
    c.top0 = f->stacktop;
    /* Overflow/maxstack refusal: child top < maxstack and no int32 wrap.
     * Growth: child top + one frame <= capacity. */
    c.kms = nfr_count(ms - c.top0, 1);
    c.kcap = nfr_count((int64_t)f->capacity - c.top0, NFR_STRIDE);
    c.kcall = c.kms < c.kcap ? c.kms : c.kcap;
    if (c.kcall > NFR_DEPTH_MAX) c.kcall = NFR_DEPTH_MAX;
#ifdef NFF_AUDIT_MATERIALIZE
    c.lv[0].n = n;
#endif
    if (nfr_root(&c, n, start, first, &q, &first, &second)) {
        *pc = c.exit_pc;
        return c.step;
    }
    s[3] = ret = bender_wrap_number(first + second); /* add 3 4 5 */
    s[4] = bender_wrap_number(first);
    s[5] = bender_wrap_number(second);
    frame->pc = base + 7;
    retpc = 9; /* ret 3 */

return_root:
    /* JOP_RETURN, natively, only into a real parent of this same closure
     * that is suspended at one of its two calls with the plain layout the
     * VM gives a callee (no pending arguments, no environment, no flags).
     * Anything else, including an entrance frame, is the stock RETURN. */
    {
        nfr_sync_q(&c, q); /* returns do not poll; every exit below sees it */
        int32_t p = frame->prevframe;
        Bender *ps = f->data + p;
        BenderStackFrame *ph = bender_stack_frame(ps);
        if (frame->flags || !p || root != p + NFR_STRIDE || ph->func != self || ph->env ||
                ph->flags || (ph->pc != base + 5 && ph->pc != base + 7)) {
            *pc = base + retpc;
            return BENDER_NATIVE_VM;
        }
        int site = ph->pc == base + 7;
        /* popframe (no environment to detach), then stack[A] = retval. The
         * return gate reads unchanged allocation accounting: still false. */
        f->stacktop = f->stackstart = root;
        f->frame = p;
        ps[4 + site] = ret;
        NFF_COUNT(pop[site]);
#ifdef NFF_AUDIT_MATERIALIZE
        NFF_GATE(f, 2, 0);
        int due = vm_gc_due_at(v, f);
        if (due) { NFF_COUNT(gc[1]); nfr_collect(); }
        NFF_GATE(f, 2, 1);
        if (due) { *pc = ph->pc + 1; return BENDER_NATIVE_VM; }
#endif
        root = p;
        s = ps;
        frame = ph;
        if (!site) {
            /* Continue at subim 3 0 2; the second call reads slot 1 as the
             * callee, which a debugger may have replaced. */
            if (bender_u64(s[1]) != bender_u64(self_box) || !nff_natural(s[0]) ||
                    !bender_checktype(ret, BENDER_NUMBER)) {
                *pc = base + 6;
                return BENDER_NATIVE_VM;
            }
            n = bender_unwrap_number(s[0]);
            first = bender_unwrap_number(ret);
            start = 1;
            goto chain;
        }
        /* add 3 4 5 needs a number in slot 4; then ret 3. */
        if (!bender_checktype(s[4], BENDER_NUMBER) || !bender_checktype(ret, BENDER_NUMBER)) {
            *pc = base + 8;
            return BENDER_NATIVE_VM;
        }
        s[3] = ret = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(ret));
        retpc = 9;
        goto return_root;
    }
}
#endif

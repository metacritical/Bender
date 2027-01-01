/* AI-authored private runtime for native-recursion executors: the parts of
 * Candidate B (native_fib_rec.c) that do not depend on the recursive
 * function's shape, shared with generated executors
 * (docs/internals/native-recursive-executor-design.md). Static image
 * contract only; no public ABI.
 *
 * A level is one virtual frame of the recursion. Level 0 is the real frame
 * the executor was entered on (or adopted); level k > 0 lives at
 * top0 + stride * (k - 1), where stride = slotcount + BENDER_FRAME_SIZE. */
#ifndef BENDER_NATIVE_REC_RUNTIME_H
#define BENDER_NATIVE_REC_RUNTIME_H

#ifndef BENDER_AMALG
#include <bender.h>
#include "state.h"
#include "fiber.h"
#endif
#include <limits.h>
#include <stdint.h>

/* Registry side of the generated recursive-executor contract
 * (native_rec_admit.c): 1 if `n` was published with a verified v1 shape. */
int bender_native_rec_vm_self(const BenderNativeCode *n);

/* Generated executors: up to 16 slots and any optimisation level (measured
 * -O0: ~151 KB for 256 levels of a 16-slot, arity-4 body). */
#define NRG_STACK_NEED (256 * 1024)

/* Match the compiler gate in bender-native-rec.h. A runtime without
 * frame-address support cannot certify headroom for a recursive chain.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#if !defined(__GNUC__) && !defined(__clang__)
static inline int nfr_stack_ok_need(BenderFiber *f, size_t need) {
    (void) f;
    (void) need;
    return 0;
}
#else
/* Helpers fold into each executor's hot code exactly as if written inline. */
#define NFR_INLINE __attribute__((always_inline))
#define NFR_DEPTH_MAX 256           /* virtual frames per entry */
#define NFR_STACK_NEED (128 * 1024) /* native headroom required for the cap */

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
} NfrCtx;

/* A level's result and the quantum count after its calls, both doubles so
 * AArch64 returns them in two FP registers (no GPR/FP moves on the result
 * path). The count is an exact integer-valued double, int32-ranged as in the
 * VM; v->quantum_remaining is written back at every exit and, in proof
 * builds, before every hook. With no quantum the VM never decrements, so the
 * count starts at +inf and is never written back. A stop is a NaN result:
 * an executor must admit only shapes whose real results are never NaN. */
typedef double NfrCount;
typedef struct { double r; NfrCount q; } NfrRet;
#define NFR_STOP_RESULT __builtin_nan("")
#define NFR_STOPPED(x) ((x).r != (x).r)

/* Out of line and FP-strict: with no quantum the count is +inf, and a
 * conversion speculated above the test would raise FE_INVALID. */
/* AI-authored: GCC ignores the clang pragma; its per-function equivalent
 * (as NXLS_STRICT_FP in tools/native-loop-strip.ben) keeps the conversion
 * below the test. */
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("trapping-math", "signaling-nans")))
#endif
__attribute__((noinline, cold))
static inline void nfr_sync_q(NfrCtx *c, NfrCount q) {
#if defined(__clang__)
#pragma clang fp exceptions(strict)
#endif
    if (c->quantum) c->v->quantum_remaining = (int32_t)q;
}

NFR_INLINE static inline int32_t nfr_index_s(const NfrCtx *c, int k, int32_t stride) {
    return k ? c->top0 + stride * (k - 1) : c->root;
}

/* Publish level k as the current frame. */
NFR_INLINE static inline void nfr_top_s(NfrCtx *c, int k, int32_t stride) {
    c->f->frame = nfr_index_s(c, k, stride);
    c->f->stacktop = c->f->stackstart = k ? nfr_index_s(c, k, stride) + stride : c->top0;
}

/* Native headroom: the chain must not reach this fiber's red zone, whose
 * handler would set stack_overflowed where the VM would not. Inside the
 * fiber's own mapping, the red zone and hard guard below the usable start
 * refuse. On a stack the fiber does not map (the thread's own stack) the
 * depth cap alone bounds use. */
static inline int nfr_stack_ok_need(BenderFiber *f, size_t need) { /* entry-only */
    char *base = f->shared_stack ? (char *)bender_vm.shared_stack_base : (char *)f->native_stack_base;
    char *lo = f->shared_stack ? (char *)bender_vm.shared_stack : (char *)f->native_stack;
    char *hi = f->shared_stack
        ? (char *)bender_vm.shared_stack_base + bender_vm.shared_stack_size
        : (char *)f->native_stack_base + f->native_stack_size;
    char *sp = (char *)__builtin_frame_address(0);
    if (!base || !lo || sp < base || sp >= hi) return 1; /* not this fiber's mapping */
    return sp >= lo && (size_t)(sp - lo) >= need;
}
static inline int nfr_stack_ok(BenderFiber *f) { return nfr_stack_ok_need(f, NFR_STACK_NEED); }

/* Levels k >= 0 with top0 + stride*k + need <= room, clamped to the cap. */
NFR_INLINE static inline int nfr_count_s(int64_t room, int64_t need, int32_t stride) {
    if (room < need) return 0;
    int64_t n = (room - need) / stride + 1;
    return n > NFR_DEPTH_MAX ? NFR_DEPTH_MAX + 1 : (int)n;
}

/* JOP_CALL's limits for a chain rooted at c->top0. Overflow/maxstack
 * refusal: child top < maxstack and no int32 wrap. Growth: child top plus
 * one frame <= capacity. `ms` is maxstack clamped by nfr_maxstack_s. */
NFR_INLINE static inline int64_t nfr_maxstack_s(BenderFiber *f, int32_t stride) {
    return (int64_t)f->maxstack < (int64_t)INT32_MAX - stride + 1
        ? (int64_t)f->maxstack : (int64_t)INT32_MAX - stride + 1;
}
NFR_INLINE static inline void nfr_limits_s(NfrCtx *c, BenderFiber *f, int64_t ms, int32_t stride) {
    c->kms = nfr_count_s(ms - c->top0, 1, stride);
    c->kcap = nfr_count_s((int64_t)f->capacity - c->top0, stride, stride);
    c->kcall = c->kms < c->kcap ? c->kms : c->kcap;
    if (c->kcall > NFR_DEPTH_MAX) c->kcall = NFR_DEPTH_MAX;
}
#endif /* GCC or Clang */

#endif

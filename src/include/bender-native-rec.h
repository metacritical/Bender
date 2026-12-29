/* AI-authored support for generated native-recursion executors
 * (docs/internals/native-recursive-executor-design.md). Optional AOT
 * contract like bender-native-poll.h: no VM layout is exposed. The VM-side
 * entry conditions live in bender_native_rec_admit; per-call polls use the
 * borrowed poll view. Generated code includes this after <bender.h>.
 *
 * A level is one virtual frame of the recursion. Level 0 is the real frame
 * the executor entered (or adopted); level k > 0 lives at
 * top0 + stride * (k - 1), stride = slotcount + BENDER_FRAME_SIZE. */
#ifndef BENDER_NATIVE_REC_H_defined
#define BENDER_NATIVE_REC_H_defined
#include <bender.h>
#include <bender-native-poll.h>
#include <limits.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* 1 when the current frame of `f`, entered at PC 0, may run natively; then
 * *view is the poll view for the chain. */
BENDER_API int bender_native_rec_admit(BenderFiber *f, BenderNativePollView *view);
/* Publish a generated recursive executor (records the recursive contract, then
 * bender_native_registry_add). */
BENDER_API void bender_native_rec_registry_add(const BenderNativeCode *n);

/* The generated executors use GCC/Clang extensions; the runtime also includes
 * this header on targets that only provide the admission and registry APIs. */
#if defined(__GNUC__) || defined(__clang__)

#define NRG_DEPTH_MAX 256 /* virtual frames per entry (matches the admit headroom) */
#define NRG_ARRAYS_MAX 4  /* array parameters of an extended plan */
#define NRG_INLINE __attribute__((always_inline)) static inline
#define NRG_FRAME(s) ((BenderStackFrame *)((s) - BENDER_FRAME_SIZE))

/* Proof-only event counts (entries, pushes and pops per site, parks, growth
 * exits). Absent from production code; a differential harness that defines
 * NRG_PROOF_COUNTS supplies nrg_proof_count. */
enum { NRG_EV_ENTRY, NRG_EV_PUSH, NRG_EV_POP, NRG_EV_PARK, NRG_EV_GROWTH };
#ifdef NRG_PROOF_COUNTS
void nrg_proof_count(int event, int site);
#define NRG_COUNT(event, site) nrg_proof_count((event), (site))
#else
#define NRG_COUNT(event, site) ((void)0)
#endif

typedef struct {
    BenderFiber *f;
    uint32_t *base;
    BenderFunction *self;
    int32_t root, top0;       /* entrance frame; index of level 1 */
    int kcall, kms, kcap;     /* calls allowed from levels below these */
    int quantum;              /* *view.quantum at entry (fixed in the chain) */
    BenderNativeStep step;    /* exit kind once a level stops */
    uint32_t *exit_pc;
    BenderNativePollView view;
    /* Extended plans (AI-authored, Phase 3d): array element reads, which are
     * JOP_CALL_1's container path, need the level's stacktop below maxstack:
     * levels below kread qualify. arr[] holds the chain's array parameters
     * (never reassigned and passed through by every self-call). */
    int kread;
    BenderArray *arr[NRG_ARRAYS_MAX];
} NrgCtx;

/* Result and quantum count, both doubles: AArch64 returns them in two FP
 * registers. The count is an exact integer-valued double (int32 range, as
 * the VM's), +inf when the quantum is off, so a NaN count means "stopped"
 * and every double, NaN included, remains a valid result. */
typedef double NrgCount;
typedef struct { double r; NrgCount q; } NrgRet;
#define NRG_STOP_COUNT __builtin_nan("")
#define NRG_STOPPED(x) ((x).q != (x).q)

/* Out of line and FP-strict: a conversion of +inf speculated above the test
 * would raise FE_INVALID. */
/* AI-authored: GCC ignores the clang pragma; its per-function equivalent
 * (as NXLS_STRICT_FP in tools/native-loop-strip.ben) keeps the conversion
 * below the test. */
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("trapping-math", "signaling-nans")))
#endif
__attribute__((noinline, cold)) static inline void nrg_sync_q(NrgCtx *c, NrgCount q) {
#if defined(__clang__)
#pragma clang fp exceptions(strict)
#endif
    if (c->quantum) *c->view.remaining = (int32_t)q;
}

/* JOP_CALL's poll, with the count in a register: the same short-circuit as
 * vm_poll_at (an interrupt does not decrement). At an expiry the chain stops;
 * the VM's own exit path then applies the uncontested refill when it can
 * (measured: calling bender_native_quantum_refill here instead gains nothing
 * on fib and costs ~17 us per fib(20) with the refill switched off). */
NRG_INLINE int nrg_poll(const NrgCtx *c, NrgCount *q) {
    return __atomic_load_n(c->view.auto_suspend, __ATOMIC_RELAXED) || (*q -= 1.0) <= 0.0;
}

NRG_INLINE int32_t nrg_index(const NrgCtx *c, int k, int32_t stride) {
    return k ? c->top0 + stride * (k - 1) : c->root;
}

/* Publish level k as the current frame. */
NRG_INLINE void nrg_top(NrgCtx *c, int k, int32_t stride) {
    c->f->frame = nrg_index(c, k, stride);
    c->f->stacktop = c->f->stackstart = k ? nrg_index(c, k, stride) + stride : c->top0;
}

/* Levels k >= 0 with top0 + stride*k + need <= room, clamped to the cap. */
NRG_INLINE int nrg_count(int64_t room, int64_t need, int32_t stride) {
    if (room < need) return 0;
    int64_t n = (room - need) / stride + 1;
    return n > NRG_DEPTH_MAX ? NRG_DEPTH_MAX + 1 : (int)n;
}

/* JOP_CALL's limits for a chain rooted at c->top0: overflow/maxstack
 * refusal (child top < maxstack, no int32 wrap), then growth (child top plus
 * `need` slots <= capacity, where `need` covers pushed arguments and frame). */
NRG_INLINE void nrg_limits(NrgCtx *c, BenderFiber *f, int32_t stride, int32_t arity) {
    int64_t ms = (int64_t)f->maxstack < (int64_t)INT32_MAX - stride + 1
        ? (int64_t)f->maxstack : (int64_t)INT32_MAX - stride + 1;
    c->top0 = f->stacktop;
    /* JOP_CALL refuses when the callee's stacktop (stackstart + nargs, and a
     * self-call passes exactly `arity`) exceeds maxstack. */
    c->kms = nrg_count(ms - c->top0, arity > 0 ? arity : 1, stride);
    c->kcap = nrg_count((int64_t)f->capacity - c->top0, stride, stride);
    c->kcall = c->kms < c->kcap ? c->kms : c->kcap;
    if (c->kcall > NRG_DEPTH_MAX) c->kcall = NRG_DEPTH_MAX;
    /* Level k's own stacktop, top0 + stride * k, is below maxstack. */
    c->kread = nrg_count(ms - c->top0, 1, stride);
}

/* Integer quantum count inside an extended plan's level (AI-authored,
 * Phase 3d): a one-cycle decrement where the double count costs an FP add
 * per poll on the loop-carried path. With the quantum off the count is a
 * large sentinel; reaching zero then only re-arms it, so no poll ever trips
 * on the count, exactly as with +inf. The ABI between levels stays the
 * double count. */
#define NRG_QI_OFF INT64_C(0x4000000000000000)
NRG_INLINE int64_t nrg_qi(const NrgCtx *c, NrgCount q) {
    return c->quantum ? (int64_t)q : NRG_QI_OFF;
}
NRG_INLINE NrgCount nrg_qd(const NrgCtx *c, int64_t q) {
    return c->quantum ? (NrgCount)q : __builtin_inf();
}
/* JOP_CALL's and the back edge's poll (vm_poll_at): an interrupt does not
 * decrement. Fully inline, so the count stays in a register. */
NRG_INLINE int nrg_poll_i(const NrgCtx *c, int64_t *q) {
    if (__atomic_load_n(c->view.auto_suspend, __ATOMIC_RELAXED)) return 1;
    if (__builtin_expect(--*q > 0, 1)) return 0;
    if (c->quantum) return 1;
    *q = NRG_QI_OFF;
    return 0;
}

/* An exact int32 value other than -0.0: the :i32 kind of extended plans.
 * Its arithmetic never produces -0.0 (round to nearest, the admitted mode). */
NRG_INLINE int nrg_isi32(double x) {
    if (!(__builtin_isgreaterequal(x, -2147483648.0) && __builtin_islessequal(x, 2147483647.0)))
        return 0;
    int32_t i = (int32_t)x;
    return (double)i == x && (i != 0 || !__builtin_signbit(x));
}
NRG_INLINE int nrg_isi32_box(Bender x) {
    return bender_checktype(x, BENDER_NUMBER) && nrg_isi32(bender_unwrap_number(x));
}
/* bender_checktype(x, BENDER_NUMBER), with the finite case decided on the
 * integer side first under NaN boxing (a value whose exponent is not all
 * ones is a number). */
#ifdef BENDER_NANBOX_64
NRG_INLINE int nrg_isnumber(Bender x) {
    return __builtin_expect((x.u64 & UINT64_C(0x7FF0000000000000)) != UINT64_C(0x7FF0000000000000), 1) ||
           bender_checktype(x, BENDER_NUMBER);
}
#else
#define nrg_isnumber(x) bender_checktype((x), BENDER_NUMBER)
#endif

/* The VM's masked int32 shifts (src/core/util.h): never shift a negative
 * value or by 32. */
NRG_INLINE int32_t nrg_shift_signed(uint32_t u) {
    return (int32_t)(u <= INT32_MAX ? (int64_t)u : (int64_t)u - INT64_C(4294967296));
}
NRG_INLINE int32_t nrg_shl32(int32_t x, int32_t n) {
    return nrg_shift_signed((uint32_t)((uintmax_t)(uint32_t)x << ((uint32_t)n & 31u)));
}
NRG_INLINE int32_t nrg_shr32(int32_t x, int32_t n) {
    uint32_t k = (uint32_t)n & 31u, u = (uint32_t)x;
    uint32_t r = (uint32_t)((uintmax_t)u >> k);
    if (x < 0 && k) r |= (uint32_t)((uintmax_t)UINT32_MAX << (32u - k));
    return nrg_shift_signed(r);
}

/* Entry: admission, poll view and quantum count. 0 refuses (no effects). */
NRG_INLINE int nrg_enter(NrgCtx *c, BenderFiber *f, BenderFuncDef *d, NrgCount *q) {
    if (!bender_native_rec_admit(f, &c->view)) return 0;
    c->f = f;
    c->base = d->bytecode;
    c->root = f->frame;
    c->self = NRG_FRAME(f->data + f->frame)->func;
    c->quantum = *c->view.quantum != 0;
    *q = c->quantum ? (NrgCount)*c->view.remaining : __builtin_inf();
    return 1;
}

#endif
#ifdef __cplusplus
}
#endif
#endif

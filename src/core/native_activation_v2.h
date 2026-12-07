/* AI-authored internal activation/ledger engine. Not an installed API.
 * Entry accepts only trusted runtime observations; transactional frame serial
 * installation is the next increment, not implemented by this reservation.
 * No executor dispatch exists yet. The driver supplies a
 * runtime-observed committed frame; never accept this observation from code.
 */
#ifndef BENDER_NATIVE_ACTIVATION_V2_H
#define BENDER_NATIVE_ACTIVATION_V2_H
#include <bender-native-v2.h>
#ifndef BENDER_AMALG
#include "native_registry_v2.h"
#include "native_atomic_v2.h"
#endif
typedef enum {
    NV2_FRESH, NV2_READY, NV2_PENDING, NV2_CONSUMED, NV2_RETURNED, NV2_FRAME_READY,
    NV2_SUSPENDED, NV2_DEOPT_ONLY, NV2_RETIRED, NV2_ABANDONED
} BenderNativePhaseV2;
typedef struct {
    BenderFiber *fiber;
    BenderFuncDef *definition;
    int32_t frame_offset;
    uint32_t pc;
    uint64_t vm, owner, generation, stack, frame, descriptor, epoch;
} BenderNativeObservationV2;
typedef struct BenderNativeActivationV2 BenderNativeActivationV2;
/* Automatic facade: recovery must retain the sidecar, never this pointer. */
struct BenderNativeInvocationV2 { unsigned char identity; };
struct BenderNativeActivationV2 {
    BenderNativeActivationV2 *previous, *registry_next, *owned_next;
    int owned;
    const BenderNativeBindingV2 *binding;
    const BenderNativeCodeV2 *code;
    BenderNativeExecutorV2 execute;
    void *thread;
    uint64_t suspension;
    int parked;
    BenderNativeInvocationV2 *facade;
    BenderNativeObservationV2 origin, target;
    uint64_t activation, invocation, last_invocation, last_generation;
    BenderNativePhaseV2 phase;
    BenderNativeTokenV2 pending;
    uint32_t pending_pc;
    int running, emitted;
    BenderNativeExitV2 emitted_exit;
};
/* Cold reservation owns storage until discard, including after unwind. No
 * automatic activation is accepted on the runtime entry route. Discard only
 * after the executor and all driver/cookie references detach. Retired and
 * abandoned records are otherwise retained to quiescent VM teardown, after
 * recovery records detach. No recovery code dereferences the facade. */
BenderNativeActivationV2 *bender_native_activation_v2_reserve(
    BenderNativeInvocationV2 *, const BenderNativeObservationV2 *);
void bender_native_activation_v2_discard(BenderNativeActivationV2 *);
/* Synthetic ledger driver seam; runtime entry uses reserve above.
 * Sidecar storage must be zero-initialized before first use, or normally
 * retired before reuse; it must not occur anywhere in the current TLS chain.
 * Available only to synthetic tests. Runtime code cannot enter through this
 * caller-storage seam. Return false before entry if IDs cannot be reserved. */
#ifdef BENDER_NATIVE_V2_TEST
int bender_native_activation_v2_begin(BenderNativeActivationV2 *,
    BenderNativeInvocationV2 *, const BenderNativeObservationV2 *);
#endif
int bender_native_activation_v2_authority(BenderNativeInvocationV2 *);
/* Runtime publication seam: observes already materialized slots and PC. */
void bender_native_activation_v2_publish(BenderNativeInvocationV2 *,
    const BenderNativeObservationV2 *);
void bender_native_activation_v2_pending(BenderNativeInvocationV2 *,
    const BenderNativeObservationV2 *, BenderNativeTokenV2 *);
void bender_native_activation_v2_frame(BenderNativeInvocationV2 *,
    const BenderNativeObservationV2 *, const BenderNativeObservationV2 *);
/* Explicitly suspend before any allocating, callback, finalizer or VM seam.
 * Value cookies are single-use and never contain dereferenceable authority. */
typedef struct { uint64_t activation, serial; } BenderNativeCookieV2;
uint64_t bender_native_activation_v2_vm(void);
BenderNativeCookieV2 bender_native_activation_v2_suspend(BenderNativeInvocationV2 *,
    const BenderNativeObservationV2 *);
int bender_native_activation_v2_resume(BenderNativeCookieV2,
    BenderNativeInvocationV2 *, const BenderNativeObservationV2 *);
void bender_native_activation_v2_park(void);
void bender_native_activation_v2_unpark(BenderNativeActivationV2 *);
void bender_native_activation_v2_abandon(BenderNativeActivationV2 *);
#ifdef BENDER_NATIVE_EXECUTORS
uint64_t bender_native_activation_v2_fiber_id(BenderFiber *);
void bender_native_activation_v2_fiber_clear(BenderFiber *);
void bender_native_activation_v2_try(BenderTryState *, int);
void bender_native_activation_v2_unwind(void);
void bender_native_activation_v2_switch(BenderFiber *, int);
void bender_native_activation_v2_await(void);
void bender_native_activation_v2_snapshot(BenderVM *);
void bender_native_activation_v2_init(void);
void bender_native_activation_v2_deinit(void);
uint64_t bender_native_frame_v2_lookup(BenderFiber *, int32_t);
void bender_native_frame_v2_push(BenderFiber *, int32_t);
void bender_native_frame_v2_pop(BenderFiber *);
extern size_t nv2_attachment_total, nv2_frame_total;
size_t bender_native_v2_attachment_fast_count(void);
#define NV2_FRAME_ENABLED() nv2_count_load(&nv2_attachment_total)
int bender_native_frame_v2_funcframe(BenderFiber *, BenderFunction *);
void bender_native_frame_v2_reset_begin(BenderFiber *);
void bender_native_frame_v2_reset_end(BenderFiber *, int);
int bender_native_frame_v2_reset_pending(BenderFiber *);
/* Two relaxed gate loads are acceptable on this cold reset path. */
#define NV2_RESET_BEGIN(f) do { if (NV2_FRAME_ENABLED()) bender_native_frame_v2_reset_begin(f); } while (0)
#ifdef BENDER_NATIVE_RESET_MUTATE_LATE
#define NV2_RESET_DESTRUCT(f) do { fiber_reset(f); NV2_RESET_BEGIN(f); } while (0)
#else
#define NV2_RESET_DESTRUCT(f) do { NV2_RESET_BEGIN(f); fiber_reset(f); } while (0)
#endif
#define NV2_RESET_END(f, ok) bender_native_frame_v2_reset_end(f, ok)
#define NV2_FRAME_ENTER(f, fn) do { if (NV2_FRAME_ENABLED() && !bender_native_frame_v2_reset_pending(f)) return bender_native_frame_v2_funcframe(f, fn); } while (0)
#define NV2_FRAME_PUSH(f) do { if (NV2_FRAME_ENABLED()) bender_native_frame_v2_push(f, (f)->stackstart); } while (0)
/* Even after the last attachment disappears, retire previously issued IDs. */
#define NV2_FRAME_POP(f) do { if (nv2_count_load(&nv2_frame_total)) bender_native_frame_v2_pop(f); } while (0)
void *bender_native_frame_v2_tail_begin(BenderFiber *);
void bender_native_frame_v2_tail_end(BenderFiber *, void *);
#ifdef BENDER_NATIVE_TAIL_MUTATE_LATE
#define NV2_TAIL_BEGIN(f) void *nv2_tail = NULL
#else
#define NV2_TAIL_BEGIN(f) void *nv2_tail = NV2_FRAME_ENABLED() ? bender_native_frame_v2_tail_begin(f) : NULL
#endif
#define NV2_FRAME_TAIL(f) do { if (nv2_count_load(&nv2_frame_total)) bender_native_frame_v2_tail_end(f, nv2_tail); } while (0)
/* AI-authored (P3h): call-site guards for the hooks run on every fiber
 * switch and protected call (vm.c). Each hook returns at once when its guard
 * is false, so skipping the out-of-line call is exact: the switch hook and a
 * restoring try do nothing without the VM's recovery registry, and an
 * entering try does nothing unless an activation runs (nv2_top), which is
 * always in the VM's activation registry. */
#define NV2_SWITCH(f, load) do { if (bender_vm.native_v2_recovery) \
    bender_native_activation_v2_switch((f), (load)); } while (0)
#define NV2_TRY(s, restore) do { if ((restore) ? bender_vm.native_v2_recovery != NULL \
        : bender_vm.native_v2_activations != NULL) \
    bender_native_activation_v2_try((s), (restore)); } while (0)
#else
#define NV2_RESET_BEGIN(f) ((void)0)
#define NV2_RESET_DESTRUCT(f) fiber_reset(f)
#define NV2_RESET_END(f, ok) ((void)0)
#define NV2_FRAME_ENTER(f, fn) ((void)0)
#define NV2_FRAME_PUSH(f) ((void)0)
#define NV2_FRAME_POP(f) ((void)0)
#define NV2_FRAME_TAIL(f) ((void)0)
#define NV2_TAIL_BEGIN(f) ((void)0)
#define bender_native_activation_v2_fiber_clear(f) ((void)0)
#define bender_native_activation_v2_try(s, r) ((void)0)
#define bender_native_activation_v2_unwind() ((void)0)
#define bender_native_activation_v2_switch(f, r) ((void)0)
#define NV2_SWITCH(f, load) ((void)0)
#define NV2_TRY(s, restore) ((void)0)
#define bender_native_activation_v2_await() ((void)0)
#define bender_native_activation_v2_snapshot(other) ((void)0)
#define bender_native_activation_v2_init() ((void)0)
#define bender_native_activation_v2_deinit() ((void)0)
#endif
#ifdef BENDER_NATIVE_V2_TEST
void bender_native_activation_v2_test_exhaust(int);
void bender_native_activation_v2_test_allocation_fail(int);
#endif
void bender_native_activation_v2_emit(BenderNativeInvocationV2 *, uint32_t,
    const BenderNativeObservationV2 *, const BenderNativeTokenV2 *, BenderNativeExitV2 *);
void bender_native_activation_v2_finish(BenderNativeActivationV2 *, uint32_t,
    const BenderNativeObservationV2 *, const BenderNativeExitV2 *);
#endif

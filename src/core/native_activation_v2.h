/* AI-authored internal activation/ledger engine. Not an installed API.
 * No executor dispatch or recovery hooks exist yet. The driver supplies a
 * runtime-observed committed frame; never accept this observation from code.
 */
#ifndef BENDER_NATIVE_ACTIVATION_V2_H
#define BENDER_NATIVE_ACTIVATION_V2_H
#include <bender-native-v2.h>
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
    BenderNativeActivationV2 *previous;
    BenderNativeInvocationV2 *facade;
    BenderNativeObservationV2 origin, target;
    uint64_t activation, invocation, last_invocation, last_generation;
    BenderNativePhaseV2 phase;
    BenderNativeTokenV2 pending;
    uint32_t pending_pc;
    int running, emitted;
    BenderNativeExitV2 emitted_exit;
};
/* Sidecar storage must be zero-initialized before first use, or normally
 * retired before reuse; it must not occur anywhere in the current TLS chain.
 * Caller owns it until normal finish; later recovery will own its life.
 * Return false before entry if IDs cannot be reserved. */
int bender_native_activation_v2_begin(BenderNativeActivationV2 *,
    BenderNativeInvocationV2 *, const BenderNativeObservationV2 *);
int bender_native_activation_v2_authority(BenderNativeInvocationV2 *);
/* Runtime publication seam: observes already materialized slots and PC. */
void bender_native_activation_v2_publish(BenderNativeInvocationV2 *,
    const BenderNativeObservationV2 *);
void bender_native_activation_v2_pending(BenderNativeInvocationV2 *,
    const BenderNativeObservationV2 *, BenderNativeTokenV2 *);
void bender_native_activation_v2_frame(BenderNativeInvocationV2 *,
    const BenderNativeObservationV2 *, const BenderNativeObservationV2 *);
/* Re-key is internal plumbing for later resume; no suspension API yet. */
int bender_native_activation_v2_rekey(BenderNativeInvocationV2 *,
    const BenderNativeObservationV2 *);
void bender_native_activation_v2_emit(BenderNativeInvocationV2 *, uint32_t,
    const BenderNativeObservationV2 *, const BenderNativeTokenV2 *, BenderNativeExitV2 *);
void bender_native_activation_v2_finish(BenderNativeActivationV2 *, uint32_t,
    const BenderNativeObservationV2 *, const BenderNativeExitV2 *);
#endif

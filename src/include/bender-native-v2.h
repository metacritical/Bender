/* AI-authored major-2 native ABI. Metadata is copied; executable code and
 * its owning DSO must remain live until process exit. No execution API yet. */
#ifndef BENDER_NATIVE_V2_H
#define BENDER_NATIVE_V2_H
#include <bender.h>
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define BENDER_NATIVE_V2_ABI 2u
#define BENDER_NATIVE_V2_OK 0u
#define BENDER_NATIVE_V2_ERROR 2u
#define BENDER_NATIVE_V2_UNAVAILABLE 3u
#define BENDER_NATIVE_V2_BOUND_POLL 1u
#define BENDER_NATIVE_V2_CHECKED_FRAME 2u
#define BENDER_NATIVE_V2_CALLBACK 4u
#define BENDER_NATIVE_V2_PRIVATE 8u
#define BENDER_NATIVE_V2_CALL 1u
#define BENDER_NATIVE_V2_BACKEDGE 2u
#define BENDER_NATIVE_V2_EXPLICIT 3u
#define BENDER_NATIVE_V2_FUNC_FLAGS_MASK 0x7fffffffu
/* Existing v1 attachments refuse v2 registration without replacement. */
#define BENDER_NATIVE_V2_CONFLICT 4u
typedef struct BenderNativeInvocationV2 BenderNativeInvocationV2;
typedef struct { uint64_t vm_id, generation, owner_id, invocation_id, activation_id; } BenderNativeHandleV2;
typedef struct { uint64_t invocation_id, generation, frame_serial, descriptor_id, sequence, activation_id; } BenderNativeTokenV2;
typedef struct { uint64_t vm_id, activation_id, suspension_id; } BenderNativeSuspendV2;
typedef struct {
    BenderFiber *fiber;
    BenderFuncDef *definition;
    uint32_t entry_pc, reserved;
    uint64_t frame_serial, descriptor_id;
} BenderNativeViewV2;
typedef struct {
    uint32_t abi, size, reason, pc;
    uint64_t invocation_id, generation, frame_serial, descriptor_id, token_sequence;
    uint32_t cause, flags;
    uint64_t reserved[2];
} BenderNativeExitV2;
typedef uint32_t (*BenderNativeExecutorV2)(BenderNativeInvocationV2 *, BenderNativeExitV2 *);
typedef struct { uint32_t pc, kind, reserved; } BenderNativePollSiteV2;
typedef struct {
    uint32_t abi, size, capabilities, environments_length;
    BenderNativeExecutorV2 execute;
    const uint32_t *words;
    const BenderNativeConstant *constants;
    const uint64_t *region_mask, *known_capture_mask;
    const BenderNativePollSiteV2 *poll_sites;
    int32_t length, slotcount, arity, min_arity, max_arity, flags;
    int32_t constants_length, region_mask_words;
    uint32_t shift_boundary_contract, poll_sites_length;
} BenderNativeCodeV2;
typedef struct {
    uint32_t abi, size, capabilities, reserved;
    uint64_t descriptor_id;
    BenderNativeExecutorV2 execute;
} BenderNativePrivateSpecV2;
/* Returns ABI=2 on supported native builds, zero otherwise. */
BENDER_API uint32_t bender_native_v2_registration_abi(void);
BENDER_API uint32_t bender_native_register_v2(BenderFunction *, const BenderNativeCodeV2 *, uint64_t *);
/* Cold admission query for a rooted definition owned by this thread.
 * Revalidates its explicit attachment, discarding a stale sidecar. Zero
 * means no current explicit V2 owner. This is not an execution lease. */
BENDER_API uint64_t bender_native_v2_attached(BenderFuncDef *definition);
BENDER_API uint32_t bender_native_registry_add_v2(const BenderNativeCodeV2 *, uint64_t *);
BENDER_API uint32_t bender_native_private_register_v2(const BenderNativePrivateSpecV2 *, uint64_t *);
/* The registration ABI is unavailable on 32-bit targets. */
#if defined(BENDER_64) || defined(BENDER_NATIVE_EXECUTORS)
#if defined(__cplusplus)
#define BNV2_ASSERT(c) static_assert(c, #c)
#define BNV2_ALIGN(t) alignof(t)
#elif defined(_MSC_VER) && (!defined(__STDC_VERSION__) || __STDC_VERSION__ < 201112L)
/* Keep the ABI checks active for clients using cl's default C mode. */
#define BNV2_ASSERT_NAME_(id) bender_native_v2_assert_##id
#define BNV2_ASSERT_NAME(id) BNV2_ASSERT_NAME_(id)
#define BNV2_ASSERT(c) typedef char BNV2_ASSERT_NAME(__COUNTER__)[(c) ? 1 : -1]
#define BNV2_ALIGN(t) __alignof(t)
#else
#define BNV2_ASSERT(c) _Static_assert(c, #c)
#define BNV2_ALIGN(t) _Alignof(t)
#endif
BNV2_ASSERT(sizeof(void *) == 8);
BNV2_ASSERT(BNV2_ALIGN(uint64_t) == 8);
BNV2_ASSERT(sizeof(BenderNativeHandleV2) == 40);
BNV2_ASSERT(sizeof(BenderNativeTokenV2) == 48);
BNV2_ASSERT(sizeof(BenderNativeSuspendV2) == 24);
BNV2_ASSERT(sizeof(BenderNativeExitV2) == 80);
BNV2_ASSERT(BNV2_ALIGN(BenderNativeExitV2) == 8);
#define BNV2_OFF(t, f, n) BNV2_ASSERT(offsetof(t, f) == n)
BNV2_OFF(BenderNativeExitV2, abi, 0);
BNV2_OFF(BenderNativeExitV2, size, 4);
BNV2_OFF(BenderNativeExitV2, reason, 8);
BNV2_OFF(BenderNativeExitV2, pc, 12);
BNV2_OFF(BenderNativeExitV2, invocation_id, 16);
BNV2_OFF(BenderNativeExitV2, generation, 24);
BNV2_OFF(BenderNativeExitV2, frame_serial, 32);
BNV2_OFF(BenderNativeExitV2, descriptor_id, 40);
BNV2_OFF(BenderNativeExitV2, token_sequence, 48);
BNV2_OFF(BenderNativeExitV2, cause, 56);
BNV2_OFF(BenderNativeExitV2, flags, 60);
BNV2_OFF(BenderNativeExitV2, reserved, 64);
BNV2_ASSERT(sizeof(BenderNativePollSiteV2) == 12);
BNV2_ASSERT(BNV2_ALIGN(BenderNativePollSiteV2) == 4);
BNV2_ASSERT(sizeof(BenderNativeCodeV2) == 104);
BNV2_ASSERT(sizeof(BenderNativeViewV2) == 40);
BNV2_OFF(BenderNativeViewV2, fiber, 0);
BNV2_OFF(BenderNativeViewV2, definition, 8);
BNV2_OFF(BenderNativeViewV2, entry_pc, 16);
BNV2_OFF(BenderNativeViewV2, reserved, 20);
BNV2_OFF(BenderNativeViewV2, frame_serial, 24);
BNV2_OFF(BenderNativeViewV2, descriptor_id, 32);
BNV2_OFF(BenderNativeCodeV2, abi, 0);
BNV2_OFF(BenderNativeCodeV2, size, 4);
BNV2_OFF(BenderNativeCodeV2, capabilities, 8);
BNV2_OFF(BenderNativeCodeV2, environments_length, 12);
BNV2_OFF(BenderNativeCodeV2, slotcount, 68);
BNV2_OFF(BenderNativeCodeV2, arity, 72);
BNV2_OFF(BenderNativeCodeV2, min_arity, 76);
BNV2_OFF(BenderNativeCodeV2, max_arity, 80);
BNV2_OFF(BenderNativeCodeV2, flags, 84);
BNV2_OFF(BenderNativeCodeV2, constants_length, 88);
BNV2_OFF(BenderNativeCodeV2, region_mask_words, 92);
BNV2_ASSERT(sizeof(BenderNativePrivateSpecV2) == 32);
BNV2_ASSERT(BNV2_ALIGN(BenderNativeCodeV2) == 8);
BNV2_ASSERT(BNV2_ALIGN(BenderNativeViewV2) == 8);
BNV2_OFF(BenderNativeCodeV2, execute, 16);
BNV2_OFF(BenderNativeCodeV2, words, 24);
BNV2_OFF(BenderNativeCodeV2, constants, 32);
BNV2_OFF(BenderNativeCodeV2, region_mask, 40);
BNV2_OFF(BenderNativeCodeV2, known_capture_mask, 48);
BNV2_OFF(BenderNativeCodeV2, poll_sites, 56);
BNV2_OFF(BenderNativeCodeV2, length, 64);
BNV2_OFF(BenderNativeCodeV2, shift_boundary_contract, 96);
BNV2_OFF(BenderNativeCodeV2, poll_sites_length, 100);
#undef BNV2_OFF
#undef BNV2_ASSERT
#undef BNV2_ALIGN
#undef BNV2_ASSERT_NAME
#undef BNV2_ASSERT_NAME_
#endif
#ifdef __cplusplus
}
#endif
#endif

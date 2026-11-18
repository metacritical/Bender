/* AI-authored optional private numeric-call extension. Public native executor
 * descriptors and their execute signatures are unchanged. All registered
 * specs, descriptors and callbacks must have immutable executable lifetime.
 * As in the interpreter, active frame function/definition pointers and the
 * bytecode allocation/extent must remain stable; in-place word/boxed-value
 * mutations are revalidated, not arbitrary replacement of active storage. */
#ifndef BENDER_NATIVE_PRIVATE_H_defined
#define BENDER_NATIVE_PRIVATE_H_defined

#include <bender.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BENDER_NATIVE_PRIVATE_ABI_VERSION 1u

typedef enum {
    BENDER_NATIVE_PRIVATE_CALLER = 1,
    BENDER_NATIVE_PRIVATE_LEAF = 2
} BenderNativePrivateRole;

typedef enum {
    BENDER_NATIVE_PRIVATE_EMPTY,
    BENDER_NATIVE_PRIVATE_PRODUCED,
    BENDER_NATIVE_PRIVATE_PUSHED,
    BENDER_NATIVE_PRIVATE_ARGS,
    BENDER_NATIVE_PRIVATE_RESULT
} BenderNativePrivateState;

typedef struct BenderNativePrivateSpec BenderNativePrivateSpec;
typedef struct BenderNativePrivateContext BenderNativePrivateContext;
typedef BenderNativeStep (*BenderNativePrivateExecutor)(BenderFiber *, BenderFuncDef *,
                                                      uint32_t **, BenderNativePrivateContext *);

struct BenderNativePrivateSpec {
    uint32_t version, size;
    const BenderNativeCode *code;
    BenderNativePrivateExecutor execute;
    uint32_t role, prefix_pc, push_pc, call_pc, post_pc, ret_pc;
    uint32_t arg_slot[2], result_slot;
};

/* Automatic trampoline-owned transient cache: only numeric values, indices
 * and immutable static metadata. Never publish its address to VM/TLS state,
 * retain heap references here, or carry it across a trampoline exit. */
struct BenderNativePrivateContext {
    uint32_t state, caller_frame, callee_frame, arg_base, arg_top;
    uint32_t caller_prevframe, caller_flags;
    const BenderNativePrivateSpec *caller, *callee;
    double args[2], result;
    uint64_t arg_bits[2], result_bits;
};

/* Configuration is thread-local and defaults off. Init rereads configuration
 * but does not clear the thread-local lifetime registry. Conflicting specs
 * poison only that descriptor's private route until thread exit. */
BENDER_API void bender_native_private_init(void);
BENDER_API int bender_native_private_enabled(void);
BENDER_API void bender_native_private_set_enabled(int enabled);
BENDER_API int bender_native_private_register(const BenderNativePrivateSpec *spec);
BENDER_API void bender_native_private_context_init(BenderNativePrivateContext *ctx);
BENDER_API int bender_native_private_dispatch(BenderFiber *fiber, BenderFuncDef *def,
        uint32_t **pc, BenderNativePrivateContext *ctx, BenderNativeStep *step);
BENDER_API int bender_native_private_prepare(BenderNativePrivateContext *ctx,
        BenderFiber *fiber, uint32_t **pc, double a, double b);
/* 0 refuses before effects at PUSH_2. 1 means PUSH_2 committed and *pc is
 * CALL, including when postcollection mutation invalidated the raw cache.
 * The static nonallocating committed callback runs after successful stores
 * and before collection, and owns PUSH_2 instrumentation exactly once. */
BENDER_API int bender_native_private_push2(BenderNativePrivateContext *ctx,
        BenderFiber *fiber, uint32_t **pc, void (*committed)(void));
/* Same 0/no-effects, 1/frame+GC, 2/interrupt meanings as call_enter. */
BENDER_API int bender_native_private_call(BenderNativePrivateContext *ctx,
        BenderFiber *fiber, uint32_t **pc);
BENDER_API int bender_native_private_args(BenderNativePrivateContext *ctx,
        BenderFiber *fiber, uint32_t **pc, double *a, double *b);
/* Commits the boxed arithmetic destination; caches finite raw results only.
 * Does NOT advance *pc, tick or retire. The generated callback retires the
 * arithmetic after this store, THEN advances *pc to the original RET. */
BENDER_API int bender_native_private_result(BenderNativePrivateContext *ctx,
        BenderFiber *fiber, uint32_t **pc, double value);
BENDER_API int bender_native_private_take(BenderNativePrivateContext *ctx,
        BenderFiber *fiber, uint32_t **pc, double *value);

#ifdef __cplusplus
}
#endif
#endif

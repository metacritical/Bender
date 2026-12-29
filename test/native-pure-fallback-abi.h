/* AI-authored ABI witness for the focused runner's runtime and fixture TUs.
 * Test runtime only: never included by production Make rules. */
#include "bender-features.h"
#include <stddef.h>
#include <bender.h>
#include "state.h"
#include "fiber.h"
#ifdef BENDER_NATIVE_EXECUTORS
#define PURE_FALLBACK_NATIVE 1
#else
#define PURE_FALLBACK_NATIVE 0
#endif
#define PURE_FALLBACK_ABI_VALUES { \
    PURE_FALLBACK_NATIVE, sizeof(Bender), sizeof(BenderFuncDef), \
    sizeof(BenderNativeCode), sizeof(BenderFiber), sizeof(BenderVM), \
    offsetof(BenderFuncDef, bytecode), offsetof(BenderFiber, data), \
    offsetof(BenderVM, native_leaf_originals), offsetof(BenderVM, gc_alloc_ctx) }
#ifdef PURE_FALLBACK_ABI_DEFINE
const size_t pure_fallback_runtime_abi[] = PURE_FALLBACK_ABI_VALUES;
#else
extern const size_t pure_fallback_runtime_abi[];
#endif

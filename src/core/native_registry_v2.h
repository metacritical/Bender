/* AI-authored admission-only queries. Never an execution lease. */
#ifndef BENDER_NATIVE_REGISTRY_V2_H
#define BENDER_NATIVE_REGISTRY_V2_H
#include <bender.h>
#include <bender-native-v2.h>
typedef struct NativeV2Record BenderNativeBindingV2;
#ifdef BENDER_NATIVE_EXECUTORS
#ifdef BENDER_NATIVE_V2_TEST
void bender_native_v2_test_hot(int);
void bender_native_v2_test_effect(void);
#endif
/* Process-long immutable borrow; only cold entry consults the registry. */
const BenderNativeBindingV2 *bender_native_v2_bind(BenderFuncDef *);
const BenderNativeCodeV2 *bender_native_v2_binding_code(const BenderNativeBindingV2 *);
uint64_t bender_native_v2_binding_id(const BenderNativeBindingV2 *);
int bender_native_v2_binding_matches(const BenderNativeBindingV2 *, BenderFuncDef *);
#endif
uint64_t bender_native_v2_candidate(BenderFuncDef *definition);
/* Direct proof lookup is explicit and lifetime-independent: the caller supplies
 * the registered ID and current definition; no GC pointer is retained. */
int bender_native_v2_admitted(BenderFuncDef *definition, uint64_t descriptor_id);
uint64_t bender_native_v2_attached(BenderFuncDef *definition);
void bender_native_v2_def_freed(BenderFuncDef *definition);
#endif

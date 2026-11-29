/* AI-authored admission-only queries. Never an execution lease. */
#ifndef BENDER_NATIVE_REGISTRY_V2_H
#define BENDER_NATIVE_REGISTRY_V2_H
#include <bender.h>
uint64_t bender_native_v2_candidate(BenderFuncDef *definition);
/* Direct proof lookup is explicit and lifetime-independent: the caller supplies
 * the registered ID and current definition; no GC pointer is retained. */
int bender_native_v2_admitted(BenderFuncDef *definition, uint64_t descriptor_id);
uint64_t bender_native_v2_attached(BenderFuncDef *definition);
void bender_native_v2_def_freed(BenderFuncDef *definition);
#endif

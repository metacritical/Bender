/* AI-authored direct allowlisted C-call contract for boxed native regions.
 * Guard refusal is before poll/effect; committed error uses existing longjmp.
 * No lock, try, manual root or retained argv survives the call. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#endif
#include <bender-native-cfun.h>
void bender_native_reason_tick(int reason) {
#ifdef BENDER_NATIVE_EXECUTORS
    if ((unsigned)reason < BENDER_NATIVE_REASON_COUNT) bender_vm.native_reason_counts[reason]++;
#else
    (void)reason;
#endif
}
uint64_t bender_native_reason_stat(int reason) {
#ifdef BENDER_NATIVE_EXECUTORS
    return (unsigned)reason < BENDER_NATIVE_REASON_COUNT ? bender_vm.native_reason_counts[reason] : 0;
#else
    (void)reason;return 0;
#endif
}
static int cfun_refuse(int reason) {bender_native_reason_tick(reason);return BENDER_NATIVE_CFUN_REFUSE;}
/* CONTAINMENT: direct C-call continuation is unavailable. In particular,
 * old generated descriptors and all individual/combined environment controls
 * must refuse before dereferencing frame/PC, polling, committing or invoking
 * a C function. A reviewed replacement requires its own explicit change. */
int bender_native_cfun_call(BenderFiber *fiber,BenderFuncDef *caller,uint32_t *callpc,uint32_t **next,int contract) {
    (void)fiber;(void)caller;(void)callpc;(void)next;(void)contract;
    return cfun_refuse(BENDER_NATIVE_REASON_CONTEXT);
}

/* AI-authored optional boxed real-frame known-executor call route. */
#ifndef BENDER_NATIVE_KNOWN_CALL_H_defined
#define BENDER_NATIVE_KNOWN_CALL_H_defined
#include <bender.h>
/* Same 0/refusal, 1/committed frame, 2/call-poll interrupt contract as
 * bender_native_call_enter. V1 accepts only plain fixed-arity noncapture calls.
 * Caller/count/word are checked against the live real frame before polling. */
BENDER_API int bender_native_known_call_enter(BenderFiber *fiber,
    BenderFuncDef *caller, Bender callee, int32_t argc, int32_t proved_argc,
    uint32_t *callpc, uint32_t **out_pc);
#endif

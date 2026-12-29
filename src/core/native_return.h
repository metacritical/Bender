/* AI-authored internal native-return collection-boundary support. */
#ifndef BENDER_NATIVE_RETURN_H_defined
#define BENDER_NATIVE_RETURN_H_defined

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#endif

/* Same refusal checks, frame pop and boxed result transfer as the public
 * bender_native_ret_pop. On success, *pc is the instruction after the call,
 * but the current caller frame's saved PC still identifies the call. The
 * trampoline owns the collection check and subsequent saved-PC commit;
 * no frame pointer returned by this operation may be retained across it. */
int bender_native_ret_pop_deferred(BenderFiber *fiber, uint32_t **pc);

#endif

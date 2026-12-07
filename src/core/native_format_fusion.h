/* AI-authored private interface for fusing an original string/format CALL
 * with the following original buffer/push-string CALL in linked executors.
 * 0: the VM owns both calls; -1: an original call poll parked; 1: both
 * effects happened once and the buffer is in *out; 3: as 1, and a
 * collection is due (collect and leave at the next PC). */
#ifndef BENDER_NATIVE_FORMAT_FUSION_H
#define BENDER_NATIVE_FORMAT_FUSION_H

#include <stdint.h>
#include <bender.h>

int bender_native_format_push(BenderFiber *fiber, Bender format_callee,
                              Bender push_callee, int32_t argc,
                              const Bender *argv, Bender dest, Bender *out);

#endif

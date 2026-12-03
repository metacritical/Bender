/* AI-authored private AOT interface; not part of the installed embedder ABI.
 * Only a linked image with a checked scan site references these symbols. */
#ifndef BENDER_NATIVE_ARRAY_SCAN_H
#define BENDER_NATIVE_ARRAY_SCAN_H
#if defined(__GNUC__) || defined(__clang__)
#define BAS_LOCAL __attribute__((visibility("hidden")))
#else
#define BAS_LOCAL
#endif
#include <bender-native-poll.h>
BAS_LOCAL int bender_native_array_scan_view(BenderFiber *, BenderNativePollView *);
BAS_LOCAL int bender_native_array_scan_store(BenderFiber *, uint32_t *, Bender, Bender, Bender);
BAS_LOCAL int bender_native_array_scan_vm_self(const BenderNativeCode *);
#undef BAS_LOCAL
#endif

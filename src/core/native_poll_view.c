/* AI-authored optional view acquisition. No state values are cached. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#endif
#include <bender-native-poll.h>

int bender_native_poll_view(uint32_t version, uint32_t size,
                            BenderNativePollView *out) {
    if (!out || version != BENDER_NATIVE_POLL_VIEW_VERSION ||
            size != sizeof(*out)) return 0;
    out->auto_suspend = NULL;
    out->quantum = NULL;
    out->remaining = NULL;
#if (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER) && !defined(BENDER_PLAN9) && !defined(BENDER_USE_STDATOMIC) && !defined(BENDER_NO_INTERPRETER_INTERRUPT)
    out->auto_suspend = &bender_vm.auto_suspend;
    out->quantum = &bender_vm.quantum;
    out->remaining = &bender_vm.quantum_remaining;
    return 1;
#else
    return 0;
#endif
}

/* AI-authored internal count-only adapter; not a native execution protocol. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "native_poll_v2.h"
#endif

int bender_poll_v2_open(uint32_t version, uint32_t size, BenderPollV2Handle *out) {
    if (!out || version != BENDER_POLL_V2_ABI || size != sizeof(*out) ||
            !bender_vm.poll_v2_active) return 0;
    if (!bender_vm.poll_v2_generation) {
        bender_vm.poll_v2_generation = bender_poll_v2_generation_issue();
        if (!bender_vm.poll_v2_generation) return 0;
    }
    out->version = version;
    out->size = size;
    out->generation = bender_vm.poll_v2_generation;
    return 1;
}

BenderPollV2Status bender_poll_v2_check(BenderPollV2Handle handle, int condition,
        BenderFiber *fiber, const BenderNativeCode *descriptor, uint32_t pc,
        BenderPollV2Result *out) {
    (void) fiber;
    (void) descriptor;
    if (!out || handle.version != BENDER_POLL_V2_ABI ||
            handle.size != sizeof(handle)) return BENDER_POLL_V2_ERROR;
    if (!handle.generation || handle.generation != bender_vm.poll_v2_generation)
        return BENDER_POLL_V2_STALE;
    out->version = BENDER_POLL_V2_ABI;
    out->size = sizeof(*out);
    out->cause = bender_native_poll(condition) ?
        BENDER_POLL_V2_CAUSE_LEGACY_INTERRUPT : BENDER_POLL_V2_CAUSE_NONE;
    out->pc = pc;
    out->generation = handle.generation;
    out->token.version = BENDER_POLL_V2_ABI;
    out->token.size = sizeof(out->token);
    out->token.cause = out->cause;
    out->token.generation = handle.generation;
    out->token.sequence = 0;
    return out->cause == BENDER_POLL_V2_CAUSE_NONE ?
        BENDER_POLL_V2_CONTINUE : BENDER_POLL_V2_EXIT;
}

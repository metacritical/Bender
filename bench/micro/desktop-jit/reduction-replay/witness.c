/* AI-authored wrapper over the emitted C. Poll through the real inline helpers;
 * the only stimulus is the public VM auto-suspend operation at a charge. */
#include <bender-native-poll.h>
#include <assert.h>
#include "witness.h"

static Witness stats;
static enum Injection armed;

static void consume(const BenderNativePollView *view, int32_t n) {
    assert(n >= 0 && n <= 128);
    ++stats.batches;
    stats.credits += n;
    stats.full += n == 128;
    bender_native_poll_consume_visible(view, n);
    if ((armed == INJECT_LAST && *view->remaining == 1) || (armed == INJECT_FULL && n == 128)) {
        assert(*view->quantum && (armed != INJECT_FULL || *view->remaining > 1));
        bender_interpreter_interrupt(NULL);
        ++stats.injected;
        armed = INJECT_NONE;
    }
}

static int room(const BenderNativePollView *view, int32_t n) {
    int result = bender_native_poll_room_visible(view, n);
    if (!result) {
        assert(!*view->quantum || *view->remaining > n);
        ++stats.rejects;
    }
    return result;
}

static int last_poll(const BenderNativePollView *view, int condition) {
    int result = bender_native_poll_visible(view, condition);
    assert(condition && result);
    ++stats.last_polls;
    return result;
}

#define BENDER_NATIVE_RETIRE_CENSUS 1
#define bender_native_poll_consume_visible consume
#define bender_native_poll_room_visible room
#define bender_native_poll_visible last_poll
#include "unit.c"
#undef bender_native_poll_visible
#undef bender_native_poll_room_visible
#undef bender_native_poll_consume_visible
#include "desktop-unit.h"
DESKTOP_EXPORT_LEAF(1)

void replay_arm(enum Injection injection) {
    assert(armed == INJECT_NONE);
    armed = injection;
}

Witness replay_witness(unsigned latch) {
    assert(latch < sizeof(nx_1_retired) / sizeof(*nx_1_retired) && !nx_1_retired_overflow[latch]);
    stats.retired_latches = nx_1_retired[latch];
    stats.edges = nx_1_edges;
    return stats;
}

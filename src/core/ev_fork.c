/* AI-authored child-side event-loop repair and non-owning stream registry. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#endif
#ifdef BENDER_EV
#define bender_fork_streams bender_vm.fork_streams
void bender_fork_stream_track(BenderStream *s) {
    s->fork_prev = NULL;
    s->fork_next = bender_fork_streams;
    s->fork_level = s->fork_watcher = 0;
    s->fork_tracked = 1;
    if (bender_fork_streams) bender_fork_streams->fork_prev = s;
    bender_fork_streams = s;
}
void bender_fork_stream_remove(BenderStream *s) {
    if (!s->fork_tracked) return;
    if (s->fork_prev) s->fork_prev->fork_next = s->fork_next;
    else bender_fork_streams = s->fork_next;
    if (s->fork_next) s->fork_next->fork_prev = s->fork_prev;
    s->fork_prev = s->fork_next = NULL;
    s->fork_tracked = 0;
}
void bender_fork_stream_mode(BenderStream *s, int level) { s->fork_level = level; }
#ifndef BENDER_WINDOWS
void bender_ev_fork_check(void) {
    for (BenderStream *s = bender_fork_streams; s; s = s->fork_next)
        if (s->fork_watcher)
            bender_panic("cannot fork with a live filewatch; create watchers after fork");
}
void bender_ev_fork_child(int prepared) {
    bender_ev_fork_backend(prepared);
    for (BenderStream *s = bender_fork_streams; s; s = s->fork_next) {
        if (s->flags & (BENDER_STREAM_CLOSED | BENDER_STREAM_UNREGISTERED)) continue;
        bender_ev_fork_register(s, s->fork_level);
    }
    /* Deadline workers do not survive fork. */
    for (size_t i = 0; i < bender_vm.tq_count; i++) bender_vm.tq[i].has_worker = 0;
}
#endif
#endif

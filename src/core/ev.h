/* Internal event-loop channel API shared with proc.c (Step P1).
 * The push/pop wrappers own the suspension protocol (pending
 * registration + caller-side await); proc mailboxes reuse it so all
 * channel traffic keeps one funnel (Step 4.1 lane pin included). */

#ifndef BENDER_EV_H
#define BENDER_EV_H

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#endif

#ifdef BENDER_EV
/* Only blocking gives (0) and choices (1) park a writer. Try (3)
 * refuses a full buffer. Supervisor (2) and deferred pushes append
 * past the limit; only supervisor events bypass strict-heap checks. */
#define BENDER_CHANNEL_PUSH_DEFERRED 4
int bender_channel_push(BenderChannel *channel, Bender x, int mode);
/* Internal routed control write: same modes and ordering as push, but a
 * closed channel rejects the value with a distinct result. */
#define BENDER_CHANNEL_PUSH_CLOSED (-1)
int bender_channel_push_routed(BenderChannel *channel, Bender x, int mode);
/* Lane shutdown: append without parking, even past the limit. Return 0
 * if the control channel was already closed. The caller orders any batch. */
int bender_channel_push_for_shutdown(BenderChannel *channel, Bender x);
/* Close under the channel lock. Lane controls drain accepted writes before
 * returning their synthetic terminal message. */
void bender_channel_close(BenderChannel *channel);
/* proc/kill support: cancel a recv-parked reader with an error. */
int bender_channel_cancel_reader(BenderChannel *channel, BenderFiber *fiber, Bender reason);
/* P2 mailbox: park a suspended same-VM fiber as a plain reader on channel,
 * exactly as its own pop would have (pending entry, registration, and a
 * gcroot on a threaded channel). sched_id is the value it parked with. */
void bender_channel_adopt_reader(BenderChannel *channel, BenderFiber *fiber, uint32_t sched_id);
/* P2 C lane inbox: vm drains channel between tasks (NULL detaches); a
 * buffered push then posts it one wakeup per drain cycle. */
void bender_channel_set_drainer(BenderChannel *channel, BenderVM *vm);
void bender_channel_drain_begin(BenderChannel *channel);
/* Blocking take (mode 0), choice variants, supervisor drain (mode 2).
 * Nonzero = item obtained now (caller schedules root fiber with it);
 * zero = caller must bender_await. */
int bender_channel_pop(BenderChannel *channel, Bender *item, int is_choice);
/* Channel-pending registration lifecycle (unlink-on-free): entries
 * still queued when a fiber is freed are flagged dead in their
 * registration node, so every consumer path reclaims them without
 * ever dereferencing the freed fiber (replaces the unsound GC
 * probe-on-read and the never-wired bender_channel_purge_fiber). */
void bender_ev_chanpends_deinit(BenderFiber *fiber);
/* GC mark hook: fibers pin the channels they are parked behind. */
void bender_ev_chanpends_mark(BenderFiber *fiber);
void bender_channel_set_proc_alive(BenderChannel *channel, int alive);
int32_t bender_channel_count_locked(BenderChannel *channel);
int bender_channel_drain_pending(BenderChannel *channel);
/* P-lanes: the ev/thread worker subroutine, reused by proc/lanes-start to
 * launch resident lane VMs (same share-nothing thread body). */
#define BENDER_THREAD_LANE_FLAG 0x200
BenderEVGenericMessage bender_go_thread_subr(BenderEVGenericMessage args);
/* P-lanes: C-level threaded channel constructor (the struct is
 * private to ev.c). */
BenderChannel *bender_channel_make_threaded_c(int32_t limit);
BenderChannel *bender_channel_make_lane_ctl(int32_t limit);
/* P-lanes code cache: attach a worker ctl's cache (proc.c owns the type). */
struct BenderCodeCache;
void bender_channel_set_code_cache(BenderChannel *channel, struct BenderCodeCache *cc);
int bender_channel_proc_alive(BenderChannel *channel);

/* Explicit VM teardown: stop this VM's pool and drain its late exits while
 * the poller, threaded channels and heap can still service worker activity. */
void bender_ev_drain_lane_exits(void);

/* Defer finalization of a threaded abstract to its registered home VM.
 * The caller has already dropped the final claim. */
void bender_abstract_post_home_teardown(void *abst);

#endif
#endif

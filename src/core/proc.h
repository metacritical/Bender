/* Proc processes (Step P1+): shared struct for proc.c (the type +
 * API) and gc.c (per-proc majors, P3.4). */

#ifndef BENDER_PROC_H
#define BENDER_PROC_H

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#endif

/* P2 dedicated mailbox (proc.c): same-VM delivery without a lock. */
typedef struct BenderMailbox BenderMailbox;

typedef struct BenderProcess {
    /* B6 spawn-cost: the mailbox is LAZY — mbox is NULL at birth and
     * materialized on first real use (proc/send, proc/recv, proc/pid —
     * see bender_proc_ensure_mbox in proc.c). mbox_cap preserves the
     * spawn-time capacity for that allocation. Every consumer already
     * null-guards (ev.c retire, gc.c mark, proc.c kill), and the
     * core/proc abstract never leaves its home VM (marshal refuses),
     * so ensure-on-first-use has no cross-thread race. The sup channel
     * stays EAGER: ev.c's completion hook pushes the :down event only
     * when fiber->supervisor_channel is non-NULL, and suite-proc test
     * 11's late-monitor path depends on that event being buffered
     * even when nobody monitored during the proc's life. */
    /* GC also needs this layout when the public EV typedefs are absent. */
    struct BenderChannel *mbox;
    struct BenderChannel *sup;  /* plain completion channel (embeds fiber) */
    int32_t mbox_cap;   /* capacity for the lazy mbox allocation */
    BenderFiber *fiber;  /* the process fiber (ev/go-scheduled) */
    /* P1 directory pid: origin lane | slot | generation (proc.c, "pid
     * directory"). The identity of a local proc AND of every handle to it:
     * compare/hash/marshal use only this. Never 0 once spawned. */
    uint64_t pid;
    int done;           /* completion observed (quit/kill fast path) */
    /* P1.2: selective-recv stash (Bender-scanned) + monitor list
     * (flat [tag watcher] pairs, Bender-pumped via reapers) +
     * recorded exit reason (late monitors). All marked. */
    BenderArray *stash;
    BenderArray *monitors;
    Bender exit_reason;
    /* P1.4: trap-exit flag (loop processes consult it on :down). */
    int trap_exit;
    /* P1.4b: kill-armed flag (set by proc/kill, never cleared). */
    int killed;
    /* P3.2 strict isolation: entry was marshal-copied at spawn. */
    int isolated_heap;
    /* REMOTE HANDLE identity. A routed (cross-lane) spawn used to return a
     * [:pid lane serial ctl] tuple, so callers had to know which shape they
     * got: proc/alive? answered true unconditionally, and every object-only
     * operation panicked. spawn now always returns a core/proc abstract; a
     * handle has fiber/mbox/sup NULL and names the process by its pid; the
     * directory gives its lane, whose control channel any VM finds by lane
     * id, so a handle carries no channel pointer (P1). lane 0 means "this
     * VM", i.e. a real local object, so the same-VM path is unchanged and
     * allocation-free. */
    int32_t lane;              /* 0 = local VM; N = worker lane N */
    int registered;            /* local object: present in this VM's lane registry */
    int retired;               /* local object: died (bender_proc_retire); never re-registered */
    int remote_killed;         /* local mirror: a kill was dispatched */
    /* P2 dedicated mailbox, lazy (NULL until first send/recv). Home-VM
     * only. While `mbox` (the threaded face a pid tuple carries) is NULL it
     * is the whole mailbox; once a face is minted, sends go to the face and
     * recv drains this ring first. BENDER_P2_MAILBOX=0 never uses it. */
    BenderMailbox *mailbox;
} BenderProcess;

/* Depth cap for transitive proc->fiber->env->proc marking inside a SCOPED
 * minor (see bender_procat_mark). A chain of proc captures would otherwise be
 * walked to its full length on every per-owner minor, which is O(N^2) across a
 * spawn burst. Global collections ignore this and mark transitively.
 * 16 comfortably covers genuine shared state between neighbouring procs while
 * making the per-minor walk independent of chain length. */
#define BENDER_PROC_MARK_CHAIN_DEPTH 16

extern BENDER_THREAD_LOCAL int bender_proc_mark_depth;

/* Bounded C-owned pending spawn graph for scoped nursery collection. */
void bender_proc_spawn_batch_mark(void);

/* Per-lane funcdef code cache (see docs/internals/proc-lanes.md, "Code
 * cache"). One BenderCodeCache hangs off each worker-lane control channel.
 * The marshal side reads it through a one-shot TLS hand-off that
 * bender_chan_pack / bender_chan_unpack set right before bender_marshal /
 * bender_unmarshal; both consume (and clear) it at entry, so nested marshals
 * and every other caller stay byte-identical to the uncached format. */
typedef struct BenderCodeCache BenderCodeCache;
extern BENDER_THREAD_LOCAL BenderCodeCache *bender_marshal_cc_next;
extern BENDER_THREAD_LOCAL BenderCodeCache *bender_unmarshal_cc_next;
extern BENDER_THREAD_LOCAL int bender_unmarshal_cc_cleanup;
/* Producer: 0 = emit the plain body (no cache / cap reached), 1 = DEFINE,
 * 2 = REF. Sets *gen and *id for 1 and 2. */
int bender_code_cache_emit(BenderCodeCache *cc, BenderFuncDef *def,
                           int32_t *gen, int32_t *id);
void bender_code_cache_note_define(BenderCodeCache *cc, int32_t id, int32_t bytes);
/* Decoder side (any VM). check_gen: 0 when the wire generation is stale. */
int bender_code_cache_check_gen(BenderCodeCache *cc, int32_t gen);
/* Registered def for a REF/DEFINE id on this VM, or NULL. On the consumer it
 * reads the worker table; on the producer (cleanup decode of a refused push)
 * it reads the producer's own rooted id table. */
BenderFuncDef *bender_code_cache_resolve(BenderCodeCache *cc, int32_t id);
/* Consumer only: 1 when this VM is the cache's worker (binds on first use). */
int bender_code_cache_is_consumer(BenderCodeCache *cc);
void bender_code_cache_register(BenderCodeCache *cc, int32_t id, BenderFuncDef *def);
void bender_code_cache_note_redefine(void);
BENDER_NO_RETURN void bender_code_cache_fatal(BenderCodeCache *cc, int32_t gen,
        int32_t id, const char *why);
/* Lifetime: the channel owns the struct and frees it at deinit. */
int bender_code_cache_pack_enabled(BenderCodeCache *cc);
/* 1 when this VM may take from the cached ctl: its own lane, or the live pool
 * owner. Anyone else would decode REFs it cannot resolve. */
int bender_code_cache_may_pop(BenderCodeCache *cc);
void bender_code_cache_free(BenderCodeCache *cc);
/* GC: mark every funcdef this VM's producer/consumer tables pin. */
void bender_proc_code_cache_mark(void);

/* Stop all lanes and join workers. Shared by proc/lanes-stop and the natural
 * script-exit path (with lanes default-on, a script that ends without an
 * explicit stop would otherwise pin the process forever). Deliberately
 * exported for the shared CLI, not declared in the installed public headers. */
BENDER_API void bender_proc_lanes_stop_all(void);
/* The owning VM keeps detached launches alive until workers report exit. */
int bender_proc_lanes_exits_pending(void);
int bender_proc_lane0_drains_pending(void);
void bender_proc_lanes_reap_exits(void);

/* P1: a proc fiber completed (ev.c completion hook). O(1): drops the proc
 * from this VM's lane registry and frees its directory slot. */
void bender_proc_retire(BenderProcess *proc, int normal_exit);
/* M1: called by ev/thread VM startup (ev.c bender_go_thread_subr). */
void bender_proc_mark_thread_vm(void);
/* A VM exits with this proc still alive on it: free its pid. */
void bender_proc_vm_exit_retire(BenderProcess *proc);

/* P2 wake counters (ev.c), per TARGET lane slot 0..64, atomic. */
extern uint64_t bender_p2_pipe_writes[65];
extern uint64_t bender_p2_wake_signals[65];
extern uint64_t bender_p2_event_posts[65];
void bender_p2_wake_counters_reset(void);

/* P2 mailbox: the proc died (ev.c completion hook) -- drop queued
 * messages, wake blocked senders, clear the parked reader. */
void bender_proc_mailbox_retire(BenderProcess *proc);
/* P2 C lane inbox: drain this VM's lane ctl (ev.c bender_loop1, between
 * tasks). No-op unless this VM attached one. */
void bender_proc_inbox_drain(void);
void bender_proc_inbox_detach_all(void);
/* GC: mark this VM's procs parked in recv (P2 park list; global
 * collections and per-proc majors, alongside the root array). */
void bender_proc_parked_mark(void);
/* GC: mark the mailbox's queued (uncopied) values. */
void bender_proc_mailbox_mark(BenderProcess *proc);

/* Abstract type (defined in proc.c, registered with the core). */
extern const BenderAbstractType bender_proc_type;

#endif

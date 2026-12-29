/* Proc processes (Step P1): first-class M:N-process objects for the
 * Erlang-like process epic. Tasklets stay untouched (convenience
 * layer over fibers); procs are the dedicated mechanism underneath:
 * one GC object per process (mailbox + fiber + supervisor channel +
 * serial), C API ready for lanes (P2) and heap attribution (P3).
 *
 * P1.1 scope: same-lane raw processes only (spawn/send/recv/self/
 * kill/alive?). Mailbox is an isolated channel (copy semantics, home
 * pin — Step 1.4/4.1 ride along free). Marshal refuses (same-VM only,
 * like pool handles; cross-lane proxies land in P2). No selective
 * receive yet (take-next only), no loop/handlers yet (raw bodies),
 * no registry yet. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include "callprof.h"
#include <stdio.h>
#include <bender.h>
#include "util.h"
#include "platform_atomic.h"
#include "gc.h"
#include "state.h"
#include "fiber.h"
#include "ev.h"
#include "ev.h"
#include "proc.h"
#endif

#ifdef BENDER_EV

/* P-lanes platform includes: OUTSIDE the BENDER_AMALG guard — the
 * amalgam skips per-file includes but still needs these. */
#ifdef BENDER_APPLE
#include <mach/mach.h>
#include <mach/thread_act.h>
#include <mach/thread_policy.h>
#endif
#ifdef _MSC_VER
#include <windows.h>
typedef SRWLOCK BenderProcMutex;
#define BENDER_PROC_MUTEX_INITIALIZER SRWLOCK_INIT
#define bender_proc_mutex_lock AcquireSRWLockExclusive
#define bender_proc_mutex_unlock ReleaseSRWLockExclusive
#else
#include <pthread.h>
#if defined(BENDER_LINUX) || defined(_GNU_SOURCE)
#include <sched.h>
#endif
typedef pthread_mutex_t BenderProcMutex;
#define BENDER_PROC_MUTEX_INITIALIZER PTHREAD_MUTEX_INITIALIZER
#define bender_proc_mutex_lock pthread_mutex_lock
#define bender_proc_mutex_unlock pthread_mutex_unlock
#endif

/* Forward: abstract type defined below (used by the getter). */
extern const BenderAbstractType bender_proc_type;
/* Forward: pid-tuple resolver (defined with proc/pid, used by send). */
static BenderChannel *bender_proc_resolve_mbox(Bender x);
static int bender_proc_is_pid_tuple(Bender x);
struct BenderProcess;
static int32_t bender_proc_value_lane(BenderProcess *proc);
static uint64_t bender_proc_tuple_pid(const Bender *tup);
static uint64_t bender_proc_target_pid(Bender x, BenderProcess **local);
static int bender_proc_is_handle(Bender x);
static Bender cfun_proc_spawn_impl_pid(BenderFunction *func, int32_t cap, int isolated,
                                       uint64_t pid);
#define cfun_proc_spawn_impl(func, cap, isolated) cfun_proc_spawn_impl_pid((func), (cap), (isolated), 0)

/* Diagnostic switches, read once on first use (bender_env_flag_once). */
static volatile int bender_trace_pid_slot = -1;
static volatile int bender_proc_env_trace_slot = -1;
static volatile int bender_proc_share_trace_slot = -1;
#define BENDER_TRACE_PID_ON() \
    bender_env_flag_once(&bender_trace_pid_slot, "BENDER_TRACE_PID")
#define BENDER_PROC_ENV_TRACE_ON() \
    bender_env_flag_once(&bender_proc_env_trace_slot, "BENDER_PROC_ENV_TRACE")
#define BENDER_PROC_SHARE_TRACE_ON() \
    bender_env_flag_once(&bender_proc_share_trace_slot, "BENDER_PROC_SHARE_TRACE")

/* ===== P1 pid directory (gmp-scheduler-design.md section 7) =====
 *
 * Every proc owns one slot of a process-global directory, and its identity is
 * the immutable 64-bit pid
 *
 *     pid = origin_lane:8 | slot:24 | generation:32
 *
 * A slot records the generation it currently serves and the lane the proc
 * lives on. A pid is live exactly while its slot's generation equals the
 * pid's; death bumps the generation, so a dead pid -- and every copy of a
 * handle to it, on any VM -- reads dead without any registry being consulted
 * or scanned, and a reused slot never answers to an old pid.
 *
 * The user-visible serial is generation * 2^24 + slot, which fits a double
 * exactly while generation < 2^29. A slot whose generation reaches that limit
 * is retired instead of reused, so a serial is never handed out twice in the
 * life of the process: `<pid L.N>` and proc/serial identify one proc forever.
 *
 * Shards: one per lane id (0 = the main VM, 1..64 = workers), each guarded
 * by its own mutex for allocation and free. Readers (send, alive?, printing)
 * take no lock: they load the slot word (generation + lane) with one acquire
 * load. Slots live in chunks of 2^14 that are allocated on first use and
 * published with release ordering, and never freed, so a reader can never see
 * a slot disappear. A routed spawn allocates from the TARGET lane's shard
 * (the spawner takes that shard's lock), so in P1 a pid's origin lane is also
 * where it runs; P4 stealing will move `lane` while the pid stays fixed. */
#define BENDER_PID_SHARDS 66
/* Shard/lane 65 belongs to VMs that are neither a lane nor the pool owner
 * (ev/thread workers): their procs are reachable only on their own VM (by
 * object, or through a pid tuple carrying their mailbox), never routed. */
#define BENDER_PID_AUX_LANE 65
#define BENDER_PID_SLOT_BITS 24
#define BENDER_PID_CHUNK_BITS 14
#define BENDER_PID_CHUNK (1u << BENDER_PID_CHUNK_BITS)
#define BENDER_PID_NCHUNKS (1u << (BENDER_PID_SLOT_BITS - BENDER_PID_CHUNK_BITS))
#define BENDER_PID_GEN_LIMIT ((1u << 29) - 1u)
#define BENDER_PID_SERIAL_SPAN 16777216.0 /* 2^24 */

/* One slot is ONE 64-bit word, read with a single acquire load, so a reader
 * never sees a generation from one write and a lane from another (P4 will
 * move `lane` while the proc lives):
 *
 *     bits  0..31  generation this slot serves (0 = never allocated)
 *     bits 32..47  lane the proc lives on (0xFFFF = free)
 *     bits 48..63  while free: how the previous generation ended
 *                  (BENDER_PID_EXIT_*), for late cross-lane monitors */
typedef uint64_t BenderPidSlot;
#define BENDER_PID_LANE_FREE 0xFFFFu
#define BENDER_PID_W(gen, lane, flags) \
    ((uint64_t) (uint32_t) (gen) | ((uint64_t) (uint16_t) (lane) << 32) | ((uint64_t) (uint16_t) (flags) << 48))
#define BENDER_PID_W_GEN(w) ((uint32_t) ((w) & 0xFFFFFFFFu))
#define BENDER_PID_W_LANE(w) ((uint32_t) (((w) >> 32) & 0xFFFFu))
#define BENDER_PID_W_FLAGS(w) ((uint16_t) ((w) >> 48))

#define BENDER_PID_EXIT_UNKNOWN 0
#define BENDER_PID_EXIT_NORMAL 1
#define BENDER_PID_EXIT_ERROR 2
#define BENDER_PID_EXIT_KILLED 3

typedef struct {
    BenderProcMutex lock;
    void *chunks[BENDER_PID_NCHUNKS];
    uint32_t fresh;     /* next never-used slot index (high-water mark) */
    uint32_t *free;     /* LIFO stack of freed slot indices */
    uint32_t nfree, capfree;
    int64_t live;       /* allocated slots */
    uint32_t force_gen; /* debug hook: generation for the next allocation */
} BenderPidShard;

/* Statically initialize every shard lock so there is no first-use check. */
#ifdef _MSC_VER
/* SRWLOCK_INIT is the zero initializer, so this also initializes every lock. */
static BenderPidShard bender_pid_shards[BENDER_PID_SHARDS];
#else
static BenderPidShard bender_pid_shards[BENDER_PID_SHARDS] = {
    [0 ... BENDER_PID_SHARDS - 1] = { .lock = BENDER_PROC_MUTEX_INITIALIZER }
};
#endif

#define BENDER_PID_MAKE(origin, slot, gen) \
    (((uint64_t) (uint8_t) (origin) << 56) | ((uint64_t) (slot) << 32) | (uint64_t) (gen))
#define BENDER_PID_ORIGIN(pid) ((int32_t) ((pid) >> 56))
#define BENDER_PID_SLOT(pid) ((uint32_t) (((pid) >> 32) & 0xFFFFFFu))
#define BENDER_PID_GEN(pid) ((uint32_t) ((pid) & 0xFFFFFFFFu))

static double bender_pid_serial(uint64_t pid) {
    return (double) BENDER_PID_GEN(pid) * BENDER_PID_SERIAL_SPAN + (double) BENDER_PID_SLOT(pid);
}

/* Rebuild a pid from (lane, serial); 0 when the pair cannot name a pid. */
static uint64_t bender_pid_from_serial(int32_t lane, double serial) {
    if (lane < 0 || lane >= BENDER_PID_SHARDS) return 0;
    if (!(serial >= BENDER_PID_SERIAL_SPAN) || serial != floor(serial)) return 0;
    double g = floor(serial / BENDER_PID_SERIAL_SPAN);
    if (g > (double) BENDER_PID_GEN_LIMIT) return 0;
    uint32_t gen = (uint32_t) g;
    uint32_t slot = (uint32_t) (serial - g * BENDER_PID_SERIAL_SPAN);
    return BENDER_PID_MAKE(lane, slot, gen);
}

static BenderPidSlot *bender_pid_slot_ref(BenderPidShard *sh, uint32_t slot) {
    BenderPidSlot *chunk = bender_atomic_ptr_load_acquire(&sh->chunks[slot >> BENDER_PID_CHUNK_BITS]);
    return (NULL == chunk) ? NULL : &chunk[slot & (BENDER_PID_CHUNK - 1)];
}

/* Allocate a pid in `origin`'s shard for a proc living on `lane`. Panics only
 * when all 2^24 slots of the shard are live. */
static uint64_t bender_pid_alloc(int32_t origin, int32_t lane) {
    if (origin < 0 || origin >= BENDER_PID_SHARDS) origin = 0;
    BenderPidShard *sh = &bender_pid_shards[origin];
    bender_proc_mutex_lock(&sh->lock);
    uint32_t slot;
    if (sh->nfree > 0) {
        slot = sh->free[--sh->nfree];
    } else {
        if (sh->fresh >= (1u << BENDER_PID_SLOT_BITS)) {
            bender_proc_mutex_unlock(&sh->lock);
            bender_panic("pid directory: all 2^24 slots of this lane are live");
        }
        slot = sh->fresh++;
        uint32_t c = slot >> BENDER_PID_CHUNK_BITS;
        if (NULL == bender_atomic_ptr_load_acquire(&sh->chunks[c])) {
            BenderPidSlot *chunk = malloc(BENDER_PID_CHUNK * sizeof(BenderPidSlot));
            if (NULL == chunk) {
                bender_proc_mutex_unlock(&sh->lock);
                BENDER_OUT_OF_MEMORY;
            }
            for (uint32_t i = 0; i < BENDER_PID_CHUNK; i++) {
                chunk[i] = BENDER_PID_W(0, BENDER_PID_LANE_FREE, 0);
            }
            bender_atomic_ptr_store_release(&sh->chunks[c], chunk);
        }
    }
    BenderPidSlot *s = bender_pid_slot_ref(sh, slot);
    /* A fresh slot starts at generation 1; a freed slot already carries its
     * next generation (bender_pid_free_locked). */
    uint32_t gen = BENDER_PID_W_GEN(bender_atomic_u64_load(s, RELAXED));
    if (0 == gen) gen = 1u;
    if (0 != sh->force_gen) {
        gen = sh->force_gen;
        sh->force_gen = 0;
    }
    bender_atomic_u64_store(s, BENDER_PID_W(gen, lane, 0), RELEASE);
    sh->live++;
    bender_proc_mutex_unlock(&sh->lock);
    return BENDER_PID_MAKE(origin, slot, gen);
}

/* Lane of a live pid, or -1 when it is dead (or never existed). One acquire
 * load of the slot word. */
static int32_t bender_pid_lane(uint64_t pid) {
    if (0 == pid) return -1;
    int32_t origin = BENDER_PID_ORIGIN(pid);
    if (origin >= BENDER_PID_SHARDS) return -1;
    BenderPidSlot *s = bender_pid_slot_ref(&bender_pid_shards[origin], BENDER_PID_SLOT(pid));
    if (NULL == s) return -1;
    BenderPidSlot w = bender_atomic_u64_load(s, ACQUIRE);
    if (BENDER_PID_W_GEN(w) != BENDER_PID_GEN(pid)) return -1;
    uint32_t lane = BENDER_PID_W_LANE(w);
    return (BENDER_PID_LANE_FREE == lane) ? -1 : (int32_t) lane;
}

/* Free a slot (shard lock held, slot live). */
static void bender_pid_free_locked(BenderPidShard *sh, BenderPidSlot *s, uint32_t slot,
                                   uint16_t exit_kind) {
    uint32_t next = BENDER_PID_W_GEN(bender_atomic_u64_load(s, RELAXED)) + 1;
    if (next > BENDER_PID_GEN_LIMIT) {
        /* Retired, never reused: serials stay unique for the life of the
         * process. gen LIMIT+1 matches no pid. */
        bender_atomic_u64_store(s, BENDER_PID_W(BENDER_PID_GEN_LIMIT + 1u, BENDER_PID_LANE_FREE, exit_kind),
                                RELEASE);
    } else {
        bender_atomic_u64_store(s, BENDER_PID_W(next, BENDER_PID_LANE_FREE, exit_kind), RELEASE);
        if (sh->nfree == sh->capfree) {
            uint32_t ncap = sh->capfree ? sh->capfree * 2 : 1024;
            uint32_t *nf = realloc(sh->free, ncap * sizeof(uint32_t));
            if (NULL == nf) BENDER_OUT_OF_MEMORY;
            sh->free = nf;
            sh->capfree = ncap;
        }
        sh->free[sh->nfree++] = slot;
    }
    sh->live--;
}

/* Free a pid's slot. Idempotent: a pid whose slot already serves another
 * generation is left alone, so a late death after a pool sweep cannot free a
 * reused slot. */
static void bender_pid_free(uint64_t pid, uint16_t exit_kind) {
    if (0 == pid) return;
    int32_t origin = BENDER_PID_ORIGIN(pid);
    if (origin >= BENDER_PID_SHARDS) return;
    BenderPidShard *sh = &bender_pid_shards[origin];
    uint32_t slot = BENDER_PID_SLOT(pid);
    bender_proc_mutex_lock(&sh->lock);
    BenderPidSlot *s = bender_pid_slot_ref(sh, slot);
    BenderPidSlot w = s ? bender_atomic_u64_load(s, RELAXED) : 0;
    if (NULL != s && BENDER_PID_W_GEN(w) == BENDER_PID_GEN(pid) &&
            BENDER_PID_LANE_FREE != BENDER_PID_W_LANE(w)) {
        bender_pid_free_locked(sh, s, slot, exit_kind);
    }
    bender_proc_mutex_unlock(&sh->lock);
}

/* How a dead pid ended, while its slot has not been reused yet; else
 * BENDER_PID_EXIT_UNKNOWN. */
static uint16_t bender_pid_exit_kind(uint64_t pid) {
    if (0 == pid) return BENDER_PID_EXIT_UNKNOWN;
    int32_t origin = BENDER_PID_ORIGIN(pid);
    if (origin >= BENDER_PID_SHARDS) return BENDER_PID_EXIT_UNKNOWN;
    BenderPidSlot *s = bender_pid_slot_ref(&bender_pid_shards[origin], BENDER_PID_SLOT(pid));
    if (NULL == s) return BENDER_PID_EXIT_UNKNOWN;
    BenderPidSlot w = bender_atomic_u64_load(s, ACQUIRE);
    uint32_t gen = BENDER_PID_W_GEN(w);
    int next_gen = (gen == BENDER_PID_GEN(pid) + 1u) ||
                   (BENDER_PID_GEN(pid) == BENDER_PID_GEN_LIMIT && gen == BENDER_PID_GEN_LIMIT + 1u);
    if (BENDER_PID_LANE_FREE == BENDER_PID_W_LANE(w) && next_gen) return BENDER_PID_W_FLAGS(w);
    return BENDER_PID_EXIT_UNKNOWN;
}

/* lanes-stop: every proc living on a worker lane is gone with its VM, so its
 * slot is freed (generation bumped). A handle from this pool can then never
 * address a proc of the next one. Only shards 1..64 hold worker-lane pids
 * (a pid's shard is the lane it was created for), and the walk of a shard
 * stops as soon as its live count reaches 0, so the cost is bounded by the
 * high-water mark of shards that still hold live procs, and an idle shard
 * costs nothing. Returns the number of slots freed. */
static int64_t bender_pid_sweep_worker_lanes(void) {
    int64_t freed = 0;
    for (int i = 1; i <= 64; i++) {
        BenderPidShard *sh = &bender_pid_shards[i];
        bender_proc_mutex_lock(&sh->lock);
        for (uint32_t slot = 0; slot < sh->fresh && sh->live > 0; slot++) {
            BenderPidSlot *s = bender_pid_slot_ref(sh, slot);
            if (BENDER_PID_LANE_FREE != BENDER_PID_W_LANE(bender_atomic_u64_load(s, RELAXED))) {
                bender_pid_free_locked(sh, s, slot, BENDER_PID_EXIT_UNKNOWN);
                freed++;
            }
        }
        bender_proc_mutex_unlock(&sh->lock);
    }
    return freed;
}

static double bender_pid_live_total(void) {
    int64_t n = 0;
    for (int i = 0; i < BENDER_PID_SHARDS; i++) {
        bender_proc_mutex_lock(&bender_pid_shards[i].lock);
        n += bender_pid_shards[i].live;
        bender_proc_mutex_unlock(&bender_pid_shards[i].lock);
    }
    return (double) n;
}

/* Debug hook (proc/debug-pid-force-gen): the next pid allocated from `shard`
 * gets generation `gen`, so tests can reach the retirement limit. */
static void bender_pid_debug_force_gen(int32_t shard, uint32_t gen) {
    if (shard < 0 || shard >= BENDER_PID_SHARDS) return;
    bender_proc_mutex_lock(&bender_pid_shards[shard].lock);
    bender_pid_shards[shard].force_gen = gen;
    bender_proc_mutex_unlock(&bender_pid_shards[shard].lock);
}

/* Every lane's control channel, by lane id (0 = the pool owner's lane-0
 * ctl), for routing by pid from any VM. Written by the pool owner at
 * lanes-start and lanes-stop only. Lane ctls are marked exported when they
 * are published here, so they are pinned until process exit (abstract.c:
 * exported threaded abstracts are quarantined, never freed): a sender that
 * loaded a pointer just before lanes-stop cleared it still holds a valid
 * channel, and a ctl pointer is never reused for another channel. */
static void *bender_pid_lane_ctl[BENDER_PID_SHARDS];

static BenderChannel *bender_pid_ctl_for(int32_t lane) {
    if (lane < 0 || lane >= BENDER_PID_SHARDS) return NULL;
    return bender_atomic_ptr_load_acquire(&bender_pid_lane_ctl[lane]);
}

/* Ctls of stopped pools (P1 review L2). A pid tuple carrying one is ours
 * even though its chan is no longer any lane's ctl: it is routed by pid
 * (a worker-lane pid is dead after the stop sweep; a lane-0 proc still
 * lives and is reached through the current pool) instead of being pushed
 * into a channel nobody reads. Pinned ctls are never freed, so a pointer in
 * this set can never alias a newer channel. Bounded by pool starts x lanes. */
static BenderProcMutex bender_pid_retired_lock = BENDER_PROC_MUTEX_INITIALIZER;
static void **bender_pid_retired_ctls;
static size_t bender_pid_retired_count, bender_pid_retired_cap;

static void bender_pid_retire_ctl(BenderChannel *ctl) {
    if (NULL == ctl) return;
    bender_proc_mutex_lock(&bender_pid_retired_lock);
    if (bender_pid_retired_count == bender_pid_retired_cap) {
        size_t ncap = bender_pid_retired_cap ? bender_pid_retired_cap * 2 : 32;
        void **n = realloc(bender_pid_retired_ctls, ncap * sizeof(void *));
        if (NULL == n) {
            bender_proc_mutex_unlock(&bender_pid_retired_lock);
            BENDER_OUT_OF_MEMORY;
        }
        bender_pid_retired_ctls = n;
        bender_pid_retired_cap = ncap;
    }
    bender_pid_retired_ctls[bender_pid_retired_count++] = (void *) ctl;
    bender_proc_mutex_unlock(&bender_pid_retired_lock);
}

static int bender_pid_is_retired_ctl(void *chan) {
    int hit = 0;
    bender_proc_mutex_lock(&bender_pid_retired_lock);
    for (size_t i = 0; i < bender_pid_retired_count && !hit; i++) {
        hit = (bender_pid_retired_ctls[i] == chan);
    }
    bender_proc_mutex_unlock(&bender_pid_retired_lock);
    return hit;
}

/* Publish a lane's ctl for routing by lane id, pinned for process life. */
static void bender_pid_publish_ctl(int32_t lane, BenderChannel *ctl) {
    bender_abstract_head(ctl)->exported = 1;
    bender_atomic_ptr_store_release(&bender_pid_lane_ctl[lane], ctl);
}

/* M1: a VM started by ev/thread (or a lane, before it knows its id) marks
 * itself here; it is neither a lane nor the main VM, so its procs live in the
 * unroutable aux shard. */
static BENDER_THREAD_LOCAL int bender_proc_aux_vm = 0;
void bender_proc_mark_thread_vm(void) {
    bender_proc_aux_vm = 1;
}

/* ===== P-lanes: VM-per-core proc parallelism =====
 * N resident OS threads, each a full share-nothing VM (the ev/thread
 * body), each running a proc lane: a dispatcher that owns local procs
 * and services spawn/deliver requests marshaled from the main VM.
 * Per-proc heaps compose with per-VM collectors, so cores never
 * contend on a global GC — the BEAM shape. Lane 0 is the main VM;
 * workers are 1..N. Cross-lane handles are pid tuples
 * [:pid lane serial ctl] (resolve_mbox already speaks tuples; the
 * node field disambiguates lanes). */
static BENDER_THREAD_LOCAL BenderChannel **bender_lane_ctls;
static BENDER_THREAD_LOCAL BenderChannel *bender_lane0_ctl;
static BENDER_THREAD_LOCAL int32_t bender_lane_count;
static BENDER_THREAD_LOCAL int32_t bender_lane_rr;

/* Milestone 2c: work-stealing. The overflow queue is a global
 * threaded channel owned by the main VM (created at lanes-start,
 * rooted like lane0_ctl). Routed spawns under the :steal policy push
 * to it when the target ctl is at high water; dispatchers drain it
 * (up to K tasks) before parking on an empty ctl. Policy:
 * 0 = :round-robin (default), 1 = :least-loaded (reserved, behaves
 * as round-robin), 2 = :steal. Counters are the feature indication:
 * lanes-stats reports pushes/pulls so tests assert stealing actually
 * happened. */
static BENDER_THREAD_LOCAL BenderChannel *bender_lane_overflow;
static BENDER_THREAD_LOCAL int32_t bender_lane_policy;
static volatile BenderAtomicInt bender_lane_overflow_pushed;
static volatile BenderAtomicInt bender_lane_overflow_pulled;
/* Routed spawns that parked on a full ctl (:proc-spawn-write). */
static volatile BenderAtomicInt bender_lane_spawn_parked;
/* P0 occupancy probe: routed spawns sent to each worker lane (index =
 * lane - 1) by ANY non-lane VM, so the count stays right when several
 * producers route. Reset at lanes-start (no worker runs yet). */
static volatile BenderAtomicInt bender_lane_routed[64];

/* Milestone 2a: pool-style join. Workers launch with a completion lock.
 * lanes-stop asks every dispatcher to exit and wakes locally parked procs
 * (best effort). On POSIX, it waits a bounded grace per worker, joins
 * workers that finished and detaches stragglers. On Windows, it checks
 * completion and detaches without waiting. The owner releases the launch
 * reference for workers already finished; stragglers keep the loop alive
 * and post a completion callback to release it when they exit. */
typedef struct BenderLaneLaunch {
#ifdef _MSC_VER
    HANDLE thread;
#else
    pthread_t thread;
#endif
    BenderProcMutex lock;
#ifndef _MSC_VER
    pthread_cond_t cond;
#endif
    int exited;
    int detached; /* lock-protected: transfers launch cleanup to worker */
    BenderVM *owner;
    BenderBuffer *buf;
    uint32_t sandbox_flags;
    int32_t lane_id;
    BenderChannel *ctl; /* this lane's control channel; worker records it in TLS */
} BenderLaneLaunch;

static BENDER_THREAD_LOCAL BenderLaneLaunch **bender_lane_launches;

/* Grace per worker lane when stopping: procs parked in a single recv
 * wake and finish quickly; procs in long loops hit the grace and are
 * detached instead. */
#define BENDER_LANE_STOP_GRACE_SECONDS 2

static void bender_lane_launch_free(BenderLaneLaunch *L) {
#ifndef _MSC_VER
    pthread_mutex_destroy(&L->lock);
    pthread_cond_destroy(&L->cond);
#endif
    bender_free(L);
}

/* Runs on the launch owner after a detached worker has finished. The post
 * has its own event reference, released by self-pipe dispatch; this releases
 * the separate launch reference that otherwise keeps the owner loop alive. */
static void bender_lane_detached_complete(BenderEVGenericMessage msg) {
    BenderLaneLaunch *L = msg.argp;
    bender_ev_dec_refcount();
    bender_lane_launch_free(L);
}

static BENDER_THREAD_LOCAL BenderChannel *bender_lane_own_ctl;

/* ===== Per-lane funcdef code cache (Erlang code-area analog) =====
 * A cross-lane spawn used to marshal the whole funcdef (bytecode, constants,
 * source map, sub-defs) on every spawn, and the worker re-allocated and
 * re-verified it, although only the captured values differ between spawns of
 * one closure. Each worker-lane ctl now carries a BenderCodeCache: the pool
 * owner ships a funcdef to that lane once (DEFINE gen id body) and afterwards
 * names it (REF gen id). Wire format and full invariants:
 * docs/internals/proc-lanes.md, "Code cache".
 *
 * COMMIT RULE (stricter than "committed once enqueued"): the producer emits
 * REF only for ids the CONSUMER has acknowledged, i.e. after the worker VM has
 * unpacked, verified and installed the DEFINE (acks[] below). A REF can
 * therefore never be created before its DEFINE was unpacked on the lane, so
 * no delivery reordering -- pending-reader handoff, stale-reader push_head,
 * refused try-push and repack, write_pending, stop/drain -- can produce a
 * miss. Until the ack lands the producer simply keeps sending DEFINE
 * (idempotent on the lane: the body is parsed, not re-verified, and the
 * installed def is reused).
 *
 * ONLY IMMUTABLE DEFS ARE CACHED. A REF makes every proc on a lane share one
 * installed def, constants included, whereas a plain marshal gives each spawn
 * a fresh snapshot of them. Placement only looks at captures, so a def whose
 * constants reach a table (say `(def cfg @{...})` referenced by a top-level
 * defn) would otherwise freeze or accumulate state per lane. The first time
 * the producer meets a def it scans it (constants, sub-defs, function
 * constants and their defs); anything mutable -- array, table, buffer, fiber,
 * non-threaded abstract, a function constant that closes over envs -- or a
 * graph past the scan bound marks the def permanently uncacheable (negative
 * set) and it keeps marshalling plainly. */
#define BENDER_CODE_CACHE_CAP 4096
#define BENDER_CODE_CACHE_HASH (2 * BENDER_CODE_CACHE_CAP)
#define BENDER_CC_SCAN_BUDGET 4096
#define BENDER_CC_SCAN_DEPTH 64
#define BENDER_CC_NEG_HASH 8192

struct BenderCodeCache {
    BenderChannel *chan;   /* the worker ctl this cache serves (identity only) */
    int32_t generation;    /* pool generation, unique per lanes-start */
    int32_t lane_id;       /* 1..N */
    /* Written once before the ctl reaches any other thread. */
    BenderVM *producer_vm;
    /* Producer side: read and written only on the producer thread, except
     * producer_live, which foreign pops read (see may_pop). */
    volatile BenderAtomicInt producer_live; /* 0 once lanes-stop retired it */
    BenderFuncDef **pdefs; /* id -> def; marked by global collections */
    int32_t *pbytes;       /* id -> DEFINE body bytes (stats only) */
    int32_t *phash;        /* def* -> id+1, open addressing; 0 = empty */
    int32_t pcount;        /* next id; ids are monotonic and never reused */
    BenderFuncDef **nset;  /* defs found uncacheable; open addressing */
    int32_t ncount;
    /* Shared: stored (with release ordering) by the consumer after it
     * installs id, read (acquire) by the producer to choose DEFINE vs REF. */
    volatile BenderAtomicInt acks[BENDER_CODE_CACHE_CAP];
};

/* Kill switch BENDER_CODE_CACHE=0, read once at the first lanes-start. */
static int bender_cc_enabled = -1;
static volatile BenderAtomicInt bender_cc_generation_counter = 0;
/* Consumer-side counters (bumped by worker VMs). */
static volatile BenderAtomicInt bender_cc_registered = 0;
static volatile BenderAtomicInt bender_cc_redefines = 0;
/* Producer state: the pool owner's caches, one per worker lane. */
static BENDER_THREAD_LOCAL BenderCodeCache **bender_cc_producers = NULL;
static BENDER_THREAD_LOCAL int32_t bender_cc_nproducers = 0;
static BENDER_THREAD_LOCAL int32_t bender_cc_generation = 0;
static BENDER_THREAD_LOCAL double bender_cc_defines = 0;
static BENDER_THREAD_LOCAL double bender_cc_refs = 0;
static BENDER_THREAD_LOCAL double bender_cc_fallbacks = 0;
static BENDER_THREAD_LOCAL double bender_cc_bytes_saved = 0;
static BENDER_THREAD_LOCAL double bender_cc_uncacheable = 0;
static BENDER_THREAD_LOCAL double bender_cc_rejected = 0;
static BENDER_THREAD_LOCAL double bender_cc_cached = 0;
/* Consumer state: the worker VM's installed defs for its own ctl. */
static BENDER_THREAD_LOCAL BenderCodeCache *bender_cc_consumer = NULL;
static BENDER_THREAD_LOCAL int32_t bender_cc_consumer_gen = 0;
static BENDER_THREAD_LOCAL BenderFuncDef **bender_cc_cdefs = NULL;
static BENDER_THREAD_LOCAL int32_t bender_cc_ccount = 0;

static uint32_t bender_cc_hash(const BenderFuncDef *def) {
    uint64_t x = (uint64_t)(uintptr_t) def;
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    return (uint32_t) x;
}

/* This VM is the live producer of cc. producer_vm never changes after the
 * ctl is published and a foreign thread can never compare equal to it, so
 * only the producer thread ever reaches the (atomic) liveness read. */
static int bender_cc_is_producer(BenderCodeCache *cc) {
    return cc->producer_vm == &bender_vm &&
           0 != bender_atomic_load(&cc->producer_live);
}

int bender_code_cache_pack_enabled(BenderCodeCache *cc) {
    return NULL != cc && bender_cc_is_producer(cc);
}

/* ---- immutability scan (see "ONLY IMMUTABLE DEFS ARE CACHED") ---------- */
static int bender_cc_def_ok(BenderFuncDef *def, int depth, int32_t *budget);

static int bender_cc_value_ok(Bender x, int depth, int32_t *budget) {
    if (depth > BENDER_CC_SCAN_DEPTH || --(*budget) < 0) return 0;
    switch (bender_type(x)) {
        case BENDER_NIL:
        case BENDER_BOOLEAN:
        case BENDER_NUMBER:
        case BENDER_STRING:
        case BENDER_SYMBOL:
        case BENDER_KEYWORD:
        case BENDER_CFUNCTION:
        case BENDER_POINTER:
            return 1;
        case BENDER_TUPLE: {
            const Bender *t = bender_unwrap_tuple(x);
            for (int32_t i = 0; i < bender_tuple_length(t); i++)
                if (!bender_cc_value_ok(t[i], depth + 1, budget)) return 0;
            return 1;
        }
        case BENDER_STRUCT: {
            const BenderKV *st = bender_unwrap_struct(x);
            for (; NULL != st; st = bender_struct_proto(st)) {
                for (int32_t i = 0; i < bender_struct_capacity(st); i++) {
                    if (bender_checktype(st[i].key, BENDER_NIL)) continue;
                    if (!bender_cc_value_ok(st[i].key, depth + 1, budget) ||
                            !bender_cc_value_ok(st[i].value, depth + 1, budget)) return 0;
                }
            }
            return 1;
        }
        case BENDER_FUNCTION: {
            BenderFunction *f = bender_unwrap_function(x);
            /* A constant closure's envs travel inside the def: shared state. */
            if (NULL == f->def || f->def->environments_length > 0) return 0;
            return bender_cc_def_ok(f->def, depth + 1, budget);
        }
        case BENDER_ABSTRACT: {
            /* Threaded abstracts cross by pointer either way (same object
             * whether cached or not). A core/proc marshals as a handle naming
             * (lane, serial, ctl): an identity value, the same shared handle
             * a single VM would give every proc. Anything else deep-copies
             * per spawn, so it may carry state. */
            void *a = bender_unwrap_abstract(x);
            if (bender_abstract_type(a) == &bender_proc_type) return 1;
            return BENDER_MEMORY_THREADED_ABSTRACT ==
                   (bender_abstract_gcobject(a)->flags & BENDER_MEM_TYPEBITS);
        }
        default:
            /* array, table, buffer, fiber */
            return 0;
    }
}

static int bender_cc_def_ok(BenderFuncDef *def, int depth, int32_t *budget) {
    if (depth > BENDER_CC_SCAN_DEPTH || --(*budget) < 0) return 0;
    for (int32_t i = 0; i < def->constants_length; i++)
        if (!bender_cc_value_ok(def->constants[i], depth + 1, budget)) return 0;
    for (int32_t i = 0; i < def->defs_length; i++)
        if (!bender_cc_def_ok(def->defs[i], depth + 1, budget)) return 0;
    return 1;
}

/* Negative set: pointer identity only. A false hit (a freed def's address
 * reused by a new def) merely costs caching for that def, never
 * correctness, so negatives need no pinning. When full, defs are rescanned. */
static int bender_cc_neg_has(BenderCodeCache *cc, BenderFuncDef *def) {
    if (NULL == cc->nset) return 0;
    uint32_t h = bender_cc_hash(def) & (BENDER_CC_NEG_HASH - 1);
    while (NULL != cc->nset[h]) {
        if (cc->nset[h] == def) return 1;
        h = (h + 1) & (BENDER_CC_NEG_HASH - 1);
    }
    return 0;
}

static void bender_cc_neg_add(BenderCodeCache *cc, BenderFuncDef *def) {
    if (NULL == cc->nset) {
        cc->nset = bender_calloc(BENDER_CC_NEG_HASH, sizeof(BenderFuncDef *));
        if (NULL == cc->nset) return;
    }
    if (cc->ncount >= BENDER_CC_NEG_HASH / 2) return;
    uint32_t h = bender_cc_hash(def) & (BENDER_CC_NEG_HASH - 1);
    while (NULL != cc->nset[h]) h = (h + 1) & (BENDER_CC_NEG_HASH - 1);
    cc->nset[h] = def;
    cc->ncount++;
}

int bender_code_cache_emit(BenderCodeCache *cc, BenderFuncDef *def,
                           int32_t *gen, int32_t *id) {
    if (!bender_cc_is_producer(cc)) return 0;
    if (NULL == cc->phash) {
        cc->pdefs = bender_calloc(BENDER_CODE_CACHE_CAP, sizeof(BenderFuncDef *));
        cc->pbytes = bender_calloc(BENDER_CODE_CACHE_CAP, sizeof(int32_t));
        cc->phash = bender_calloc(BENDER_CODE_CACHE_HASH, sizeof(int32_t));
        if (NULL == cc->pdefs || NULL == cc->pbytes || NULL == cc->phash) {
            BENDER_OUT_OF_MEMORY;
        }
    }
    *gen = cc->generation;
    uint32_t h = bender_cc_hash(def) & (BENDER_CODE_CACHE_HASH - 1);
    while (cc->phash[h]) {
        int32_t i = cc->phash[h] - 1;
        if (cc->pdefs[i] == def) {
            *id = i;
            if (bender_atomic_load(&cc->acks[i])) {
                bender_cc_refs += 1;
                bender_cc_bytes_saved += cc->pbytes[i];
                return 2;
            }
            bender_cc_defines += 1;
            return 1;
        }
        h = (h + 1) & (BENDER_CODE_CACHE_HASH - 1);
    }
    if (cc->pcount >= BENDER_CODE_CACHE_CAP) {
        /* Full: no eviction (ids are never reused), plain marshal instead. */
        bender_cc_fallbacks += 1;
        return 0;
    }
    if (bender_cc_neg_has(cc, def)) {
        bender_cc_uncacheable += 1;
        return 0;
    }
    int32_t budget = BENDER_CC_SCAN_BUDGET;
    if (!bender_cc_def_ok(def, 0, &budget)) {
        bender_cc_neg_add(cc, def);
        bender_cc_rejected += 1;
        bender_cc_uncacheable += 1;
        return 0;
    }
    int32_t i = cc->pcount++;
    cc->pdefs[i] = def;
    cc->pbytes[i] = 0;
    cc->phash[h] = i + 1;
    *id = i;
    /* Pinned against scoped sweeps for as long as the id is live; the
     * table is marked by global collections (gc.c). */
    bender_gc_pin_funcdef_shared(def);
    bender_cc_cached += 1;
    bender_cc_defines += 1;
    return 1;
}

/* M1: only the lane's own worker, or the live pool owner (whose table can
 * resolve every id it assigned), may take from a cached ctl. Anyone else
 * would decode REFs it cannot resolve. */
int bender_code_cache_may_pop(BenderCodeCache *cc) {
    if (NULL != bender_lane_own_ctl && bender_lane_own_ctl == cc->chan) return 1;
    return bender_cc_is_producer(cc);
}

void bender_code_cache_note_define(BenderCodeCache *cc, int32_t id, int32_t bytes) {
    if (NULL != cc->pbytes && id >= 0 && id < cc->pcount) cc->pbytes[id] = bytes;
}

int bender_code_cache_check_gen(BenderCodeCache *cc, int32_t gen) {
    return gen == cc->generation;
}

static int bender_cc_bound(BenderCodeCache *cc) {
    return bender_cc_consumer == cc && bender_cc_consumer_gen == cc->generation &&
           NULL != bender_cc_cdefs;
}

int bender_code_cache_is_consumer(BenderCodeCache *cc) {
    if (bender_cc_bound(cc)) return 1;
    /* Only the lane's own worker VM installs: lanes pop nothing but their
     * own ctl, and a worker keeps one ctl for its whole life. */
    if (NULL == bender_lane_own_ctl || bender_lane_own_ctl != cc->chan) return 0;
    if (NULL == bender_cc_cdefs) {
        bender_cc_cdefs = bender_calloc(BENDER_CODE_CACHE_CAP, sizeof(BenderFuncDef *));
        if (NULL == bender_cc_cdefs) BENDER_OUT_OF_MEMORY;
    } else {
        memset(bender_cc_cdefs, 0, BENDER_CODE_CACHE_CAP * sizeof(BenderFuncDef *));
    }
    bender_cc_ccount = 0;
    bender_cc_consumer = cc;
    bender_cc_consumer_gen = cc->generation;
    return 1;
}

BenderFuncDef *bender_code_cache_resolve(BenderCodeCache *cc, int32_t id) {
    if (id < 0 || id >= BENDER_CODE_CACHE_CAP) return NULL;
    if (bender_cc_bound(cc)) {
        return id < bender_cc_ccount ? bender_cc_cdefs[id] : NULL;
    }
    /* The producer decoding its own refused/discarded payload: its table
     * is the authority for the ids it assigned, and those defs are pinned. */
    if (bender_cc_is_producer(cc) && NULL != cc->pdefs && id < cc->pcount) {
        return cc->pdefs[id];
    }
    return NULL;
}

void bender_code_cache_register(BenderCodeCache *cc, int32_t id, BenderFuncDef *def) {
    if (id < 0 || id >= BENDER_CODE_CACHE_CAP || !bender_cc_bound(cc)) return;
    if (NULL != bender_cc_cdefs[id]) return;
    bender_cc_cdefs[id] = def;
    if (id >= bender_cc_ccount) bender_cc_ccount = id + 1;
    /* Same pinning as the producer: scoped sweeps on this lane can no longer
     * free any part of the installed graph. */
    bender_gc_pin_funcdef_shared(def);
    /* Publish only after the def is installed in this VM's table. The
     * ordered store pairs with the producer's acquire load in emit. */
    bender_atomic_store_release(&cc->acks[id], 1);
    bender_atomic_inc(&bender_cc_registered);
}

void bender_code_cache_note_redefine(void) {
    bender_atomic_inc(&bender_cc_redefines);
}

BENDER_NO_RETURN void bender_code_cache_fatal(BenderCodeCache *cc, int32_t gen,
        int32_t id, const char *why) {
    fprintf(stderr,
            "bender: code cache %s: funcdef id %d (payload generation %d, "
            "cache generation %d, lane %d) cannot be resolved on this VM. The "
            "producer only names ids the lane acknowledged, so this is a broken "
            "protocol invariant; aborting rather than running unknown code.\n",
            why, (int) id, (int) gen, (int) cc->generation, (int) cc->lane_id);
    fflush(stderr);
    abort();
}

static void bender_cc_producer_retire(BenderCodeCache *cc) {
    /* Not live first: from here on pack, resolve and may_pop ignore it. */
    bender_atomic_store_release(&cc->producer_live, 0);
    bender_free(cc->pdefs);
    bender_free(cc->pbytes);
    bender_free(cc->phash);
    bender_free(cc->nset);
    cc->pdefs = NULL;
    cc->pbytes = NULL;
    cc->phash = NULL;
    cc->nset = NULL;
    cc->pcount = 0;
    cc->ncount = 0;
}

void bender_code_cache_free(BenderCodeCache *cc) {
    if (NULL == cc) return;
    /* Channel deinit: no VM holds the channel any more. A producer that is
     * still attached would mean an unretired pool; drop its arrays anyway. */
    bender_free(cc->pdefs);
    bender_free(cc->pbytes);
    bender_free(cc->phash);
    bender_free(cc->nset);
    bender_free(cc);
}

/* Funcdefs are not first-class values, so the tables are marked by this hook
 * from global collections (bender_mark_roots: global minor and major). Scoped
 * collections skip it: every cached graph was pinned shared when it was
 * pinned/installed (bender_gc_pin_funcdef_shared), so owner-filtered sweeps
 * cannot free it. */
void bender_proc_code_cache_mark(void) {
    for (int32_t k = 0; k < bender_cc_nproducers; k++) {
        BenderCodeCache *cc = bender_cc_producers[k];
        if (NULL == cc || NULL == cc->pdefs || !bender_cc_is_producer(cc)) continue;
        for (int32_t i = 0; i < cc->pcount; i++) {
            if (NULL != cc->pdefs[i]) bender_gc_mark_funcdef_root(cc->pdefs[i]);
        }
    }
    if (NULL != bender_cc_cdefs) {
        for (int32_t i = 0; i < bender_cc_ccount; i++) {
            if (NULL != bender_cc_cdefs[i]) bender_gc_mark_funcdef_root(bender_cc_cdefs[i]);
        }
    }
}

/* Worker thread exit: the VM (and every installed def) is gone. */
static void bender_cc_consumer_clear(void) {
    bender_free(bender_cc_cdefs);
    bender_cc_cdefs = NULL;
    bender_cc_ccount = 0;
    bender_cc_consumer = NULL;
    bender_cc_consumer_gen = 0;
}

static void bender_cc_pool_stop(void);

/* lanes-start: new generation, fresh producer tables and counters. */
static void bender_cc_pool_start(int32_t count) {
    if (bender_cc_enabled < 0) {
        const char *e = getenv("BENDER_CODE_CACHE");
        bender_cc_enabled = (NULL != e && 0 == strcmp(e, "0")) ? 0 : 1;
    }
    /* A previous start that failed part-way can leave live producers. */
    bender_cc_pool_stop();
    /* Generations are positive int32 and never reused; once the space is
     * exhausted (2^31 pool starts) new pools simply run uncached. */
    BenderAtomicInt g = bender_atomic_inc(&bender_cc_generation_counter);
    int gen_ok = g > 0 && g < INT32_MAX;
    if (!gen_ok) {
        bender_atomic_dec(&bender_cc_generation_counter);
        g = 0;
    }
    bender_cc_generation = (int32_t) g;
    bender_cc_defines = 0;
    bender_cc_refs = 0;
    bender_cc_fallbacks = 0;
    bender_cc_bytes_saved = 0;
    bender_cc_uncacheable = 0;
    bender_cc_rejected = 0;
    bender_cc_cached = 0;
    bender_cc_registered = 0;
    bender_cc_redefines = 0;
    if (!bender_cc_enabled || !gen_ok || count <= 0) return;
    bender_cc_producers = bender_calloc((size_t) count, sizeof(BenderCodeCache *));
    if (NULL == bender_cc_producers) BENDER_OUT_OF_MEMORY;
    bender_cc_nproducers = count;
}

static void bender_cc_attach(int32_t index, BenderChannel *ctl) {
    if (NULL == bender_cc_producers || index >= bender_cc_nproducers) return;
    BenderCodeCache *cc = bender_calloc(1, sizeof(BenderCodeCache));
    if (NULL == cc) BENDER_OUT_OF_MEMORY;
    cc->chan = ctl;
    cc->generation = bender_cc_generation;
    cc->lane_id = index + 1;
    cc->producer_vm = &bender_vm;
    cc->producer_live = 1;
    bender_channel_set_code_cache(ctl, cc);
    bender_cc_producers[index] = cc;
}

/* lanes-stop: unpin and drop every producer table. A straggler ctl keeps its
 * (now producer-less) cache until the channel itself is freed; later pushes
 * to it marshal plainly. */
static void bender_cc_pool_stop(void) {
    for (int32_t k = 0; k < bender_cc_nproducers; k++) {
        if (NULL != bender_cc_producers[k]) bender_cc_producer_retire(bender_cc_producers[k]);
    }
    bender_free(bender_cc_producers);
    bender_cc_producers = NULL;
    bender_cc_nproducers = 0;
}

static void bender_lane_stop_trace(int32_t lane);
#ifdef _MSC_VER
static DWORD WINAPI bender_lane_thread_body(LPVOID p) {
#else
static void *bender_lane_thread_body(void *p) {
#endif
    bender_vm.is_lane_vm = 1;
    BenderLaneLaunch *L = p;
    bender_vm.lane_id = L->lane_id;
    bender_lane_own_ctl = L->ctl;
    BenderEVGenericMessage args;
    memset(&args, 0, sizeof(args));
    args.tag = 0x1 /* :n — the caller never awaits us */
        | 0x8 /* BENDER_THREAD_NODEINIT_FLAG — see ev.c */;
    args.argi = L->sandbox_flags;
    args.argp = L->buf;
    args.fiber = NULL;
    bender_go_thread_subr(args);
    bender_lane_stop_trace(L->lane_id);
    /* The worker VM is gone: so is every def its code cache installed. */
    bender_cc_consumer_clear();
    bender_proc_mutex_lock(&L->lock);
    L->exited = 1;
    int detached = L->detached;
    BenderVM *owner = L->owner;
#ifndef _MSC_VER
    pthread_cond_broadcast(&L->cond);
#endif
    bender_proc_mutex_unlock(&L->lock);
    bender_vm.is_lane_vm = 0;
    bender_vm.lane_id = 0;
    if (detached) {
        BenderEVGenericMessage done = {0};
        done.argp = L;
        /* Final access to L: the owner callback may free it immediately. */
        bender_ev_post_internal(owner, bender_lane_detached_complete, done);
    }
    return 0;
}

/* P-lanes: with lanes active, route round-robin to a worker VM. The
 * entry marshals over a threaded channel; the handle is a pid tuple
 * [:pid lane serial ctl] (resolve_mbox speaks tuples, so proc/send
 * works unchanged). Local spawns (proc/spawn-local, lane-internal
 * spawns) call the impl directly. */
static int32_t bender_os_cpu_count(void);
static int32_t bender_lanes_start_impl(int32_t count, int affinity);

/* Opt-in lazy multi-core startup the first time a routed proc is spawned.
 *
 * The lane machinery only activates once lanes exist, so without this a plain
 * proc/spawn loop silently uses one core forever while Go and Erlang start
 * their schedulers at boot. Autostart lives HERE rather than in boot.ben
 * because boot.ben also runs during image generation, where spawning lanes
 * hangs the build (observed: bender_boot stuck in the lane join).
 *
 * Opt in with BENDER_LANES=<n>; unset or 0 keeps one VM. Each VM
 * autostarts once; a failed start leaves lanes at 0 rather than erroring, so a
 * sandboxed embedder that forbids threads keeps working single-threaded. */
static void bender_lanes_maybe_autostart(void) {
    static BENDER_THREAD_LOCAL int attempted = 0;
    if (attempted || bender_lane_count > 0) return;
    attempted = 1;
    /* Uniform core/proc handles are retained, but autostart remains opt-in.
     * The default-on release audit passed short-run correctness and shutdown
     * gates; unsafe handle copies still accumulate ctl reference claims.
     * See docs/internals/lanes-release-decision.md before enabling a default.
     * Explicit BENDER_LANES=<n> and proc/lanes-start remain available. */
    const char *raw = getenv("BENDER_LANES");
    if (NULL == raw || 0 == strcmp(raw, "0")) return;
    int32_t count = -1;
    if (NULL != raw) {
        long v = strtol(raw, NULL, 10);
        if (v > 0) count = (int32_t) v;
    }
    if (count < 0) {
        count = bender_os_cpu_count() - 1;
        if (count < 1) count = 1;
    }
    if (count > 64) count = 64;
    /* The worker dispatcher comes from boot; without it we cannot run lanes. */
    {
        Bender w = bender_wrap_nil();
        if (NULL != bender_vm.root_fiber && NULL != bender_vm.root_fiber->env) {
            w = bender_table_get(bender_vm.root_fiber->env,
                    bender_ckeywordv("proc-lane-worker"));
        }
        if (bender_checktype(w, BENDER_NIL) && NULL != bender_vm.top_dyns) {
            w = bender_table_get(bender_vm.top_dyns,
                    bender_ckeywordv("proc-lane-worker"));
        }
        if (!bender_checktype(w, BENDER_FUNCTION)) return;
    }
    (void) bender_lanes_start_impl(count, 0);
}

/* Does this captured value denote mutable cross-lane state?
 *
 * Remote spawn marshals the closure, so a captured array/table/buffer/fiber (or
 * a plain channel) becomes a detached copy in the worker: mutations the worker
 * makes are invisible to the spawner and vice versa. That is silent, which is
 * how it broke suite-proc's "body ran". Detect it so the spawn can say so
 * instead of quietly doing the wrong thing.
 *
 * Immutable values (nil/bool/number/string/symbol/keyword/tuple-of-these) are
 * fine to copy. Threaded channels and abstract handles are explicit carriers,
 * so they are allowed too. */
static int bender_proc_capture_is_mutable(Bender x) {
    switch (bender_type(x)) {
        case BENDER_ARRAY:
        case BENDER_TABLE:
        case BENDER_BUFFER:
        case BENDER_FIBER:
        case BENDER_STRUCT:
            return 1;
        default:
            return 0;
    }
}

/* Return the index of the first mutable capture in `func`'s environments, or
 * -1 when the closure captures only copy-safe values. */
static int32_t bender_proc_find_mutable_capture(BenderFunction *func) {
    if (NULL == func || NULL == func->def) return -1;
    int32_t numenvs = func->def->environments_length;
    int32_t slot = 0;
    for (int32_t e = 0; e < numenvs; e++) {
        BenderFuncEnv *env = func->envs[e];
        if (NULL == env) continue;
        int32_t len = env->length;
        for (int32_t i = 0; i < len; i++) {
            Bender v;
            if (env->offset > 0 && NULL != env->as.fiber) {
                v = env->as.fiber->data[env->offset + i];
            } else if (NULL != env->as.values) {
                v = env->as.values[i];
            } else {
                continue;
            }
            if (bender_proc_capture_is_mutable(v)) return slot;
            slot++;
        }
    }
    return -1;
}

/* Dependency-aware placement: a closure that captures a pid tuple is
 * usually spawning a child that will communicate with that pid. Keep the
 * child on the captured pid's lane, like OTP placing a spawned process on
 * the current scheduler. Round-robin remains for independent spawns. */
static int32_t bender_proc_find_pid_lane(BenderFunction *func) {
    if (NULL == func || NULL == func->def) return 0;
    int32_t numenvs = func->def->environments_length;
    for (int32_t e = 0; e < numenvs; e++) {
        BenderFuncEnv *env = func->envs[e];
        if (NULL == env) continue;
        int32_t len = env->length;
        for (int32_t i = 0; i < len; i++) {
            Bender v;
            if (env->offset > 0 && NULL != env->as.fiber) {
                v = env->as.fiber->data[env->offset + i];
            } else if (NULL != env->as.values) {
                v = env->as.values[i];
            } else {
                continue;
            }
            /* Affinity source 1: a captured remote HANDLE (the uniform
             * shape proc/spawn returns). Its lane field is the home lane;
             * placing the child there keeps the chain's hops same-lane, the
             * same locality the pid-tuple shape gave before handles existed.
             * Losing this was the wave regression: every hop crossed lanes
             * and paid two dispatcher forwards (500K wave 2958 -> 6748 ms). */
            if (bender_checktype(v, BENDER_ABSTRACT) &&
                    bender_abstract_type(bender_unwrap_abstract(v)) == &bender_proc_type) {
                BenderProcess *cp = (BenderProcess *) bender_unwrap_abstract(v);
                if (cp->lane > 0 && cp->lane <= 64) return cp->lane;
                continue;
            }
            /* Affinity source 2: a captured pid tuple (legacy shape). */
            if (!bender_checktype(v, BENDER_TUPLE)) continue;
            const Bender *tup = bender_unwrap_tuple(v);
            if (4 != bender_tuple_length(tup)) continue;
            if (!bender_checktype(tup[0], BENDER_KEYWORD) ||
                    bender_unwrap_keyword(tup[0]) !=
                    bender_unwrap_keyword(bender_ckeywordv("pid"))) continue;
            if (!bender_checktype(tup[1], BENDER_NUMBER)) continue;
            int32_t lane = (int32_t) bender_unwrap_number(tup[1]);
            if (lane > 0 && lane <= 64) return lane;
        }
    }
    return 0;
}

/* ---- same-lane routed spawn batching ------------------------------------
 * One lane-control message per spawn was costing ~8.5 us/spawn. Split by what
 * each part is charged PER (tools/push-split-probe.patch on
 * bench/spawn-only-chain.ben, N=200,000):
 *
 *   bender_loop1_poll_now drain                 3.22  us/spawn  per message
 *   push remainder (lock, queue, pending read)  ~1.0  us/spawn  per message
 *   bender_ev_post_event pipe post              0.119 us/spawn  per message
 *   bender_chan_pack closure marshal            1.089 us/spawn  per CLOSURE
 *
 * ~4.3 us is per-MESSAGE and amortises with the batch factor; the marshal is
 * per-closure and does not. Target ~4.2-4.5 us/spawn, about 2x.
 *
 * NOT the rejected "drain less often" change, which cut the drain's frequency
 * while event production stayed at one per spawn and merely moved cost into
 * push. This cuts event PRODUCTION.
 *
 * THE MARSHAL IS EAGER, and that is load-bearing, not an optimisation. The
 * entry carries a pre-marshalled BUFFER, not a live function. A batch holding
 * bender_wrap_function(func) would defer the marshal to flush time, and the
 * marshal is what SNAPSHOTS captured values -- so every batched closure would
 * observe a later value of anything the spawner mutates afterwards. Measured:
 * five procs closing over the spawner's loop variable returned [1 4 9 16 25]
 * instead of [0 1 4 9 16]. A semantic bug, not a performance detail.
 * Both this eager path and the unbatched path marshal each closure separately:
 * seen_defs is reset for each bender_marshal call. The batch path still shares
 * no funcdefs across spawns; the unbatched path now does, through the per-lane
 * code cache on the ctl ("Per-lane funcdef code cache" above), which the eager
 * batch marshal deliberately bypasses. A deferred whole-batch marshal could
 * deduplicate them, but its invalid capture semantics exclude it.
 *
 * THREE flush obligations, each for a different reason:
 *
 *  ORDERING -- the lane ctl is FIFO and the dispatcher resolves a delivery
 *  with (get serials serial) under an if-let with NO else branch, so a
 *  :deliver, :proc-fwd, :kill or :proc-monitor reaching the lane BEFORE the
 *  :spawn that creates its serial is dropped SILENTLY. Flushed from
 *  bender_channel_push: one choke point no future caller can bypass.
 *
 *  LIVENESS -- a program that spawns fewer than the batch limit and then waits
 *  has no size or ordering trigger, and its procs would never reach the lane.
 *  Flushed from bender_await, which is the single path every event wait takes
 *  and which a spawn burst never reaches. Loop-level predicates were tried and
 *  all failed: at the top of bender_loop1 and at its idle point they fire
 *  throughout a burst (the main VM's run queue is legitimately empty because
 *  the procs sit on a lane), collapsing the average batch to ~1 and making
 *  200,000 spawns 7,224 ms -- worse than no batching.
 *
 *  BACKPRESSURE -- a spawn into a FULL ctl must SUSPEND the calling fiber
 *  (test/suite-proc-spawn-return.ben installs a gated worker, fills the ctl
 *  and asserts :suspended). Only the :proc-spawn-write plan return can do
 *  that, so a full ctl bypasses batching entirely and takes the original
 *  single-spawn path verbatim.
 *
 * Also bypassed under :steal: batching leaves a ctl message queued, which
 * makes bender_channel_count(ctl) >= 1 true and activates that policy's
 * never-exercised overflow branch, which does not work (its mode-2 push hands
 * the pulling lane a corrupted task). Repairing :steal is separate work. */
/* OPT-IN, default OFF, via BENDER_SPAWN_BATCH=<n>. Batching is a measured
 * TRADE, not a free win, so the default must not impose it:
 *
 *   N=100,000   spawn 840 -> 249 ms (3.4x)   wave 146 -> 397 ms (2.7x WORSE)
 *               total 986 -> 647 ms (1.5x)   RSS 328 -> 362 MB (+10%)
 *   N=200,000   spawn 1448 -> 701 ms (2.1x)  wave 320 -> 715 ms (2.2x WORSE)
 *               total 1768 -> 1416 ms (1.25x) RSS 663 -> 728 MB (+10%)
 *
 * Historical matched alternating runs, min of 2 by total. wave.ben's spawn
 * timer ends at producer-side spawn returns, not lane-side readiness. Its
 * wave includes outstanding construction, first resume/mailbox setup, message
 * passing, GC and completion. These numbers do NOT establish a steady-state
 * messaging regression or predict a game loop's throughput.
 *
 * The earlier explanation based on lost cross-spawn funcdef deduplication is
 * retracted: the unbatched path also marshals each closure independently.
 * Use the separate wave-fenced.ben and wave-warm.ben diagnostics to distinguish
 * construction/first-use effects from repeat traversal costs. Keep batching
 * opt-in until the relevant workloads and lifecycle paths are validated. */
#define BENDER_LANE_CTL_CAP 4096

static BENDER_THREAD_LOCAL int32_t bender_spawn_batch_max = -1;

static int32_t bender_spawn_batch_limit(void) {
    if (bender_spawn_batch_max < 0) {
        const char *e = getenv("BENDER_SPAWN_BATCH");
        int32_t v = (NULL != e) ? (int32_t) strtol(e, NULL, 10) : 1;
        if (v < 1) v = 1;
        if (v > 64) v = 64;
        bender_spawn_batch_max = v;
    }
    return bender_spawn_batch_max;
}

static BENDER_THREAD_LOCAL BenderChannel *bender_spawn_batch_ctl = NULL;
static BENDER_THREAD_LOCAL BenderArray *bender_spawn_batch = NULL;
static BENDER_THREAD_LOCAL int bender_spawn_batch_flushing = 0;

void bender_proc_spawn_batch_mark(void) {
    /* At most 64 entries, each holding opaque serialized bytes rather than
     * captured process graphs. Scoped minors do not scan generic C roots. */
    if (NULL == bender_spawn_batch || 0 == bender_spawn_batch->count) return;
    /* The batch array outlives the entries pushed into it: after two
     * collections its page is old, and the minor's old-clean gate would skip
     * traversal and let its YOUNG entries be swept. Force traversal for just
     * this bounded root (<= 64 shallow [:spawn serial cap BUFFER] tuples). */
    int saved_minor_phase = bender_vm.gc_minor_phase;
    bender_vm.gc_minor_phase = 0;
    bender_mark(bender_wrap_array(bender_spawn_batch));
    bender_vm.gc_minor_phase = saved_minor_phase;
}

/* A TUPLE SNAPSHOT of the entries, never the live array: the array is cleared
 * as soon as the push is accepted, and a message still aliasing it would carry
 * zero entries, silently losing every spawn in the batch. */
static Bender bender_spawn_batch_message(void) {
    Bender entries = bender_wrap_tuple(
            bender_tuple_n(bender_spawn_batch->data, bender_spawn_batch->count));
    Bender m[4];
    m[0] = bender_ckeywordv("spawn-batch");
    m[1] = bender_wrap_number(0);
    m[2] = bender_wrap_number(0);
    m[3] = entries;
    return bender_wrap_tuple(bender_tuple_n(m, 4));
}

/* Push the pending batch. Never parks, never longjmps.
 *
 * MODE 3, not 2. Mode 3 is the try-push: on a full queue it reports without
 * buffering AND calls bender_chan_unpack, so a refused attempt leaves no
 * unreconciled marshal buffer. Mode 2 is choice-write (select semantics) whose
 * pushes ignore their return value; used as a try-push it left the lane's
 * unmarshalled copy pointing into a dead marshal buffer and the next
 * collection died in bender_mark_fiber on a garbage abstract type pointer.
 *
 * A batch cannot use the plan return (its other pids are already with the
 * program, so there is no frame to defer to) and bender_await is a longjmp, so
 * backpressure here is drain-and-retry. It terminates because the target lane
 * consumes ctl on its own thread. The message is gcrooted across the retry:
 * bender_loop1_poll_now can collect and it is otherwise reachable only from
 * this C local. */
static void bender_spawn_batch_push(void) {
    if (NULL == bender_spawn_batch || 0 == bender_spawn_batch->count) return;
    BenderChannel *ctl = bender_spawn_batch_ctl;
    if (NULL == ctl) { bender_spawn_batch->count = 0; return; }
    Bender msg = bender_spawn_batch_message();
    bender_gcroot(msg);
    bender_spawn_batch_flushing = 1;
    while (bender_channel_push(ctl, msg, 3)) {
        bender_loop1_poll_now();
    }
    bender_spawn_batch_flushing = 0;
    bender_gcunroot(msg);
    bender_spawn_batch->count = 0;
    bender_spawn_batch_ctl = NULL;
}

/* Flush a batch pending for this ctl, or for ANY ctl when chan is NULL (the
 * liveness call from bender_await). Cheap and non-reentrant. */
void bender_proc_spawn_batch_flush_for(void *chan) {
    if (bender_spawn_batch_flushing) return;
    if (NULL == bender_spawn_batch_ctl) return;
    if (NULL != chan && chan != (void *) bender_spawn_batch_ctl) return;
    bender_spawn_batch_push();
}


/* Allocate a remote handle: a core/proc abstract that names a process living
 * on another lane by its directory pid. This is what a routed spawn returns,
 * so spawn's return type no longer depends on whether lanes are active.
 * fiber/mbox/sup stay NULL: nothing about the far process is local, and every
 * predicate/GC path already null-guards them. No channel pointer is stored:
 * the lane's ctl is found by lane id (bender_pid_ctl_for) when needed. */
static Bender bender_proc_make_handle(int32_t lane, uint64_t pid) {
    BenderProcess *proc = bender_abstract(&bender_proc_type,
                                          sizeof(BenderProcess));
    memset(proc, 0, sizeof(*proc));
    proc->exit_reason = bender_wrap_nil();
    proc->pid = pid;
    proc->lane = lane;
    proc->mbox_cap = 0;
    return bender_wrap_abstract(proc);
}

/* A reservation guard rides in a [:proc-spawn-write ...] plan: the boot
 * wrapper commits it once its parked control-channel write went through. If
 * the write is canceled the guard is never committed, and when it is
 * collected it frees the reserved pid (P1 review M3). Wrapping the give in a
 * try instead would nest a fiber and change the parked fiber's status. */
typedef struct {
    uint64_t pid;
    int committed;
} BenderSpawnGuard;

static int bender_spawn_guard_gc(void *p, size_t size) {
    (void) size;
    BenderSpawnGuard *g = (BenderSpawnGuard *) p;
    if (!g->committed) bender_pid_free(g->pid, BENDER_PID_EXIT_UNKNOWN);
    return 0;
}

static const BenderAbstractType bender_spawn_guard_type = {
    "core/spawn-reservation",
    bender_spawn_guard_gc,
    NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL
};

/* The part of a routed spawn that can panic after its pid is reserved: the
 * closure marshal (eager for batches, inside the try-push otherwise). Run
 * under bender_try by bender_proc_spawn_routed, which frees the reservation
 * on a panic (P1 review M3). */
static Bender bender_proc_spawn_routed_send(BenderFunction *func, int32_t cap, int32_t lane,
                                            BenderChannel *ctl, uint64_t rpid, double serial) {
    /* L5: the message carries the reserved pid's origin lane as well, so the
     * lane rebuilds the FULL pid instead of assuming origin == its own id. */
    Bender msg[5];
    msg[0] = bender_ckeywordv("spawn");
    msg[1] = bender_wrap_number(serial);
    msg[2] = bender_wrap_number(cap);
    msg[3] = bender_wrap_function(func);
    msg[4] = bender_wrap_integer(BENDER_PID_ORIGIN(rpid));
    Bender spawn_msg = bender_wrap_tuple(bender_tuple_n(msg, 5));
    /* UNREACHABLE since P0.6: proc/lanes-policy refuses :steal, so policy 2
     * is never set. Kept for P4, which must first fix what
     * gmp-scheduler-design.md section 6.1 lists here: the mode-2 push
     * (use mode 3; today an accepted push also falls through to the ctl
     * path), the blocking pop in proc/lane-pull, and stolen handles that
     * keep naming this lane.
     *
     * Milestone 2c: :steal policy offloads to the overflow queue when
     * the target ctl is at high water (3/4 capacity). The task runs
     * wherever a lane pulls it; the spawner's pid tuple keeps the
     * spawn-time lane (documented: sends via that tuple may hit
     * :noproc for pulled procs -- communicate via closures or the
     * proc's own self-pid). Try-mode never blocks the spawner. */
    if (2 == bender_lane_policy && NULL != bender_lane_overflow &&
            bender_channel_count(ctl) >= 1) {
        int pr = bender_channel_push(bender_lane_overflow, spawn_msg, 2);
        /* Try-mode convention: 0 = refused (queue full), nonzero =
         * enqueued. (Mode 0 is the opposite: 0 = delivered now,
         * nonzero = the caller must await the parked push.) */
        if (pr != 0) {
        bender_atomic_inc(&bender_lane_overflow_pushed);
        /* Wakeup: a dispatcher that just parked on an empty ctl will
         * not see the overflow push (pull happens before parking).
         * Nudge the next lane to drain the queue; it keeps pulling
         * until the overflow is empty. */
        if (bender_lane_count > 0) {
            BenderChannel *wake = bender_lane_ctls[
                    (bender_lane_rr + 1) % bender_lane_count];
            if (NULL != wake) {
                Bender wup[1];
                wup[0] = bender_ckeywordv("pull");
                (void) bender_channel_push(wake,
                        bender_wrap_tuple(bender_tuple_n(wup, 1)), 2);
            }
        }
        return bender_proc_make_handle(lane + 1, rpid);
        }
        /* try-push refused (full): fall through to the ctl path */
    }
    /* Batched path, unless disabled or bypassed (see the header comment).
     * A limit of 1 means OFF: preserve the original path entirely, including
     * its message representation and poll cadence, not a one-entry batch. */
    if (bender_spawn_batch_limit() > 1 && 2 != bender_lane_policy &&
            bender_channel_count(ctl) < BENDER_LANE_CTL_CAP) {
        if (NULL == bender_spawn_batch) {
            bender_spawn_batch = bender_array(bender_spawn_batch_limit());
            bender_gcroot(bender_wrap_array(bender_spawn_batch));
        }
        if (NULL != bender_spawn_batch_ctl && ctl != bender_spawn_batch_ctl) {
            bender_spawn_batch_push();
        }
        /* EAGER marshal: snapshot the closure HERE, where the spawn happens.
         * Deferring it to flush time would let the closure observe later
         * values of the spawner's mutable captures. */
        BenderBuffer *ebuf = bender_buffer(64);
        bender_marshal(ebuf, bender_wrap_function(func), NULL,
                       BENDER_MARSHAL_UNSAFE);
        Bender e[5];
        e[0] = bender_ckeywordv("spawn");
        e[1] = bender_wrap_number(serial);
        e[2] = bender_wrap_number(cap);
        e[3] = bender_wrap_buffer(ebuf);
        e[4] = bender_wrap_integer(BENDER_PID_ORIGIN(rpid));
        bender_spawn_batch_ctl = ctl;
        bender_array_push(bender_spawn_batch,
                          bender_wrap_tuple(bender_tuple_n(e, 5)));
        Bender bpid = bender_proc_make_handle(lane + 1, rpid);
        if (bender_spawn_batch->count >= bender_spawn_batch_limit()) {
            bender_spawn_batch_push();
        }
        return bpid;
    }
    bender_spawn_batch_push();

    /* Try-mode never parks: preserve the immediate path when accepted. */
    int needs_write = bender_channel_push(ctl, spawn_msg, 3);
    Bender pid = bender_proc_make_handle(lane + 1, rpid);
    if (!needs_write) return pid;
    bender_atomic_inc(&bender_lane_spawn_parked);
    /* A parked C write resumes with its channel, not at this C frame. The boot
     * wrapper retains the intended handle across its blocking give. */
    BenderSpawnGuard *guard = bender_abstract(&bender_spawn_guard_type, sizeof(BenderSpawnGuard));
    guard->pid = rpid;
    guard->committed = 0;
    Bender plan[5];
    plan[0] = bender_ckeywordv("proc-spawn-write");
    plan[1] = pid;
    plan[2] = bender_wrap_abstract(ctl);
    plan[3] = spawn_msg;
    plan[4] = bender_wrap_abstract(guard);
    return bender_wrap_tuple(bender_tuple_n(plan, 5));
}

static Bender bender_proc_spawn_routed(BenderFunction *func, int32_t cap) {
    bender_lanes_maybe_autostart();
    if (0 == bender_lane_count) return cfun_proc_spawn_impl(func, cap, 0);
    /* Crossing a lane boundary marshals the closure, so a MUTABLE capture
     * would arrive as a detached copy: the worker's writes would be invisible
     * to the spawner. Rather than erroring, place such a proc on THIS VM.
     *
     * That is the semantically correct choice, not a compromise: capturing a
     * mutable value is how a caller says "this process shares state with me",
     * and only a same-VM spawn honours it. The proc still runs concurrently
     * with the spawner (same VM, cooperative scheduling), and every proc that
     * does NOT capture mutable state still distributes across lanes. So a
     * program mixing shared-state workers with independent workers uses all
     * cores and stays correct, with nothing to learn or opt into.
     *
     * BENDER_PROC_SHARE_TRACE=1 reports the decision for each spawn, since the
     * placement is otherwise invisible. */
    if (bender_proc_find_mutable_capture(func) >= 0) {
        if (BENDER_PROC_SHARE_TRACE_ON()) {
            fprintf(stderr, "[proc-spawn] shared capture -> local placement "
                            "(a lane would marshal the closure and detach it)\n");
        }
        return cfun_proc_spawn_impl(func, cap, 0);
    }
    /* OTP placement: a process spawning from a scheduler/lane keeps the
     * child on that lane. No closure marshal, no control-channel round
     * trip. Cross-lane distribution remains an explicit policy/API. */
    if (bender_vm.is_lane_vm && bender_vm.lane_id > 0) {
        return cfun_proc_spawn_impl(func, cap, 0);
    }
    int32_t preferred = bender_proc_find_pid_lane(func);
    int32_t lane = (preferred > 0 && preferred <= bender_lane_count)
        ? (preferred - 1)
        : (bender_lane_rr % bender_lane_count);
    if (preferred <= 0) bender_lane_rr++;
    BenderChannel *ctl = bender_lane_ctls[lane];
    bender_atomic_inc(&bender_lane_routed[lane]);
    /* P1: the pid comes from the TARGET lane's shard, so its origin is the
     * lane it runs on; the lane builds the proc under exactly this pid. */
    uint64_t rpid = bender_pid_alloc(lane + 1, lane + 1);
    double serial = bender_pid_serial(rpid);
    /* Bulk fan-out flow control.
     *
     * Each cross-lane spawn posts an event to the target lane's self-pipe,
     * which holds only ~341 events (16 KiB / 48 bytes). A tight spawn loop
     * that never enters the event loop fills it and the poster aborts with
     * "failed to write event to self-pipe" -- measured at 30000 procs across 4
     * lanes. The poster cannot block waiting for the pipe (that inverts the
     * channel lock, observed as a live deadlock), so the CALLER drains: every
     * 4 routed spawns we sample ready I/O and deliver whatever has queued.
     * One non-blocking poll per 4 spawns is noise next to the marshal cost.
     *
     * This raises the measured ceiling rather than removing it: the pipe holds
     * ~341 events and macOS offers no way to enlarge it (no F_SETPIPE_SZ), so at
     * some process count the post rate still outruns the drain. Measured on a
     * 4-lane burst returning results: 50000 and 80000 complete, 100000 aborts;
     * with 2 lanes even 80000 aborts. Making this unbounded needs real
     * backpressure in the lane dispatcher, not a bigger drain frequency. */
    {
        static BENDER_THREAD_LOCAL uint32_t spawn_tick = 0;
        /* Poll and force-flush every 16 routed calls with batching enabled,
         * every 4 otherwise (including :steal). This counts CALLS, not actual
         * control messages. The forced flush also caps effective batches at
         * 16 even when the configured limit is 32 or 64; lane switches and
         * other flush triggers can shorten them further. Changing limit 1 to
         * 2 therefore changes both batching and poll cadence. Keep the shorter
         * :steal cadence: suite-lane-steal.ben checks that bypass path. */
        uint32_t tick_mask = (bender_spawn_batch_limit() > 1 &&
                              2 != bender_lane_policy) ? 15u : 3u;
        if (0 == (++spawn_tick & tick_mask)) {
            bender_spawn_batch_push();
            /* P2 wake: lane wakeups are now in-memory queue posts with no
             * capacity limit, so this drain no longer guards the pipe. It is
             * kept on purpose: it also paces a spawn burst, and without it
             * the spawner outruns the lanes' first DEFINE acks under load
             * (suite-lane-code-cache "DEFINE only until the lane
             * acknowledges" failed 3/40 under 8x parallel load, 0/40 with
             * it). Removing it is a separate, measured change. */
            bender_loop1_poll_now();
        }
    }
    /* M3: a marshal panic below (a closure capturing a local proc, say)
     * must not leak the reservation. */
    Bender routed_result = bender_wrap_nil();
    {
        BenderTryState rts;
        BenderSignal rsig = bender_try(&rts);
        if (!rsig) {
            routed_result = bender_proc_spawn_routed_send(func, cap, lane, ctl, rpid, serial);
            bender_restore(&rts);
        } else {
            bender_restore(&rts);
            bender_pid_free(rpid, BENDER_PID_EXIT_UNKNOWN);
            bender_panicv(rts.payload);
        }
    }
    return routed_result;
}

/* Worker-local: spawn-serial -> local proc abstract. */
/* Current proc->fiber->proc nesting depth during marking (see
 * bender_procat_mark and BENDER_PROC_MARK_CHAIN_DEPTH). */
BENDER_THREAD_LOCAL int bender_proc_mark_depth = 0;

static BENDER_THREAD_LOCAL BenderTable *bender_lane_local;

/* The lane this VM routes as, and the shard its own spawns use: a worker
 * lane's id; 0 for the main VM; BENDER_PID_AUX_LANE (65) for any other VM
 * (an ev/thread worker). Lane 65 has no ctl: such procs are reached on their
 * own VM, or through a pid tuple carrying their mailbox, never routed. */
static int32_t bender_self_lane(void) {
    if (bender_vm.is_lane_vm && bender_vm.lane_id > 0) return bender_vm.lane_id;
    if (bender_proc_aux_vm) return BENDER_PID_AUX_LANE;
    return 0;
}

/* Per-VM lane registry: serial -> local proc, for procs other VMs can
 * address (routed spawns at construction, any other proc once it hands out
 * a pid tuple). P1: entries leave at death (bender_proc_retire), so the
 * table holds live procs only; nothing ever scans it. */
/* :registered per lane-probe slot, as atomic +1/-1 deltas: slot 0 also
 * aggregates VMs that are not lanes (ev/thread workers), so it must show the
 * SUM of their registries rather than whichever VM wrote last. Worker slots
 * restart at lanes-start (their VMs are new); slot 0 keeps its running total
 * across pools, since the main VM's registry outlives them. */
BENDER_ATOMIC_U64_ALIGN static uint64_t bender_registered_by_slot[BENDER_LANE_PROBE_SLOTS];

static void bender_lane_registry_count(int64_t delta) {
    int32_t slot = bender_vm.lane_id;
    if (slot < 0 || slot >= BENDER_LANE_PROBE_SLOTS) slot = 0;
    (void)bender_atomic_u64_fetch_add(&bender_registered_by_slot[slot], (uint64_t)delta, RELAXED);
}

static void bender_lane_registry_put(BenderProcess *proc) {
    if (proc->registered || 0 == proc->pid || 0 != proc->lane) return;
    /* M2: a finished (retired) proc is never registered again: proc/pid or
     * proc/lane-register on it would otherwise re-root it forever, since
     * the death that removes entries has already happened. */
    if (proc->retired || (NULL != proc->fiber && !bender_fiber_can_resume(proc->fiber))) return;
    if (NULL == bender_lane_local) {
        bender_lane_local = bender_table(0);
        /* Allocated under the calling fiber's ctx: root it, or the fiber's
         * completion minor sweeps the registry out from under later
         * deliveries (observed as bender_hash on freed memory at 500k procs
         * across 4 lanes). */
        bender_gcroot(bender_wrap_table(bender_lane_local));
    }
    bender_table_put(bender_lane_local, bender_wrap_number(bender_pid_serial(proc->pid)),
                     bender_wrap_abstract(proc));
    proc->registered = 1;
    bender_lane_registry_count(1);
}

/* The live local proc registered under `pid`, or NULL. */
static BenderProcess *bender_lane_registry_get(uint64_t pid) {
    if (NULL == bender_lane_local || 0 == pid) return NULL;
    Bender hit = bender_table_get(bender_lane_local, bender_wrap_number(bender_pid_serial(pid)));
    if (!bender_checktype(hit, BENDER_ABSTRACT) ||
            bender_abstract_type(bender_unwrap_abstract(hit)) != &bender_proc_type) {
        return NULL;
    }
    BenderProcess *proc = (BenderProcess *) bender_unwrap_abstract(hit);
    return (proc->pid == pid) ? proc : NULL;
}

/* A VM is exiting with procs still alive on it (parked forever, or never
 * resumed): their pids die with it. Called from ev deinit for every fiber
 * still in active_tasks. */
void bender_proc_vm_exit_retire(BenderProcess *proc) {
    if (NULL == proc || 0 == proc->pid || 0 != proc->lane) return;
    bender_pid_free(proc->pid, BENDER_PID_EXIT_UNKNOWN);
}

void bender_proc_retire(BenderProcess *proc, int normal_exit) {
    if (NULL == proc || 0 == proc->pid) return;
    proc->retired = 1;
    if (proc->registered && NULL != bender_lane_local) {
        bender_table_remove(bender_lane_local, bender_wrap_number(bender_pid_serial(proc->pid)));
        proc->registered = 0;
        bender_lane_registry_count(-1);
    }
    bender_pid_free(proc->pid, normal_exit ? BENDER_PID_EXIT_NORMAL
                    : (proc->killed ? BENDER_PID_EXIT_KILLED : BENDER_PID_EXIT_ERROR));
}

BENDER_CORE_FN(cfun_proc_lane_exit,
              "(proc/lane-exit serial)",
              "Internal: how a dead proc of THIS lane ended, while its "
              "directory slot is not reused yet: :normal, :error or :killed "
              "(the error value itself is not kept), else nil. Lets the lane dispatcher answer a late [:proc-monitor] "
              "for a proc that already left the lane registry.") {
    bender_fixarity(argc, 1);
    if (!bender_checktype(argv[0], BENDER_NUMBER)) return bender_wrap_nil();
    int32_t self = bender_self_lane();
    uint64_t pid = bender_pid_from_serial(self, bender_unwrap_number(argv[0]));
    switch (bender_pid_exit_kind(pid)) {
        case BENDER_PID_EXIT_NORMAL: return bender_ckeywordv("normal");
        case BENDER_PID_EXIT_ERROR: return bender_ckeywordv("error");
        case BENDER_PID_EXIT_KILLED: return bender_ckeywordv("killed");
        default: return bender_wrap_nil();
    }
}

/* Portable pid tuple for a local proc: [:pid lane serial chan], lane and
 * serial as proc/lane and proc/serial report them. chan is the lane's ctl
 * when a pool runs, else the proc's own mailbox (the tasklet shape). Sends
 * through a tuple are routed by (lane, serial) through the directory, so
 * chan is only read by legacy consumers. */
static BenderChannel *bender_proc_ensure_mbox(BenderProcess *proc);
static Bender bender_proc_local_tuple(BenderProcess *proc, int want_ctl) {
    int32_t lane = BENDER_PID_ORIGIN(proc->pid);
    /* The lane ctl only when it really is this VM's lane (M1): an ev/thread
     * VM's proc (lane 65) carries its mailbox, never the main VM's ctl. */
    BenderChannel *chan = (want_ctl && lane == bender_self_lane() && BENDER_PID_AUX_LANE != lane)
        ? bender_pid_ctl_for(lane) : NULL;
    if (NULL == chan) chan = bender_proc_ensure_mbox(proc);
    bender_lane_registry_put(proc);
    Bender tup[4];
    tup[0] = bender_ckeywordv("pid");
    tup[1] = bender_wrap_integer(lane);
    tup[2] = bender_wrap_number(bender_pid_serial(proc->pid));
    tup[3] = bender_wrap_abstract(chan);
    return bender_wrap_tuple(bender_tuple_n(tup, 4));
}

static int32_t bender_os_cpu_count(void) {
#ifdef _SC_NPROCESSORS_ONLN
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    if (n > 0) return (int32_t) n;
#endif
    return 4;
}

/* Best-effort core pin for the calling thread. Opt-in via
 * :affinity true; silently a no-op on unsupported platforms. */
static void bender_lane_pin_core(int32_t core) {
    if (core < 0) return;
#if defined(BENDER_LINUX) || (defined(_GNU_SOURCE) && defined(__GLIBC__))
    {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET((int) core % (int) CPU_SETSIZE, &set);
        (void) pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
    }
#elif defined(BENDER_APPLE)
    {
        thread_affinity_policy_data_t policy;
        policy.affinity_tag = (integer_t) (core + 1);
        (void) thread_policy_set(mach_thread_self(),
                                 THREAD_AFFINITY_POLICY,
                                 (thread_policy_t) &policy, 1);
    }
#else
    (void) core;
#endif
}

BENDER_CORE_FN(cfun_proc_lane_pin,
              "(proc/lane-pin core)",
              "Best-effort pin the calling thread to `core`. Internal: "
              "called by lane workers at startup when :affinity is on. "
              "No-op on platforms without affinity support.") {
    bender_fixarity(argc, 1);
    int32_t core = bender_getinteger(argv, 0);
    bender_lane_pin_core(core);
    return bender_wrap_nil();
}

/* The resident lane dispatcher (a C function so it marshals across
 * the registry copy). Arg: [ctl lane-id]. Loops taking from the
 * lane's threaded control channel:
 *   [:spawn serial cap entry]  -> VM-local proc/spawn, register serial
 *   [:deliver serial payload]  -> proc/send into the local proc's mbox
 *   [:stop]                    -> return (thread exits)
 */
BENDER_CORE_FN(cfun_proc_self_pid,
              "(proc/self-pid)",
              "Deprecated: the calling process's pid tuple [:pid lane serial "
              "chan], with lane and serial exactly as proc/lane and "
              "proc/serial report them. Prefer (proc/self) and handles, "
              "which marshal to every lane. A tuple is routed by its lane "
              "and serial through the pid directory, so a send to a dead "
              "proc is dropped. chan is the lane's control channel while "
              "lanes run, else the proc's mailbox.") {
    bender_fixarity(argc, 0);
    (void) argv;
    BenderFiber *me = bender_vm.fiber;
    if (NULL == me || NULL == me->proc) {
        bender_panic("proc/self-pid outside a process");
    }
    BenderProcess *me_proc = me->proc;
    if (BENDER_TRACE_PID_ON()) {
        bender_eprintf("[pid] self-pid lane=%d serial=%.0f lane_local=%p\n",
                (int) BENDER_PID_ORIGIN(me_proc->pid), bender_pid_serial(me_proc->pid),
                (void *) bender_lane_local);
    }
    return bender_proc_local_tuple(me_proc, 1);
}

BENDER_CORE_FN(cfun_proc_spawn_local,
              "(proc/spawn-local entry &opt cap)",
              "Spawn on the CALLING VM even when lanes are active "
              "(proc/spawn routes across lanes once started). Same "
              "semantics as proc/spawn otherwise.") {
    bender_arity(argc, 1, 2);
    BenderFunction *func = bender_getfunction(argv, 0);
    int32_t cap = bender_optnat(argv, argc, 1, 64);
    return cfun_proc_spawn_impl(func, cap, 0);
}

static BenderProcess *bender_getproc(const Bender *argv, int32_t n);

BENDER_CORE_FN(cfun_proc_lane_register,
              "(proc/lane-register serial p)",
              "Internal, kept for compatibility: register local proc `p` in "
              "this VM's lane registry so other VMs can address it. `serial` "
              "is ignored (the registry keys procs by their own pid).") {
    bender_fixarity(argc, 2);
    BenderProcess *proc = bender_getproc(argv, 1);
    bender_lane_registry_put(proc);
    return bender_wrap_nil();
}

/* Resolve a serial addressed to THIS VM's lane to its live local proc. */
static BenderProcess *bender_lane_lookup_serial(Bender serial) {
    if (!bender_checktype(serial, BENDER_NUMBER)) return NULL;
    int32_t self = bender_self_lane();
    uint64_t pid = bender_pid_from_serial(self, bender_unwrap_number(serial));
    return bender_lane_registry_get(pid);
}

BENDER_CORE_FN(cfun_proc_lane_lookup,
              "(proc/lane-lookup serial)",
              "Internal: the live local proc registered under `serial` on "
              "this VM's lane, or nil. Used by the lane dispatcher for "
              "[:proc-fwd]/[:kill]/[:proc-monitor] ops.") {
    bender_fixarity(argc, 1);
    BenderProcess *proc = bender_lane_lookup_serial(argv[0]);
    if (BENDER_TRACE_PID_ON())
        bender_eprintf("[lookup] table=%p serial=%v found=%p\n",
                (void *) bender_lane_local, argv[0], (void *) proc);
    return (NULL == proc) ? bender_wrap_nil() : bender_wrap_abstract(proc);
}

static Bender bender_lane_unmarshal_entry_value(Bender buf);

BENDER_CORE_FN(cfun_proc_lane_spawn,
              "(proc/lane-spawn serial cap entry &opt origin)",
              "Internal: the lane dispatcher builds a routed spawn here, "
              "under the pid the spawner reserved in this lane's shard "
              "(named by `origin` and `serial`), and registers it so any VM "
              "can address it. `entry` is the closure, or the buffer a "
              "batched spawn marshalled it into. Returns the local proc, or "
              "nil when the spawn cannot be built: then the reservation is "
              "freed and the failure reported on stderr, and the dispatcher "
              "carries on (P1 review L6). Errors are caught in C, never with "
              "a Bender try: a nested fiber would own the new proc's memory "
              "and free it when it finishes.") {
    bender_arity(argc, 3, 4);
    /* L5: the spawner sends the reserved pid's origin; default to this lane
     * for an old-shape message. */
    int32_t origin = (argc > 3 && bender_checktype(argv[3], BENDER_NUMBER))
        ? (int32_t) bender_unwrap_number(argv[3]) : bender_vm.lane_id;
    uint64_t pid = bender_checktype(argv[0], BENDER_NUMBER)
        ? bender_pid_from_serial(origin, bender_unwrap_number(argv[0])) : 0;
    /* A reserved pid that is no longer live (its pool was stopped) is not
     * reused: the proc gets a fresh one and no old handle can reach it. */
    if (0 != pid && bender_pid_lane(pid) != bender_vm.lane_id) pid = 0;
    int32_t cap = bender_checktype(argv[1], BENDER_NUMBER)
        ? (int32_t) bender_unwrap_number(argv[1]) : 64;
    Bender entry = argv[2];
    Bender result = bender_wrap_nil();
    BenderTryState ts;
    BenderSignal sig = bender_try(&ts);
    if (!sig) {
        if (bender_checktype(entry, BENDER_BUFFER)) entry = bender_lane_unmarshal_entry_value(entry);
        if (!bender_checktype(entry, BENDER_FUNCTION)) {
            bender_panicf("entry must be a function, got %v", entry);
        }
        result = cfun_proc_spawn_impl_pid(bender_unwrap_function(entry), cap, 0, pid);
        bender_lane_registry_put((BenderProcess *) bender_unwrap_abstract(result));
        bender_restore(&ts);
    } else {
        bender_restore(&ts);
        /* spawn_impl frees the pid itself when construction fails; anything
         * earlier (unmarshal, a bad entry) leaves the reservation to free. */
        if (0 != pid && bender_pid_lane(pid) == bender_vm.lane_id) {
            bender_pid_free(pid, BENDER_PID_EXIT_UNKNOWN);
        }
        bender_eprintf("lane %d: routed spawn failed: %v\n", (int) bender_vm.lane_id, ts.payload);
        result = bender_wrap_nil();
    }
    return result;
}

BENDER_CORE_FN(cfun_proc_debug_pid_force_gen,
              "(proc/debug-pid-force-gen gen)",
              "Debug hook: the next proc spawned on this VM gets pid "
              "generation `gen` (1 .. 2^29-1). Lets tests reach the "
              "generation limit, where a slot is retired instead of reused.") {
    bender_fixarity(argc, 1);
    double g = bender_getnumber(argv, 0);
    if (!(g >= 1) || g > (double) BENDER_PID_GEN_LIMIT || g != floor(g)) {
        bender_panic("generation must be an integer in 1 .. 2^29-1");
    }
    bender_pid_debug_force_gen(bender_self_lane(), (uint32_t) g);
    return bender_wrap_nil();
}

BENDER_CORE_FN(cfun_proc_self_lane,
              "(proc/self-lane)",
              "The lane this VM routes as: 0 for the main VM (the lane pool's "
              "owner), 1..N on a worker lane, 65 on a VM that is neither "
              "(an ev/thread worker). A pid tuple names a proc on THIS VM "
              "exactly when its lane equals this.") {
    bender_fixarity(argc, 0);
    (void) argv;
    return bender_wrap_integer(bender_self_lane());
}

BENDER_CORE_FN(cfun_proc_lane_locals,
              "(proc/lane-locals)",
              "Internal: an array of every proc still alive on THIS VM "
              "(registered or not), taken from the scheduler's live tasks. "
              "The lane dispatcher wakes them all at :stop: a child spawned "
              "by a proc on the lane is never registered, and left parked it "
              "would keep the lane alive forever.") {
    bender_fixarity(argc, 0);
    (void) argv;
    BenderArray *out = bender_array(0);
    for (int32_t i = 0; i < bender_vm.active_tasks.capacity; i++) {
        Bender k = bender_vm.active_tasks.data[i].key;
        if (!bender_checktype(k, BENDER_FIBER)) continue;
        BenderFiber *f = bender_unwrap_fiber(k);
        if (NULL != f->proc && 0 == f->proc->lane && bender_fiber_can_resume(f)) {
            bender_array_push(out, bender_wrap_abstract(f->proc));
        }
    }
    return bender_wrap_array(out);
}

BENDER_CORE_FN(cfun_proc_spawn_commit,
              "(proc/spawn-commit guard)",
              "Internal: the boot proc/spawn wrapper's parked control-channel "
              "write went through; keep the reserved pid. An uncommitted "
              "guard frees it when collected (a canceled write).") {
    bender_fixarity(argc, 1);
    BenderSpawnGuard *g = (BenderSpawnGuard *) bender_getabstract(argv, 0, &bender_spawn_guard_type);
    g->committed = 1;
    return bender_wrap_nil();
}

BENDER_CORE_FN(cfun_proc_lane_registered,
              "(proc/lane-registered)",
              "Internal: an array of the live procs in this VM's lane "
              "registry (the lane dispatcher wakes them at :stop).") {
    bender_fixarity(argc, 0);
    (void) argv;
    BenderArray *out = bender_array(NULL == bender_lane_local ? 0 : bender_lane_local->count);
    if (NULL != bender_lane_local) {
        for (int32_t i = 0; i < bender_lane_local->capacity; i++) {
            BenderKV *kv = bender_lane_local->data + i;
            if (!bender_checktype(kv->key, BENDER_NIL)) bender_array_push(out, kv->value);
        }
    }
    return bender_wrap_array(out);
}

BENDER_CORE_FN(cfun_proc_lanes,
              "(proc/lanes)",
              "Return the number of active proc lanes (worker VMs), or 0 "
              "when running single-VM (the default). Lane 0 is the main "
              "VM; workers are 1..N.") {
    bender_fixarity(argc, 0);
    (void) argv;
    return bender_wrap_number(bender_lane_count);
}

BENDER_CORE_FN(cfun_proc_lanes_start,
              "(proc/lanes-start &opt count-or-opts)",
              "Start the multi-core proc runtime: `count-or-opts` is a "
              "worker count, or a table {:count n :affinity bool}. With "
              "no argument: N = cpu-count - 1 (min 1), round-robin "
              "placement, no affinity (OS scheduling is usually right). "
              "After this, proc/spawn distributes new processes "
              "round-robin across the main VM and N worker VMs; "
              "proc/send/recv work unchanged across lanes. Returns the "
              "worker count.") {
    bender_sandbox_assert(BENDER_SANDBOX_THREADS);
    bender_arity(argc, 0, 1);
    if (bender_lane_count > 0) {
        bender_panic("proc lanes already running");
    }
    int32_t count = -1;
    int affinity = 0;
    if (argc >= 1 && !bender_checktype(argv[0], BENDER_NIL)) {
        if (bender_checktype(argv[0], BENDER_NUMBER)) {
            count = bender_getinteger(argv, 0);
        } else if (bender_checktype(argv[0], BENDER_TABLE) ||
                   bender_checktype(argv[0], BENDER_STRUCT)) {
            Bender t = argv[0];
            Bender c = bender_get(t, bender_ckeywordv("count"));
            Bender a = bender_get(t, bender_ckeywordv("affinity"));
            if (bender_checktype(c, BENDER_NUMBER)) count = bender_unwrap_number(c);
            else if (!bender_checktype(c, BENDER_NIL))
                bender_panic(":count must be an integer");
            affinity = bender_truthy(a);
        } else {
            bender_panic("expected a worker count or an options table");
        }
    }
    if (count < 0) {
        count = bender_os_cpu_count() - 1;
        if (count < 1) count = 1;
    }
    if (count > 64) count = 64;
    return bender_wrap_number(bender_lanes_start_impl(count, affinity));
}

/* The actual lane startup, shared by proc/lanes-start and the lazy autostart.
 * `count`/`affinity` are already resolved by the caller. */
/* M5: the lane-id -> ctl table and the directory's worker shards are process
 * global, so only one VM may own a running pool at a time. Taken (CAS) when
 * a pool starts, released when it stops. */
static volatile BenderAtomicInt bender_pool_owner_taken = 0;

static int32_t bender_lanes_start_impl(int32_t count, int affinity) {
    /* Resolve the boot-level dispatcher via the root dyn table
     * (boot.ben stores it: (setdyn :proc-lane-worker ...)). The
     * worker is a Bender function — the thread body accepts a
     * function or fiber as its main. */
    BenderFunction *worker = NULL;
    {
        Bender w = bender_wrap_nil();
        /* boot.ben setdyn'd it on the root (boot) fiber's env. */
        if (NULL != bender_vm.root_fiber && NULL != bender_vm.root_fiber->env) {
            w = bender_table_get(bender_vm.root_fiber->env,
                    bender_ckeywordv("proc-lane-worker"));
        }
        if (bender_checktype(w, BENDER_NIL) && NULL != bender_vm.top_dyns) {
            w = bender_table_get(bender_vm.top_dyns,
                    bender_ckeywordv("proc-lane-worker"));
        }
        if (!bender_checktype(w, BENDER_FUNCTION))
            bender_panic("proc/lane-worker not registered (boot mismatch)");
        worker = (BenderFunction *) bender_unwrap_function(w);
    }
    if (!bender_atomic_int_cas_acq_rel(&bender_pool_owner_taken, 0, 1)) {
        bender_panic("a lane pool is already running in another VM of this "
                     "process; stop it there (proc/lanes-stop) before starting "
                     "another");
    }
    bender_lane_ctls = bender_calloc(1, sizeof(BenderChannel *) * count);
    if (NULL == bender_lane_ctls) BENDER_OUT_OF_MEMORY;
    bender_lane_launches = bender_calloc(1, sizeof(BenderLaneLaunch *) * count);
    if (NULL == bender_lane_launches) {
        bender_free(bender_lane_ctls);
        bender_lane_ctls = NULL;
        BENDER_OUT_OF_MEMORY;
    }
    /* Code cache: new pool generation; one cache per WORKER ctl. Lane 0's
     * ctl gets none -- the main VM is both its producer and its consumer and
     * routed spawns never target it -- nor does the :steal overflow queue. */
    bender_cc_pool_start(count);
    /* P0 per-lane probes restart with the pool (worker slots are written by
     * their own threads once they run; none run yet). */
    memset(bender_lane_probes, 0, sizeof(bender_lane_probes));
    bender_p2_wake_counters_reset();
    memset((void *) bender_lane_routed, 0, sizeof(bender_lane_routed));
    for (int32_t i = 1; i < BENDER_LANE_PROBE_SLOTS; i++) {
        bender_atomic_u64_store(&bender_registered_by_slot[i], 0, RELAXED);
    }
    for (int32_t i = 0; i < count; i++) {
        /* Threaded control channel: marshals every boundary. */
        BenderChannel *ctl = bender_channel_make_threaded_c(4096);
        bender_gcroot(bender_wrap_abstract(ctl));
        bender_lane_ctls[i] = ctl;
        /* P1: any VM routes to lane i+1 by lane id through this table. */
        bender_pid_publish_ctl(i + 1, ctl);
        bender_cc_attach(i, ctl);
        if (affinity) {
            /* Pin to core i (cores 0..N-1); main VM keeps the last
             * core unpinned for its own loop when count < cpu-count. */
            Bender args[2];
            args[0] = bender_wrap_number(i);
            bender_lane_pin_core(i); /* main-side pin of the WORKER is
            wrong from here: workers pin themselves at startup when
            told (handled in the launch tuple below). */
            (void) args;
        }
        {
            Bender tup[3];
            tup[0] = bender_wrap_abstract(ctl);
            tup[1] = bender_wrap_number(i + 1);
            tup[2] = bender_wrap_boolean(affinity);
            Bender launch = bender_wrap_tuple(bender_tuple_n(tup, 3));
            /* RAW-allocate the launch buffer: bender_buffer(256) would
             * gcalloc the struct into THIS VM's slab, and the worker
             * frees it with ITS slab directory absent — a raw free of
             * a slab-interior pointer (the teardown abort). Both the
             * struct and its data must be plain malloc here. */
            BenderBuffer *buf = bender_malloc(sizeof(BenderBuffer));
            if (NULL == buf) BENDER_OUT_OF_MEMORY;
            bender_buffer_init(buf, 256);
            /* Mirror ev/thread's buffer EXACTLY: the abstract
             * registry table, then the RAW cfunction-registry copy,
             * then the worker function, then the launch value. */
            bender_marshal(buf, bender_wrap_table(bender_vm.abstract_registry),
                          NULL, BENDER_MARSHAL_UNSAFE);
            uint32_t count = (uint32_t) bender_vm.registry_count;
            bender_buffer_push_bytes(buf, (uint8_t *) &count, sizeof(count));
            bender_buffer_push_bytes(buf,
                    (uint8_t *) bender_vm.registry,
                    (int32_t) (bender_vm.registry_count * sizeof(BenderCFunRegistry)));
            bender_marshal(buf, bender_wrap_function(worker), NULL,
                          BENDER_MARSHAL_UNSAFE);
            bender_marshal(buf, launch, NULL, BENDER_MARSHAL_UNSAFE);
            BenderEVGenericMessage args;
            memset(&args, 0, sizeof(args));
            args.tag = 0x1; /* :n — return immediately */
            args.argi = (uint32_t) bender_vm.sandbox_flags;
            args.argp = buf;
            args.fiber = NULL;
            /* Milestone 2a: joinable launch. The buffer ownership and
             * teardown inside bender_go_thread_subr are unchanged; we
             * only wrap the thread so lanes-stop can join it. */
            BenderLaneLaunch *L = bender_calloc(1, sizeof(BenderLaneLaunch));
            if (NULL == L) BENDER_OUT_OF_MEMORY;
            L->buf = buf;
            L->sandbox_flags = (uint32_t) bender_vm.sandbox_flags;
            L->lane_id = i + 1;
            L->ctl = ctl;
            L->owner = &bender_vm;
#ifdef _MSC_VER
            InitializeSRWLock(&L->lock);
#else
            pthread_mutex_init(&L->lock, NULL);
            pthread_cond_init(&L->cond, NULL);
#endif
            BENDER_CALLPROF_NOTE(CALLPROF_LANE_START);
            bender_lane_launches[i] = L;
#ifdef _MSC_VER
            L->thread = BENDER_CALLPROF_CREATE(CALLPROF_LANE_START,
                    CreateThread(NULL, 0, bender_lane_thread_body, L, 0, NULL), NULL);
            int launch_failed = NULL == L->thread;
#else
            int launch_failed = BENDER_CALLPROF_CREATE(CALLPROF_LANE_START,
                    pthread_create(&L->thread, NULL, bender_lane_thread_body, L), 1);
#endif
            if (launch_failed) {
                bender_lane_launches[i] = NULL;
                bender_lane_launch_free(L);
                /* Leave no live producer behind a failed start. */
                bender_cc_pool_stop();
                bender_atomic_store_release(&bender_pool_owner_taken, 0);
                bender_panic("failed to spawn worker lane thread");
            }
            /* Same contract as bender_ev_threaded_call: hold the loop
             * open while the worker lives. Dropped at join (or kept
             * for detached stragglers, preserving today's semantics). */
            bender_ev_inc_refcount();
        }
    }
    /* Milestone 2c: the global overflow queue for the :steal policy.
     * Main-homed and rooted like lane0_ctl; abandoned at stop. */
    bender_lane_overflow = bender_channel_make_threaded_c(4096);
    bender_gcroot(bender_wrap_abstract(bender_lane_overflow));
    bender_lane_overflow_pushed = 0;
    bender_lane_overflow_pulled = 0;
    bender_lane_spawn_parked = 0;
    /* Milestone 2c: hand each dispatcher its overflow queue via the
     * control channel (marshaling it inside the launch tuple crashes
     * the registry-dedup hash; a ctl message crosses the same way pid
     * tuples always have). */
    for (int32_t i = 0; i < count; i++) {
        BenderChannel *ctl = bender_lane_ctls[i];
        if (NULL == ctl) continue;
        Bender tup[2];
        tup[0] = bender_ckeywordv("overflow");
        tup[1] = bender_wrap_abstract(bender_lane_overflow);
        (void) bender_channel_push(ctl, bender_wrap_tuple(bender_tuple_n(tup, 2)), 0);
    }
    /* Lane 0: the main VM's inbound control channel, serviced by the
     * same dispatcher running as a task on the main loop. Symmetry:
     * every proc everywhere has a routable pid. */
    bender_lane0_ctl = bender_channel_make_threaded_c(4096);
    bender_gcroot(bender_wrap_abstract(bender_lane0_ctl));
    bender_pid_publish_ctl(0, bender_lane0_ctl);
    {
        Bender tup[3];
        tup[0] = bender_wrap_abstract(bender_lane0_ctl);
        tup[1] = bender_wrap_number(0);
        tup[2] = bender_wrap_boolean(0);
        Bender args[1];
        args[0] = bender_wrap_tuple(bender_tuple_n(tup, 3));
        BenderFiber *disp = bender_fiber(worker, 64, 1, args);
        bender_schedule(disp, bender_wrap_nil());
    }
    bender_lane_count = count;
    return count;
}

BENDER_CORE_FN(cfun_proc_lanes_policy,
              "(proc/lanes-policy &opt policy)",
              "Get or set the spawn placement policy: :round-robin "
              "(default -- predictable, optimal for uniform fan-out) or "
              ":least-loaded (reserved; currently behaves as "
              "round-robin). :steal is refused with an error until "
              "work stealing lands with the pid directory (see "
              "docs/internals/gmp-scheduler-design.md, P1 and P4). "
              "Returns the effective policy keyword.") {
    bender_arity(argc, 0, 1);
    if (argc == 1) {
        Bender kw = argv[0];
        if (!bender_checktype(kw, BENDER_KEYWORD))
            bender_panic("policy must be a keyword");
        const uint8_t *kn = bender_unwrap_keyword(kw);
        int32_t klen = bender_length(kw);
        if (5 == klen && 0 == memcmp(kn, "steal", 5)) {
            /* P0.6: refused until handles survive a steal. A stolen proc's
             * handle names its spawn-time lane and the thief registers the
             * serial only locally, so sends through the handle are dropped
             * (gmp-scheduler-design.md section 6.1 item 3). Fixing that needs
             * location-independent pids (P1), on which P4 builds stealing.
             * The overflow path below stays unreachable until then. */
            bender_panic("work stealing requires the pid directory, see "
                         "gmp-scheduler-design.md P4");
        } else if (11 == klen && 0 == memcmp(kn, "round-robin", 11)) {
            bender_lane_policy = 0;
        } else if (12 == klen && 0 == memcmp(kn, "least-loaded", 12)) {
            bender_lane_policy = 1;
        } else {
            bender_panic("policy must be :round-robin, :least-loaded, or :steal");
        }
    }
    switch (bender_lane_policy) {
        default:
        case 0: return bender_ckeywordv("round-robin");
        case 1: return bender_ckeywordv("least-loaded");
        case 2: return bender_ckeywordv("steal");
    }
}

BENDER_CORE_FN(cfun_proc_make_handle,
              "(proc/make-handle lane serial ctl)",
              "Internal: build the uniform remote handle a routed spawn returns. "
              "The parked-write path needs it after the control-channel write "
              "succeeds, which is a boot-level await, so the construction is "
              "exposed rather than threaded through the plan tuple.") {
    bender_fixarity(argc, 3);
    int32_t lane = (int32_t) bender_getinteger(argv, 0);
    uint64_t pid = bender_pid_from_serial(lane, bender_getnumber(argv, 1));
    if (lane <= 0 || 0 == pid) bender_panic("proc/make-handle needs a worker lane and a serial");
    return bender_proc_make_handle(lane, pid);
}

BENDER_CORE_FN(cfun_proc_lane_of,
              "(proc/lane p)",
              "Opt-in lane inspection: the worker lane a process handle names, "
              "or 0 for a process that lives in this VM.") {
    bender_fixarity(argc, 1);
    if (bender_checktype(argv[0], BENDER_ABSTRACT) &&
            bender_abstract_type(bender_unwrap_abstract(argv[0])) == &bender_proc_type) {
        /* A local object answers 0 ("this VM"): callers use that to choose
         * the object-only path (monitor, sup). Its pid tuple and printed
         * form carry the real lane, so they can route from anywhere. */
        return bender_wrap_integer((int64_t)
                ((BenderProcess *) bender_unwrap_abstract(argv[0]))->lane);
    }
    if (bender_proc_is_pid_tuple(argv[0])) {
        return bender_unwrap_tuple(argv[0])[1];
    }
    return bender_wrap_integer(0);
}

BENDER_CORE_FN(cfun_proc_lane_ctl,
              "(proc/lane-ctl p)",
              "Internal: the control channel of the lane a handle names, or nil "
              "for a local process. Used by the boot-level liveness query.") {
    bender_fixarity(argc, 1);
    if (bender_checktype(argv[0], BENDER_ABSTRACT) &&
            bender_abstract_type(bender_unwrap_abstract(argv[0])) == &bender_proc_type) {
        BenderProcess *hp = (BenderProcess *) bender_unwrap_abstract(argv[0]);
        BenderChannel *c = (0 != hp->lane) ? bender_pid_ctl_for(hp->lane) : NULL;
        if (NULL != c) return bender_wrap_abstract(c);
    }
    if (bender_proc_is_pid_tuple(argv[0])) {
        return bender_unwrap_tuple(argv[0])[3];
    }
    return bender_wrap_nil();
}

/* One lane's probe slot as a struct (see BenderLaneProbe in gc.h). Times are
 * reported in milliseconds. A snapshot: worker slots are written by their own
 * threads without synchronization, so counters may be a step behind. */
static Bender bender_lane_probe_value(int32_t lane) {
    const BenderLaneProbe *pr = &bender_lane_probes[lane];
    BenderChannel *inbox = (0 == lane) ? bender_lane0_ctl
        : ((NULL != bender_lane_ctls && lane <= bender_lane_count) ? bender_lane_ctls[lane - 1] : NULL);
    BenderKV *kv = bender_struct_begin(51);
    bender_struct_put(kv, bender_ckeywordv("gc-roots"), bender_wrap_number(pr->gc_roots));
    bender_struct_put(kv, bender_ckeywordv("quantum-refills"), bender_wrap_number(pr->quantum_refills));
    /* AI-authored automatic quantum counters (quantum_auto.c). */
    bender_struct_put(kv, bender_ckeywordv("quantum-dormant"), bender_wrap_number(pr->quantum_dormant));
    bender_struct_put(kv, bender_ckeywordv("quantum-arms"), bender_wrap_number(pr->quantum_arms));
    bender_struct_put(kv, bender_ckeywordv("quantum-expiries"), bender_wrap_number(pr->quantum_expiries));
    bender_struct_put(kv, bender_ckeywordv("handoff-capped"), bender_wrap_number(pr->handoff_capped));
    bender_struct_put(kv, bender_ckeywordv("handoffs"), bender_wrap_number(pr->handoffs));
    bender_struct_put(kv, bender_ckeywordv("handoff-demotes"), bender_wrap_number(pr->handoff_demotes));
    bender_struct_put(kv, bender_ckeywordv("handoff-inherits"), bender_wrap_number(pr->handoff_inherits));
    bender_struct_put(kv, bender_ckeywordv("recv-ready-yields"), bender_wrap_number(pr->recv_ready_yields));
    bender_struct_put(kv, bender_ckeywordv("recv-fast"), bender_wrap_number(pr->recv_fast));
    bender_struct_put(kv, bender_ckeywordv("mbox-locked-sends"), bender_wrap_number(pr->mb_locked));
    bender_struct_put(kv, bender_ckeywordv("mbox-marshals"), bender_wrap_number(pr->mb_marshal));
    bender_struct_put(kv, bender_ckeywordv("mbox-shared"), bender_wrap_number(pr->mb_shared));
    bender_struct_put(kv, bender_ckeywordv("pipe-writes"), bender_wrap_number((double)
            bender_atomic_u64_load(&bender_p2_pipe_writes[lane], RELAXED)));
    bender_struct_put(kv, bender_ckeywordv("wake-signals"), bender_wrap_number((double)
            bender_atomic_u64_load(&bender_p2_wake_signals[lane], RELAXED)));
    bender_struct_put(kv, bender_ckeywordv("event-posts"), bender_wrap_number((double)
            bender_atomic_u64_load(&bender_p2_event_posts[lane], RELAXED)));
    bender_struct_put(kv, bender_ckeywordv("live-procs"),
            bender_wrap_number(pr->procs_spawned - pr->procs_done));
    bender_struct_put(kv, bender_ckeywordv("procs-spawned"), bender_wrap_number(pr->procs_spawned));
    bender_struct_put(kv, bender_ckeywordv("procs-done"), bender_wrap_number(pr->procs_done));
    bender_struct_put(kv, bender_ckeywordv("tasks-run"), bender_wrap_number(pr->tasks_run));
    bender_struct_put(kv, bender_ckeywordv("runq"), bender_wrap_number(pr->runq_now));
    bender_struct_put(kv, bender_ckeywordv("runq-max"), bender_wrap_number(pr->runq_max));
    bender_struct_put(kv, bender_ckeywordv("polls"), bender_wrap_number(pr->polls));
    bender_struct_put(kv, bender_ckeywordv("wakes"), bender_wrap_number(pr->wakes));
    bender_struct_put(kv, bender_ckeywordv("fair-ticks"), bender_wrap_number(pr->fair_ticks));
    bender_struct_put(kv, bender_ckeywordv("registered"), bender_wrap_number((double)
            bender_shift_signed64(bender_atomic_u64_load(&bender_registered_by_slot[lane], RELAXED))));
    bender_struct_put(kv, bender_ckeywordv("scoped-minors"), bender_wrap_number(pr->sm_proc));
    bender_struct_put(kv, bender_ckeywordv("scoped-minor-ms"), bender_wrap_number(pr->sm_proc_ns / 1e6));
    bender_struct_put(kv, bender_ckeywordv("scoped-minors-other"), bender_wrap_number(pr->sm_other));
    bender_struct_put(kv, bender_ckeywordv("scoped-minor-ms-other"), bender_wrap_number(pr->sm_other_ns / 1e6));
    bender_struct_put(kv, bender_ckeywordv("scoped-minor-max-ms"), bender_wrap_number(pr->sm_max_ns / 1e6));
    bender_struct_put(kv, bender_ckeywordv("proc-collects"), bender_wrap_number(pr->pc));
    bender_struct_put(kv, bender_ckeywordv("proc-collect-ms"), bender_wrap_number(pr->pc_ns / 1e6));
    bender_struct_put(kv, bender_ckeywordv("global-minor-max-ms"), bender_wrap_number(pr->gminor_max_ns / 1e6));
    bender_struct_put(kv, bender_ckeywordv("major-max-ms"), bender_wrap_number(pr->major_max_ns / 1e6));
    bender_struct_put(kv, bender_ckeywordv("inbox"),
            bender_wrap_number(NULL == inbox ? 0.0 : (double) bender_channel_count_locked(inbox)));
    bender_struct_put(kv, bender_ckeywordv("routed-in"),
            bender_wrap_number(0 == lane ? 0.0 : (double) bender_atomic_load(&bender_lane_routed[lane - 1])));
    bender_struct_put(kv, bender_ckeywordv("lane"), bender_wrap_number((double) lane));
    bender_struct_put(kv, bender_ckeywordv("completion-minors"),
            bender_wrap_number(pr->cm_nothing + pr->cm_work + pr->cm_global + pr->cm_skipped));
    bender_struct_put(kv, bender_ckeywordv("cm-skipped"), bender_wrap_number(pr->cm_skipped));
    bender_struct_put(kv, bender_ckeywordv("cm-nothing"), bender_wrap_number(pr->cm_nothing));
    bender_struct_put(kv, bender_ckeywordv("cm-work"), bender_wrap_number(pr->cm_work));
    bender_struct_put(kv, bender_ckeywordv("cm-global"), bender_wrap_number(pr->cm_global));
    bender_struct_put(kv, bender_ckeywordv("cm-ms-nothing"), bender_wrap_number(pr->cm_ns_nothing / 1e6));
    bender_struct_put(kv, bender_ckeywordv("cm-ms-work"), bender_wrap_number(pr->cm_ns_work / 1e6));
    bender_struct_put(kv, bender_ckeywordv("cm-ms-global"), bender_wrap_number(pr->cm_ns_global / 1e6));
    bender_struct_put(kv, bender_ckeywordv("global-minors"), bender_wrap_number(pr->gminor));
    bender_struct_put(kv, bender_ckeywordv("global-minor-ms"), bender_wrap_number(pr->gminor_ns / 1e6));
    bender_struct_put(kv, bender_ckeywordv("majors"), bender_wrap_number(pr->major));
    bender_struct_put(kv, bender_ckeywordv("major-ms"), bender_wrap_number(pr->major_ns / 1e6));
    return bender_wrap_struct(bender_struct_end(kv));
}

BENDER_CORE_FN(cfun_proc_lanes_stats,
              "(proc/lanes-stats)",
              "Lane counters: a struct {:overflow-pushed n "
              ":overflow-pulled n :spawn-parked n :lanes [...]}. Pushes count "
              ":steal-policy spawns offloaded to the overflow queue; pulls "
              "count tasks lanes took from it; :spawn-parked counts routed "
              "spawns whose try-push found the target control channel full "
              "and that waited on it (the :proc-spawn-write path, which "
              "repacks the spawn message).\n\n"
              ":lanes is a tuple with one struct per lane (0 = this VM, then "
              "each worker), holding that lane's GC probe:\n\n"
              "* :completion-minors -- collections run at fiber completion, "
              "split by outcome: :cm-nothing (a proc with no reclaimable young "
              "blocks: list walks only), :cm-work (scoped mark + owner-"
              "filtered sweep) and :cm-global (degraded to a global minor), "
              "with total times :cm-ms-nothing :cm-ms-work :cm-ms-global; "
              ":cm-skipped counts deaths of procs that never attached to "
              "per-proc GC, which run none (BENDER_GC_LAZY_ATTACH)\n"
              "* :global-minors / :global-minor-ms and :majors / :major-ms -- "
              "global collections on that lane's VM (fallbacks included)\n"
              "* :live-procs (= :procs-spawned - :procs-done) -- procs created "
              "on that lane and not yet completed\n"
              "* :tasks-run -- fibers the lane's scheduler resumed; :runq and "
              ":runq-max -- run-queue depth left after the latest pop and the "
              "largest seen; :polls -- event polls; :wakes -- fibers made "
              "runnable; :fair-ticks -- fairness polls taken while tasks were "
              "still queued (checked every 61 tasks, at most one per ms; "
              "BENDER_SCHED_FAIRTICK=0 turns them off)\n"
              "* :scoped-minors / :scoped-minor-ms -- allocation-driven fiber "
              "minors of proc fibers; :scoped-minors-other / "
              ":scoped-minor-ms-other -- the same for non-proc fibers (lane "
              "dispatcher, root fiber, ev tasks); :scoped-minor-max-ms -- "
              "longest single one; :proc-collects / :proc-collect-ms -- "
              "strict per-process collects. A scoped minor that degrades to "
              "a global minor counts in both families\n"
              "* :global-minor-max-ms and :major-max-ms -- longest single "
              "global minor and major\n"
              "* :registered -- live procs in that lane's registry (routed "
              "spawns and procs that handed out a pid tuple); entries leave "
              "at death\n"
              "* :inbox -- items queued on the lane's control channel now "
              "(spawns and deliveries not yet taken by its dispatcher)\n"
              "* :routed-in -- routed spawns sent to that lane (from any VM); "
              "when the lane spawns nothing locally, :routed-in - "
              ":procs-spawned is its construction backlog\n"
              "* :pipe-writes -- events written into that lane's self-pipe "
              "(one write() each); :event-posts -- events queued on its "
              "in-memory event queue instead; :wake-signals -- wakeups "
              "(EVFILT_USER / eventfd) sent because the lane was asleep in "
              "its poller. A busy lane takes posts with no syscall. "
              "BENDER_P2_WAKE=0 sends every event through the pipe\n\n"
              "Top level, :pid-live is the number of live pids in the "
              "process-global pid directory (every proc on every VM).\n\n"
              "Lane 0 also aggregates VMs that are not lanes (ev/thread "
              "workers). "
              "Worker values are unsynchronized snapshots. All counters reset "
              "at lanes-start.") {
    bender_fixarity(argc, 0);
    (void) argv;
    int32_t nlanes = bender_lane_count + 1;
    if (nlanes > BENDER_LANE_PROBE_SLOTS) nlanes = BENDER_LANE_PROBE_SLOTS;
    Bender *lanes = bender_tuple_begin(nlanes);
    for (int32_t i = 0; i < nlanes; i++) lanes[i] = bender_lane_probe_value(i);
    Bender lanes_v = bender_wrap_tuple(bender_tuple_end(lanes));
    BenderKV *kv = bender_struct_begin(5);
    bender_struct_put(kv, bender_ckeywordv("lanes"), lanes_v);
    bender_struct_put(kv, bender_ckeywordv("pid-live"), bender_wrap_number(bender_pid_live_total()));
    bender_struct_put(kv, bender_ckeywordv("spawn-parked"),
            bender_wrap_number((double) bender_atomic_load(
                    &bender_lane_spawn_parked)));
    bender_struct_put(kv, bender_ckeywordv("overflow-pushed"),
            bender_wrap_number((double) bender_atomic_load(
                    &bender_lane_overflow_pushed)));
    bender_struct_put(kv, bender_ckeywordv("overflow-pulled"),
            bender_wrap_number((double) bender_atomic_load(
                    &bender_lane_overflow_pulled)));
    return bender_wrap_struct(bender_struct_end(kv));
}

BENDER_CORE_FN(cfun_proc_code_cache_stats,
              "(proc/code-cache-stats)",
              "Per-lane funcdef code cache counters for the pool this VM "
              "owns, as a struct:\n\n"
              "* :enabled -- false when BENDER_CODE_CACHE=0 (read once, at "
              "the first lanes-start; nil before any pool started)\n"
              "* :generation -- pool generation (bumps on every lanes-start)\n"
              "* :lanes -- worker ctls carrying a cache in the current pool\n"
              "* :cap -- distinct funcdefs cached per lane (no eviction)\n"
              "* :defines -- DEFINE records sent (full def + id); a def can "
              "be re-sent until its lane acknowledges it\n"
              "* :refs -- REF records sent (id only) instead of a full def\n"
              "* :fallbacks -- defs marshalled plainly because a lane's "
              "cache was full\n"
              "* :bytes-saved -- funcdef body bytes the REFs did not send\n"
              "* :registered -- defs installed (verified once) by worker "
              "lanes\n"
              "* :redefines -- repeated DEFINEs a lane parsed but did not "
              "re-verify or re-install\n"
              "* :cached -- distinct (lane, def) pairs holding an id\n"
              "* :per-lane -- tuple of those counts, one per worker lane "
              "(each at most :cap)\n"
              "* :rejected -- distinct (lane, def) pairs refused because "
              "mutable state (array, table, buffer, fiber, non-threaded "
              "abstract, a closure constant with envs) is reachable from "
              "their constants, or the graph exceeded the scan bound\n"
              "* :uncacheable -- emissions marshalled plainly for that "
              "reason\n\n"
              "Only immutable defs are cached: a lane shares one installed "
              "def among all procs spawned from it, so a def whose constants "
              "could change keeps the plain per-spawn snapshot instead. "
              "Producer counters (:defines :refs :fallbacks :bytes-saved "
              ":cached :rejected :uncacheable) count this VM's pushes; all "
              "counters reset at lanes-start. Only spawns and deliveries the "
              "pool owner pushes onto worker-lane control channels use the "
              "cache.") {
    bender_fixarity(argc, 0);
    (void) argv;
    /* Build the tuple before the struct: no allocation while kv is open. */
    Bender *per = bender_tuple_begin(bender_cc_nproducers);
    for (int32_t k = 0; k < bender_cc_nproducers; k++) {
        BenderCodeCache *cc = bender_cc_producers[k];
        per[k] = bender_wrap_number(NULL == cc ? 0.0 : (double) cc->pcount);
    }
    Bender per_lane = bender_wrap_tuple(bender_tuple_end(per));
    BenderKV *kv = bender_struct_begin(14);
    bender_struct_put(kv, bender_ckeywordv("per-lane"), per_lane);
    bender_struct_put(kv, bender_ckeywordv("cached"),
            bender_wrap_number(bender_cc_cached));
    bender_struct_put(kv, bender_ckeywordv("rejected"),
            bender_wrap_number(bender_cc_rejected));
    bender_struct_put(kv, bender_ckeywordv("uncacheable"),
            bender_wrap_number(bender_cc_uncacheable));
    bender_struct_put(kv, bender_ckeywordv("enabled"),
            bender_cc_enabled < 0 ? bender_wrap_nil()
                                  : bender_wrap_boolean(bender_cc_enabled));
    bender_struct_put(kv, bender_ckeywordv("generation"),
            bender_wrap_number((double) bender_cc_generation));
    bender_struct_put(kv, bender_ckeywordv("lanes"),
            bender_wrap_number((double) bender_cc_nproducers));
    bender_struct_put(kv, bender_ckeywordv("cap"),
            bender_wrap_number((double) BENDER_CODE_CACHE_CAP));
    bender_struct_put(kv, bender_ckeywordv("defines"),
            bender_wrap_number(bender_cc_defines));
    bender_struct_put(kv, bender_ckeywordv("refs"),
            bender_wrap_number(bender_cc_refs));
    bender_struct_put(kv, bender_ckeywordv("fallbacks"),
            bender_wrap_number(bender_cc_fallbacks));
    bender_struct_put(kv, bender_ckeywordv("bytes-saved"),
            bender_wrap_number(bender_cc_bytes_saved));
    bender_struct_put(kv, bender_ckeywordv("registered"),
            bender_wrap_number((double) bender_atomic_load(&bender_cc_registered)));
    bender_struct_put(kv, bender_ckeywordv("redefines"),
            bender_wrap_number((double) bender_atomic_load(&bender_cc_redefines)));
    return bender_wrap_struct(bender_struct_end(kv));
}

BENDER_CORE_FN(cfun_proc_lane_pull,
              "(proc/lane-pull queue)",
              "Internal: try-pop one task from the given overflow "
              "queue (non-blocking). Returns the [:spawn serial cap "
              "entry] message or nil when empty. The dispatcher pulls "
              "up to K of these before parking on its control "
              "channel. The queue travels to lanes as a ctl message; "
              "the C-side TLS global is only valid on the main VM.") {
    bender_fixarity(argc, 1);
    BenderChannel *queue = bender_getchannel(argv, 0);
    Bender item;
    /* bender_channel_pop returns 1 when an item was obtained, 0 when
     * the queue is empty (try semantics). */
    if (!bender_channel_pop(queue, &item, 0)) {
        return bender_wrap_nil();
    }
    bender_atomic_inc(&bender_lane_overflow_pulled);
    return item;
}

/* Stop the lanes and join workers. Shared by proc/lanes-stop and the natural
 * script-exit path: with lanes default-on, a script that ends without an
 * explicit stop would otherwise pin the process forever (every live worker
 * holds an event-loop reference, and live workers keep the loop alive by
 * design for stragglers). A program's last form is its program's end. */
void bender_proc_lanes_stop_all(void) {
    if (0 == bender_lane_count) return;
    /* P1: stop routing to this pool's lanes first: a send by pid from now
     * on finds no ctl and is dropped, as for any proc of a stopped lane. */
    for (int32_t i = 0; i <= bender_lane_count && i < BENDER_PID_SHARDS; i++) {
        bender_pid_retire_ctl(bender_pid_ctl_for(i));
        bender_atomic_ptr_store_release(&bender_pid_lane_ctl[i], NULL);
    }
    /* Main dispatcher (lane 0) exits; the main VM itself keeps running. */
    if (NULL != bender_lane0_ctl) {
        Bender tup[1];
        tup[0] = bender_ckeywordv("stop");
        Bender msg = bender_wrap_tuple(bender_tuple_n(tup, 1));
        (void) bender_channel_push(bender_lane0_ctl, msg, 0);
    }
    /* Workers: ask each dispatcher to exit (try-mode: never block the
     * stop on a busy control channel). */
    if (NULL != bender_lane_ctls) {
        for (int32_t i = 0; i < bender_lane_count; i++) {
            BenderChannel *ctl = bender_lane_ctls[i];
            if (NULL == ctl) continue;
            Bender tup[1];
            tup[0] = bender_ckeywordv("stop");
            Bender msg = bender_wrap_tuple(bender_tuple_n(tup, 1));
            (void) bender_channel_push(ctl, msg, 3);
        }
    }
    /* Code cache: retire the producer tables before the join loop, while
     * every ctl is still rooted. From here pushes marshal plainly and
     * cleanup decodes of leftover payloads use placeholders. */
    bender_cc_pool_stop();
    /* Bounded join: wait each worker's grace, join the finished,
     * detach stragglers. A JOINED worker's ctl is unrooted here (the
     * worker is gone); a straggler keeps its ctl rooted so the main
     * VM's GC can never free a channel the straggler is using. */
    if (NULL != bender_lane_launches) {
        for (int32_t i = 0; i < bender_lane_count; i++) {
            BenderLaneLaunch *L = bender_lane_launches[i];
            if (NULL == L) continue;
            bender_lane_launches[i] = NULL;
            int done = 0;
#ifndef BENDER_WINDOWS
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_sec += BENDER_LANE_STOP_GRACE_SECONDS;
            bender_proc_mutex_lock(&L->lock);
            while (!L->exited) {
                int rc = pthread_cond_timedwait(&L->cond, &L->lock, &ts);
                if (ETIMEDOUT == rc) break;
            }
            done = L->exited;
            if (!done) {
                /* Transfer cleanup while holding the completion lock. The
                 * worker may finish immediately after unlock; neither this
                 * record nor its synchronization objects are ours then. */
                L->detached = 1;
                pthread_detach(L->thread);
            }
            bender_proc_mutex_unlock(&L->lock);
            if (done) {
                pthread_join(L->thread, NULL);
                bender_ev_dec_refcount();
                bender_lane_launch_free(L);
            }
#else
            /* No bounded join on Windows: use the same late-completion
             * ownership handoff instead of freeing a live worker's record. */
            bender_proc_mutex_lock(&L->lock);
            done = L->exited;
            if (!done) L->detached = 1;
#ifdef _MSC_VER
            CloseHandle(L->thread);
#else
            pthread_detach(L->thread);
#endif
            bender_proc_mutex_unlock(&L->lock);
            if (done) {
                bender_ev_dec_refcount();
                bender_lane_launch_free(L);
            }
#endif
            if (done && NULL != bender_lane_ctls && NULL != bender_lane_ctls[i]) {
                bender_gcunroot(bender_wrap_abstract(bender_lane_ctls[i]));
                bender_lane_ctls[i] = NULL;
            }
        }
        bender_free(bender_lane_launches);
        bender_lane_launches = NULL;
    }
    /* Free the worker-ctl array; surviving (straggler) entries keep
     * their roots and their channels alive. */
    if (NULL != bender_lane_ctls) {
        bender_free(bender_lane_ctls);
        bender_lane_ctls = NULL;
    }
    /* Lane 0's dispatcher will process its :stop on an upcoming loop
     * turn; until then the fiber's own stack keeps the channel alive
     * through GC, so dropping our registry root here is sound. */
    if (NULL != bender_lane0_ctl) {
        /* The overflow queue is main-homed and rooted; abandon it. */
    }
    if (NULL != bender_lane_overflow) {
        bender_gcunroot(bender_wrap_abstract(bender_lane_overflow));
        bender_lane_overflow = NULL;
        bender_lane_overflow_pushed = 0;
        bender_lane_overflow_pulled = 0;
    }
    /* Lane 0's control channel root: dropped by the cfun on the same
     * grounds as the detached ctls (fiber stack keeps it alive across
     * the remaining loop turns). */
    bender_lane0_ctl = NULL;
    bender_lane_count = 0;
    bender_lane_rr = 0;
    /* P1 stale-handle isolation: every proc of a worker lane died with its
     * VM, so its directory slot is freed now (generation bumped). A handle
     * from this pool reads dead forever and cannot address a proc of the
     * next pool, even one that reuses its slot. */
    bender_pid_sweep_worker_lanes();
    bender_atomic_store_release(&bender_pool_owner_taken, 0);
}

BENDER_CORE_FN(cfun_proc_lanes_stop,
              "(proc/lanes-stop)",
              "Stop the proc lanes and join the worker threads. Delivers "
              ":stop to every lane dispatcher (workers wake their locally "
              "parked procs best-effort via proc/try-send first), waits "
              "up to a bounded grace per worker for a clean exit, joins "
              "the finished threads and detaches stragglers (procs in "
              "endless loops keep their worker alive in the background, "
              "as before). Joined workers drop their loop refcount, so a "
              "script can reach a clean exit afterwards. Returns nil.") {
    bender_fixarity(argc, 0);
    (void) argv;
    bender_proc_lanes_stop_all();
    return bender_wrap_nil();
}

/* BenderProcess lives in proc.h (shared with gc.c for P3.4 majors). */

/* Resolve a handle argument to a LOCAL process object.
 *
 * A handle is either a core/proc object or a [:pid lane serial chan] tuple.
 * Object-form callers (monitor/kill/stash/...) need the C object, so a tuple
 * naming THIS lane (node 0) is resolved through the lane-local registry. That
 * is what makes handles uniform, and it is why proc/pid? accepts both shapes.
 * A tuple naming ANOTHER lane cannot be resolved here: those operations
 * manipulate C lists and fibers living in that VM, so it raises instead of
 * guessing. */
static BenderProcess *bender_getproc(const Bender *argv, int32_t n) {
    Bender x = argv[n];
    if (bender_checktype(x, BENDER_ABSTRACT) &&
            bender_abstract_type(bender_unwrap_abstract(x)) == &bender_proc_type) {
        return (BenderProcess *) bender_unwrap_abstract(x);
    }
    if (bender_proc_is_pid_tuple(x)) {
        const Bender *tup = bender_unwrap_tuple(x);
        int32_t node = (int32_t) bender_unwrap_number(tup[1]);
        if (node != bender_self_lane()) {
            bender_panicf("this operation needs a local process, but the pid "
                         "names lane %d (objects live in that VM; use "
                         "proc/send or proc/monitor to interact with it)",
                         (int) node);
        }
        /* Only one of OUR tuples resolves (L3): its chan must be the proc's
         * own mailbox or the lane's ctl, so a foreign tuple that happens to
         * carry a matching serial never reaches an unrelated proc. */
        BenderProcess *hit = NULL;
        (void) bender_proc_target_pid(x, &hit);
        if (NULL == hit) {
            uint64_t pid = bender_proc_tuple_pid(tup);
            void *chan = bender_checktype(tup[3], BENDER_ABSTRACT) ? bender_unwrap_abstract(tup[3]) : NULL;
            if (0 != pid && (NULL == chan || chan == (void *) bender_pid_ctl_for(node))) {
                hit = bender_lane_registry_get(pid);
            }
        }
        if (NULL != hit) return hit;
        bender_panic("pid does not name a live local process");
    }
    bender_panicf("expected a proc or pid, got %v", x);
}

/* B6 spawn-cost: materialize the mailbox on first real use. Called
 * only on the proc's home VM (the core/proc abstract refuses marshal,
 * so it never crosses threads; pid tuples carry the channel pointer
 * itself and thus only exist after this has run). The assignment to
 * proc->mbox makes the channel reachable through the proc (which the
 * caller's argv/registry already roots) for any GC the subsequent
 * channel push may trigger. */
/* ===== P2 dedicated mailbox ==========================================
 * gmp-scheduler-design.md section 3.3 / P2. The mailbox used to be a
 * threaded channel, so every same-VM proc/send took its mutex and an
 * in-flight refcount, and marshalled every non-immediate value, which the
 * receiver then unmarshalled. A local proc's mailbox is now this struct,
 * touched only by its home VM (the core/proc object never leaves it):
 *
 *   ring     queued messages. A value that is safe to share sits there
 *            uncopied; anything else as a malloc'd marshal buffer, decoded
 *            by the receiver when it pops (so the copy is born on the
 *            receiver's heap, exactly as with the channel).
 *   reader   the proc's own fiber, parked in recv, with the sched_id it
 *            parked under (stale when anything else resumed it: a kill, a
 *            deadline). Rooted while recorded; whoever clears the record
 *            unroots it, exactly once.
 *   writers  senders parked because the ring passed the limit (blocking
 *            proc/send at capacity), FIFO, rooted the same way.
 *
 * Safe to share (no copy, and no observable difference from a copy):
 * immediates, and strings/symbols/keywords on a slab page that no scoped
 * collection can sweep (shared or old: bender_gc_scoped_immune). The
 * receiver keeps them alive by marking the ring (bender_procat_mark) and
 * then by holding them. Everything else -- including young strings owned by
 * the sender, whose next scoped minor would free them under the receiver --
 * is marshal-copied, which also keeps every marshal error (a local proc in a
 * message) unchanged.
 *
 * A message for a PARKED receiver is decoded right away, under
 * gc_alloc_ctx = the receiver's fiber, so the copy is filed on the
 * receiver's heap rather than on the sender's (whose scoped sweeps do not
 * see the receiver's stack).
 *
 * Staleness replaces the channel's pending-entry discipline: a recv that a
 * deadline interrupted leaves a stale record, which the proc's next recv (or
 * the next send) simply drops. On the threaded channel the stale entry
 * swallowed the next message's wakeup (suite-p2-mailbox section 7).
 *
 * The threaded channel survives as a "face": proc->mbox, minted only when a
 * pid tuple has to carry a channel (proc/pid or proc/self-pid with no lane
 * pool). Once it exists, sends go to it and recv drains the ring first; a
 * reader parked in the ring when the face is minted is moved onto the face.
 * BENDER_P2_MAILBOX=0 (read once) uses only the threaded channel, as
 * before. */
typedef struct {
    Bender value;          /* the message when packed == NULL */
    BenderBuffer *packed;  /* malloc'd marshal copy, decoded at pop */
} BenderMailItem;

typedef struct {
    BenderFiber *fiber;
    uint32_t sched_id;
} BenderMailWaiter;

struct BenderMailbox {
    BenderMailItem *items;
    int32_t head, count, cap;
    int32_t limit;
    BenderFiber *reader;
    uint32_t reader_sched;
    /* P2 park list: while a reader is recorded, the proc is linked into this
     * VM's list of parked procs (keeps it alive; O(1) unlink). park_rooted
     * marks a record held by gcroot instead (BENDER_P2_PARKROOT=0). */
    BenderProcess *park_prev, *park_next;
    int parked_linked;
    int park_rooted;
    BenderMailWaiter *writers;
    int32_t whead, wcount, wcap;
};

static volatile int bender_p2_mailbox_flag = -1;
static int bender_p2_mailbox_on(void) {
    int v = bender_p2_mailbox_flag;
    if (v < 0) {
        const char *e = getenv("BENDER_P2_MAILBOX");
        v = (NULL != e && 0 == strcmp(e, "0")) ? 0 : 1;
        bender_p2_mailbox_flag = v;
    }
    return v;
}

/* P2 park list (gmp-scheduler-design.md section 14). A parked reader used
 * to be kept alive by bender_gcroot, and its wakeup released it with
 * bender_gcunroot: a linear search from the top of the root array, cheap
 * only for LIFO wake orders (FIFO wakes of N parked procs were O(N^2)).
 * Parked procs are now linked into a per-VM intrusive list instead, marked
 * exactly where the root array is (bender_mark_roots for global
 * collections, bender_mark_proc_shared for per-proc majors; scoped fiber
 * minors mark neither, and a fiber object is never swept by them), and
 * unlinked in O(1). BENDER_P2_PARKROOT=0 (read once) keeps gcroot. */
static BENDER_THREAD_LOCAL BenderProcess *bender_parked_head = NULL;
static volatile int bender_p2_parklist_flag = -1;
static int bender_p2_parklist_on(void) {
    int v = bender_p2_parklist_flag;
    if (v < 0) {
        const char *e = getenv("BENDER_P2_PARKROOT");
        v = (NULL != e && 0 == strcmp(e, "0")) ? 0 : 1;
        bender_p2_parklist_flag = v;
    }
    return v;
}

static void bender_park_link(BenderProcess *proc) {
    BenderMailbox *mb = proc->mailbox;
    mb->park_prev = NULL;
    mb->park_next = bender_parked_head;
    if (NULL != bender_parked_head) bender_parked_head->mailbox->park_prev = proc;
    bender_parked_head = proc;
    mb->parked_linked = 1;
}

static void bender_park_unlink(BenderProcess *proc) {
    BenderMailbox *mb = proc->mailbox;
    if (!mb->parked_linked) return;
    if (NULL != mb->park_prev) mb->park_prev->mailbox->park_next = mb->park_next;
    else bender_parked_head = mb->park_next;
    if (NULL != mb->park_next) mb->park_next->mailbox->park_prev = mb->park_prev;
    mb->park_prev = mb->park_next = NULL;
    mb->parked_linked = 0;
}

void bender_proc_parked_mark(void) {
    for (BenderProcess *p = bender_parked_head; NULL != p; p = p->mailbox->park_next) {
        bender_mark(bender_wrap_abstract(p));
    }
}

static BenderMailbox *bender_mb_ensure(BenderProcess *proc) {
    if (NULL == proc->mailbox) {
        BenderMailbox *mb = bender_calloc(1, sizeof(BenderMailbox));
        if (NULL == mb) BENDER_OUT_OF_MEMORY;
        mb->limit = proc->mbox_cap;
        proc->mailbox = mb;
    }
    return proc->mailbox;
}

static int bender_mb_shareable(Bender x) {
    switch (bender_type(x)) {
        case BENDER_NIL:
        case BENDER_NUMBER:
        case BENDER_POINTER:
        case BENDER_BOOLEAN:
        case BENDER_CFUNCTION:
            return 1;
        case BENDER_STRING:
        case BENDER_SYMBOL:
        case BENDER_KEYWORD:
            return bender_gc_scoped_immune((void *) bender_string_head(bender_unwrap_string(x)));
        default:
            return 0;
    }
}

/* Marshal msg into a malloc'd buffer; a marshal panic frees it and
 * re-raises the same error the channel pack raised. */
static BenderBuffer *bender_mb_pack(Bender msg) {
    BenderBuffer *buf = bender_malloc(sizeof(BenderBuffer));
    if (NULL == buf) BENDER_OUT_OF_MEMORY;
    bender_buffer_init(buf, 10);
    BenderTryState ts;
    BenderSignal sig = bender_try(&ts);
    if (!sig) {
        bender_marshal(buf, msg, NULL, BENDER_MARSHAL_UNSAFE);
        bender_restore(&ts);
    } else {
        bender_restore(&ts);
        bender_buffer_deinit(buf);
        bender_free(buf);
        bender_panicv(ts.payload);
    }
    return buf;
}

static void bender_mb_free_buf(BenderBuffer *buf) {
    bender_buffer_deinit(buf);
    bender_free(buf);
}

/* Decode and free a packed message. owner != NULL attributes the copy to
 * that fiber's heap (a parked receiver); NULL decodes as the running fiber. */
static Bender bender_mb_unpack(BenderBuffer *buf, BenderFiber *owner) {
    BenderFiber *saved = bender_vm.gc_alloc_ctx;
    if (NULL != owner) bender_vm.gc_alloc_ctx = owner;
    Bender v = bender_wrap_nil();
    BenderTryState ts;
    BenderSignal sig = bender_try(&ts);
    if (!sig) {
        v = bender_unmarshal(buf->data, buf->count, BENDER_MARSHAL_UNSAFE, NULL, NULL);
        bender_restore(&ts);
    } else {
        bender_restore(&ts);
        bender_vm.gc_alloc_ctx = saved;
        bender_mb_free_buf(buf);
        bender_panicv(ts.payload);
    }
    bender_vm.gc_alloc_ctx = saved;
    bender_mb_free_buf(buf);
    return v;
}

static void bender_mb_ring_push(BenderMailbox *mb, BenderMailItem item) {
    if (mb->count == mb->cap) {
        int32_t ncap = mb->cap ? mb->cap * 2 : 4;
        BenderMailItem *n = bender_malloc(sizeof(BenderMailItem) * (size_t) ncap);
        if (NULL == n) BENDER_OUT_OF_MEMORY;
        for (int32_t i = 0; i < mb->count; i++) n[i] = mb->items[(mb->head + i) % mb->cap];
        bender_free(mb->items);
        mb->items = n;
        mb->head = 0;
        mb->cap = ncap;
    }
    mb->items[(mb->head + mb->count) % mb->cap] = item;
    mb->count++;
}

static BenderMailItem bender_mb_ring_pop(BenderMailbox *mb) {
    BenderMailItem item = mb->items[mb->head];
    mb->items[mb->head].value = bender_wrap_nil();
    mb->items[mb->head].packed = NULL;
    mb->head = (mb->head + 1) % mb->cap;
    mb->count--;
    return item;
}

/* Clear the parked-reader record (stale or not) and drop what kept it
 * alive: its park-list link, or its gcroot. */
static BenderFiber *bender_mb_take_reader_p(BenderProcess *proc, BenderMailbox *mb, uint32_t *sched) {
    BenderFiber *rf = mb->reader;
    if (NULL == rf) return NULL;
    *sched = mb->reader_sched;
    mb->reader = NULL;
    if (mb->park_rooted) {
        mb->park_rooted = 0;
        bender_gcunroot(bender_wrap_fiber(rf));
    } else {
        bender_park_unlink(proc);
    }
    return rf;
}

static void bender_mb_park_writer(BenderMailbox *mb) {
    if (mb->wcount == mb->wcap) {
        int32_t ncap = mb->wcap ? mb->wcap * 2 : 2;
        BenderMailWaiter *n = bender_malloc(sizeof(BenderMailWaiter) * (size_t) ncap);
        if (NULL == n) BENDER_OUT_OF_MEMORY;
        for (int32_t i = 0; i < mb->wcount; i++) n[i] = mb->writers[(mb->whead + i) % mb->wcap];
        bender_free(mb->writers);
        mb->writers = n;
        mb->whead = 0;
        mb->wcap = ncap;
    }
    BenderMailWaiter w;
    w.fiber = bender_vm.root_fiber;
    w.sched_id = bender_vm.root_fiber->sched_id;
    mb->writers[(mb->whead + mb->wcount) % mb->wcap] = w;
    mb->wcount++;
    bender_gcroot(bender_wrap_fiber(w.fiber));
}

/* Wake up to `max` live parked writers (stale records are dropped). */
static void bender_mb_wake_writers(BenderProcess *proc, BenderMailbox *mb, int32_t max) {
    while (max > 0 && mb->wcount > 0) {
        BenderMailWaiter w = mb->writers[mb->whead];
        mb->whead = (mb->whead + 1) % mb->wcap;
        mb->wcount--;
        bender_gcunroot(bender_wrap_fiber(w.fiber));
        if (w.fiber->sched_id == w.sched_id && bender_fiber_can_resume(w.fiber)) {
            bender_schedule(w.fiber, bender_wrap_abstract(proc));
            max--;
        }
    }
}

/* Same-VM delivery into a live local proc's mailbox (no face). Returns 0
 * only for a try-mode send refused at capacity. A blocking send past the
 * limit parks the sender (bender_await does not return here). */
#define BENDER_MB_BLOCK 0
#define BENDER_MB_TRY 1
#define BENDER_MB_FORCE 2   /* never park: enqueue past the limit */
static int bender_mb_send_ex(BenderProcess *proc, Bender msg, int mode, int fresh);
static int bender_mb_send(BenderProcess *proc, Bender msg, int try_mode) {
    return bender_mb_send_ex(proc, msg, try_mode ? BENDER_MB_TRY : BENDER_MB_BLOCK, 0);
}

/* fresh: msg is a private copy nobody else holds, born where no scoped
 * collection sweeps it (the C inbox decodes with no fiber running), so it is
 * delivered as is instead of being copied again. */
static int bender_mb_send_ex(BenderProcess *proc, Bender msg, int mode, int fresh) {
    int try_mode = (BENDER_MB_TRY == mode);
    BenderMailbox *mb = bender_mb_ensure(proc);
    BenderLaneProbe *pr = bender_lane_probe_self();
    int share = fresh || bender_mb_shareable(msg);
    if (NULL != mb->reader) {
        BenderFiber *rf = mb->reader;
        if (rf->sched_id == mb->reader_sched && bender_fiber_can_resume(rf)) {
            /* Copy first: a marshal panic must leave the reader parked. */
            Bender v = msg;
            if (!share) {
                pr->mb_marshal += 1;
                v = bender_mb_unpack(bender_mb_pack(msg), rf);
            } else {
                pr->mb_shared += 1;
            }
            uint32_t sid;
            (void) bender_mb_take_reader_p(proc, mb, &sid);
            /* P2 runnext: a send from a proc on this VM hands off directly;
             * a delivery made by the lane dispatcher on behalf of another VM
             * (no proc behind the running fiber) appends. */
            if (NULL != bender_vm.root_fiber && NULL != bender_vm.root_fiber->proc) {
                bender_schedule_runnext(rf, v);
            } else {
                bender_schedule(rf, v);
            }
            return 1;
        }
        uint32_t sid;
        (void) bender_mb_take_reader_p(proc, mb, &sid); /* stale record */
    }
    if (try_mode && mb->count >= mb->limit) return 0;
    BenderMailItem item;
    if (share) {
        pr->mb_shared += 1;
        item.value = msg;
        item.packed = NULL;
    } else {
        pr->mb_marshal += 1;
        item.value = bender_wrap_nil();
        item.packed = bender_mb_pack(msg);
    }
    bender_mb_ring_push(mb, item);
    if (BENDER_MB_BLOCK == mode && mb->count > mb->limit && NULL != bender_vm.root_fiber) {
        bender_mb_park_writer(mb);
        bender_await();
    }
    return 1;
}

/* recv on the mailbox: 1 and *out when a message was queued, else 0. */
static int bender_mb_pop(BenderProcess *proc, Bender *out) {
    BenderMailbox *mb = proc->mailbox;
    if (NULL == mb) return 0;
    if (NULL != mb->reader) {
        /* The proc is running, so a reader record is stale (a deadline or
         * an error resumed it): drop it. */
        uint32_t sid;
        (void) bender_mb_take_reader_p(proc, mb, &sid);
    }
    if (0 == mb->count) return 0;
    BenderMailItem item = bender_mb_ring_pop(mb);
    *out = (NULL != item.packed) ? bender_mb_unpack(item.packed, NULL) : item.value;
    bender_mb_wake_writers(proc, mb, 1);
    return 1;
}

static void bender_mb_park_reader(BenderProcess *proc) {
    BenderMailbox *mb = bender_mb_ensure(proc);
    BenderFiber *f = bender_vm.root_fiber;
    mb->reader = f;
    mb->reader_sched = f->sched_id;
    if (bender_p2_parklist_on()) {
        mb->park_rooted = 0;
        bender_park_link(proc);
    } else {
        mb->park_rooted = 1;
        bender_gcroot(bender_wrap_fiber(f));
    }
}

void bender_proc_mailbox_retire(BenderProcess *proc) {
    if (NULL == proc) return;
    BenderMailbox *mb = proc->mailbox;
    if (NULL == mb) return;
    uint32_t sid;
    (void) bender_mb_take_reader_p(proc, mb, &sid);
    while (mb->count > 0) {
        BenderMailItem item = bender_mb_ring_pop(mb);
        if (NULL != item.packed) bender_mb_free_buf(item.packed);
    }
    /* Senders blocked on a dead mailbox resume (their message is dropped,
     * as any send to a dead proc is). */
    bender_mb_wake_writers(proc, mb, INT32_MAX);
}

#ifndef BENDER_AMALG
#include "gc_nursery_proc.c"
#endif
#line 3008 "src/core/proc.c"
void bender_proc_mailbox_mark(BenderProcess *proc) {
    BenderMailbox *mb = proc->mailbox;
    if (NULL == mb) return;
    for (int32_t i = 0; i < mb->count; i++) {
        BenderMailItem *it = &mb->items[(mb->head + i) % mb->cap];
        if (NULL == it->packed) bender_mark(it->value);
    }
}

/* Abstract finalizer: the mailbox is malloc'd. A dead proc's queue was
 * already emptied at retire; a proc collected without dying (never run, or
 * its VM torn down) can still hold packed buffers. Records cannot remain: a
 * recorded reader or writer is rooted, and roots keep the proc alive. */
static int bender_procat_gc(void *p, size_t size) {
    (void) size;
    BenderProcess *proc = (BenderProcess *) p;
    BenderMailbox *mb = proc->mailbox;
    if (NULL == mb) return 0;
    /* A linked proc is marked by every collection that marks the list, so
     * normally only a VM teardown frees one. Teardown abandons the list
     * rather than touch neighbours that may already be gone. Any other
     * finalization (a collection that did not mark the list) unlinks just
     * this proc: dropping the head there unrooted every other parked proc
     * of the VM. Neighbours are safe to touch then: a finalized proc
     * unlinks itself, so the list never names a freed one.
     * BENDER_P2_PARK_UNLINK=0 (read once) always abandons the list. */
    if (mb->parked_linked) {
        static volatile int unlink_on = -1;
        if (unlink_on < 0) {
            const char *v = getenv("BENDER_P2_PARK_UNLINK");
            unlink_on = !(v && v[0] == '0' && v[1] == 0);
        }
        if (unlink_on && !bender_vm.gc_teardown_inline) bender_park_unlink(proc);
        else bender_parked_head = NULL;
    }
    proc->mailbox = NULL;
    while (mb->count > 0) {
        BenderMailItem item = bender_mb_ring_pop(mb);
        if (NULL != item.packed) bender_mb_free_buf(item.packed);
    }
    bender_free(mb->items);
    bender_free(mb->writers);
    bender_free(mb);
    return 0;
}

static BenderChannel *bender_proc_ensure_mbox(BenderProcess *proc) {
    if (NULL == proc->mbox) {
        proc->mbox = bender_channel_make_threaded_c(proc->mbox_cap);
        /* P2: the face is born while the proc may be parked in its ring
         * mailbox. From now on deliveries go to the face, so move the
         * reader there (its root moves with it). */
        BenderMailbox *mb = proc->mailbox;
        if (NULL != mb && NULL != mb->reader) {
            BenderFiber *rf = mb->reader;
            uint32_t sid = mb->reader_sched;
            if (rf->sched_id == sid && bender_fiber_can_resume(rf)) {
                bender_channel_adopt_reader(proc->mbox, rf, sid);
            }
            (void) bender_mb_take_reader_p(proc, mb, &sid);
        }
    }
    return proc->mbox;
}

/* Mark everything the process owns (fiber, both channels, P1.2
 * stash + monitors + exit reason). */
static int bender_procat_mark(void *p, size_t size) {
    (void) size;
    BenderProcess *proc = (BenderProcess *) p;
#ifdef BENDER_ASAN_UAF_TRACE
    if (NULL != proc->mbox &&
            NULL == bender_abstract_head(proc->mbox)->type) {
        BenderAbstractHead *mh = bender_abstract_head(proc->mbox);
        char bbuf[560];
        int bl = snprintf(bbuf, sizeof bbuf,
                "[proc-mbox-tombstoned] proc=%p mbox=%p home=%p "
                "exported=%d guard=%d refcnt=%d lane=%d"
                " ra0=%p ra1=%p ra2=%p ra3=%p ra4=%p\n",
                (void *) proc, (void *) proc->mbox, mh->home_vm,
                mh->exported, mh->teardown_started,
                (int) mh->gc.data.refcount, bender_vm.is_lane_vm,
                __builtin_return_address(0),
                __builtin_return_address(1),
                __builtin_return_address(2),
                __builtin_return_address(3),
                __builtin_return_address(4));
        write(2, bbuf, (size_t) bl);
        abort();
    }
    if (NULL != proc->sup &&
            NULL == bender_abstract_head(proc->sup)->type) {
        char bbuf[160];
        int bl = snprintf(bbuf, sizeof bbuf,
                "[proc-sup-tombstoned] proc=%p sup=%p\n",
                (void *) proc, (void *) proc->sup);
        write(2, bbuf, (size_t) bl);
        abort();
    }
#endif
    if (NULL != proc->fiber) {
        /* Proc captures proc is a real GC edge, so a full transitive walk is
         * correct -- but only a GLOBAL collection needs it.
         *
         * A scoped minor (gc_minor_phase) sweeps one owner's heap and must
         * only stop blocks on THAT heap from being freed. Proving a foreign
         * fiber's full reachability is the job of the collection that owns and
         * sweeps it. Since every proc is its own fiber with its own gc_owner, a
         * chain of "each proc captures the next" made this line walk the entire
         * remaining chain on EVERY minor: O(remaining) per minor x N minors =
         * O(N^2). Measured on the trampoline wave, the identical computation
         * wired through channels ran 204x faster at n=32000 (60.0ms vs
         * 12260.8ms), isolating this edge as the cause.
         *
         * Marking the fiber shallowly instead is UNSOUND (suite-proc loses a
         * parked fiber's in-flight recv value). So keep the edge and bound its
         * depth: proc -> fiber -> closure env -> proc -> ... is walked transitively
         * for the first BENDER_PROC_MARK_CHAIN_DEPTH hops and shallow after that.
         * The blocks are still marked, so nothing reachable through a bounded
         * prefix is freed, and the quadratic collapses because depth -- not
         * chain length -- caps the walk. */

        if (!bender_vm.gc_minor_phase ||
                bender_proc_mark_depth < BENDER_PROC_MARK_CHAIN_DEPTH) {
            bender_proc_mark_depth++;
            bender_mark(bender_wrap_fiber(proc->fiber));
            bender_proc_mark_depth--;
        } else {
            bender_gc_mark_fiber_shallow(proc->fiber);
        }
    }
    /* Tombstoned (type == NULL) mbox/sup are gone forever: prune the
     * stale pointer instead of marking freed memory. A live fiber's
     * env can hold a proc value whose channels were torn down after
     * its claims dropped (the :proc-self self-reference outlives the
     * mailbox's registry life); marking through the dangling pointer
     * walked malloc-reused memory (BUG 2 density tail head). */
    if (NULL != proc->mbox &&
            NULL == bender_abstract_head(proc->mbox)->type) {
        proc->mbox = NULL;
    }
    if (NULL != proc->sup &&
            NULL == bender_abstract_head(proc->sup)->type) {
        proc->sup = NULL;
    }
    if (NULL != proc->mbox) bender_mark(bender_wrap_abstract(proc->mbox));
    if (NULL != proc->sup) bender_mark(bender_wrap_abstract(proc->sup));
    if (NULL != proc->stash) bender_mark(bender_wrap_array(proc->stash));
    if (NULL != proc->monitors) bender_mark(bender_wrap_array(proc->monitors));
    bender_mark(proc->exit_reason);
    bender_proc_mailbox_mark(proc);
    return 0;
}

/* No separate teardown: fiber and channels are GC objects (marked
 * above, freed by their own finalizers). The struct rides the
 * abstract payload. */
/* Marshal: NULL/NULL (refuses both directions — same-VM only, like
 * pool handles; cross-lane proxies land in P2). */

/* A remote handle crosses a lane boundary as (lane, pid): nothing else. P1
 * removed the raw ctl pointer the handle used to carry, together with the
 * unmatched incref that leaked one ctl reference claim per copy (the
 * NO-GO in docs/internals/lanes-release-decision.md): the receiver finds the
 * lane's ctl by lane id. Local procs REFUSE to marshal: a same-VM process
 * object contains its fiber and heap state, and the old behaviour (a proc
 * cannot be marshalled) is asserted by suite-proc.
 *
 * Safe-mode marshalling must also refuse, so `(marshal handle)` behaves like
 * `(marshal proc)` did -- the UNSAFE flag is what separates "image dump" from
 * "cross-lane envelope". */
static void bender_procat_marshal(void *p, BenderMarshalContext *ctx) {
    BenderProcess *proc = (BenderProcess *) p;
    if (proc->lane == 0 || 0 == proc->pid) {
        bender_panic("cannot marshal a local proc");
    }
    if (!(bender_marshal_flags(ctx) & BENDER_MARSHAL_UNSAFE)) {
        bender_panic("cannot marshal a proc");
    }
    bender_marshal_int(ctx, proc->lane);
    bender_marshal_int(ctx, (int32_t) (uint32_t) (proc->pid >> 32));
    bender_marshal_int(ctx, (int32_t) (uint32_t) proc->pid);
}

static void *bender_procat_unmarshal(BenderMarshalContext *ctx) {
    int32_t lane = bender_unmarshal_int(ctx);
    uint32_t hi = (uint32_t) bender_unmarshal_int(ctx);
    uint32_t lo = (uint32_t) bender_unmarshal_int(ctx);
    if (lane <= 0) bender_panic("invalid proc handle lane");
    BenderProcess *proc = bender_unmarshal_abstract(ctx, sizeof(BenderProcess));
    memset(proc, 0, sizeof(*proc));
    proc->exit_reason = bender_wrap_nil();
    proc->pid = ((uint64_t) hi << 32) | (uint64_t) lo;
    proc->lane = lane;
    return proc;
}

/* Identity for proc values is the directory pid alone (P1). A local proc and
 * every handle to it -- on any VM, before or after marshalling -- compare
 * equal and hash alike, and pids are never reused as a whole (a slot's next
 * occupant has a new generation). */
static int bender_procat_compare(void *lhs, void *rhs) {
    BenderProcess *a = (BenderProcess *) lhs;
    BenderProcess *b = (BenderProcess *) rhs;
    if (a == b || a->pid == b->pid) return 0;
    return a->pid < b->pid ? -1 : 1;
}

static int32_t bender_procat_hash(void *p, size_t len) {
    (void) len;
    uint64_t x = ((BenderProcess *) p)->pid;
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33;
    return (int32_t) (x & 0x7FFFFFFF);
}

/* Lane a proc value names: its pid's origin lane (in P1 also where it runs).
 * A local object answers for the VM it lives on, so (proc/lane (proc/self))
 * inside a routed proc equals proc/lane of its spawner's handle. */
static int32_t bender_proc_value_lane(BenderProcess *proc) {
    if (0 != proc->lane) return proc->lane;
    if (0 != proc->pid) return BENDER_PID_ORIGIN(proc->pid);
    return bender_vm.lane_id;
}

/* Erlang-style printed form: <pid LANE.SERIAL>, naming the process the same
 * way from every VM. LANE is proc/lane and SERIAL is proc/serial, i.e. the
 * pid's generation * 2^24 + slot, which is never handed out twice. A proc
 * that has finished prints a " dead" suffix: a local object from its fiber,
 * a handle from the directory. Display only: compare, hash and marshal use
 * the pid. */
static void bender_procat_tostring(void *p, BenderBuffer *buffer) {
    BenderProcess *proc = (BenderProcess *) p;
    int dead = 0;
    if (0 == proc->lane && NULL != proc->fiber) {
        BenderFiberStatus st = bender_fiber_status(proc->fiber);
        dead = (BENDER_STATUS_DEAD == st || BENDER_STATUS_ERROR == st);
    } else {
        dead = (bender_pid_lane(proc->pid) < 0);
    }
    bender_formatb(buffer, "<pid %d.%.0f%s>", (int) bender_proc_value_lane(proc),
                   bender_pid_serial(proc->pid), dead ? " dead" : "");
}

const BenderAbstractType bender_proc_type = {
    "core/proc",
    bender_procat_gc, /* frees the P2 mailbox; the fiber marks the proc */
    bender_procat_mark,
    NULL, /* get */
    NULL, /* put */
    bender_procat_marshal,
    bender_procat_unmarshal,
    bender_procat_tostring,
    bender_procat_compare,
    bender_procat_hash,
    NULL, /* next */
    NULL, /* call */
    NULL, /* length */
    NULL, /* bytes */
};


/* P3.2: marshal-copy a spawn entry (same-VM, malloc transit buffer
 * like channel pack — proven shape). Closures copy by value
 * (bytecode travels); fibers suspended with C frames refuse (no
 * aliased stacks into the isolated heap). Caller roots the result
 * across subsequent allocations. */
static BenderFunction *bender_proc_copy_entry(BenderFunction *func) {
    BenderBuffer *buf = bender_malloc(sizeof(BenderBuffer));
    if (NULL == buf) {
        BENDER_OUT_OF_MEMORY;
    }
    bender_buffer_init(buf, 64);
    bender_marshal(buf, bender_wrap_function(func), NULL, BENDER_MARSHAL_UNSAFE);
    Bender copy = bender_unmarshal(buf->data, buf->count, BENDER_MARSHAL_UNSAFE, NULL, NULL);
    bender_buffer_deinit(buf);
    bender_free(buf);
    if (!bender_checktype(copy, BENDER_FUNCTION)) {
        bender_panic("proc entry did not survive copy");
    }
    return bender_unwrap_function(copy);
}

static BENDER_THREAD_LOCAL BenderTable *bender_inbox_env = NULL;
static Bender cfun_proc_spawn_impl_pid(BenderFunction *func, int32_t cap, int isolated,
                                       uint64_t pid) {
    /* Fiber first (P3.5c): spawn-construction attributes to the child
     * via gc_alloc_ctx, so the process's memory is born owned (owner
     * id, strict bit, nursery, filing) and per-proc pressure/sweeps
     * cover it while globals stay quiet. */
    /* 16 slots instead of 64: a raw proc thunk is arity 0 with a tiny body in
     * the common case, and the fiber stack grows on demand anyway
     * (bender_fiber_pushn reallocates). 64 slots reserved 512 bytes per proc up
     * front for every process whether used or not. */
    BenderFiber *fiber = bender_fiber(func, 16, 0, NULL);

    bender_assert(NULL != fiber, "bad proc fiber");
    /* P3.3: strict fibers opt their page claims into the isolated bit
     * (barrier-checked exports) and arm the VM-wide gate. Never
     * inherited, never unmarshalled. Set before the override so every
     * attributed birth agrees. */
    fiber->heap_strict = isolated;
    if (isolated) bender_vm.heap_strict_live = 1;
    /* P3.6: lane-shared stacks when enabled (same suspend discipline
     * as ev tasks — proc bodies block in ev ops, never raw-yield). */
    fiber->shared_stack = bender_vm.shared_stacks_on;
    fiber->proc = NULL;
    /* The proc handle stays parent-born (spawner-facing): no strict
     * bit, so registry/monitor/discipline stores of it never trip
     * the export rule — same as before the override. */
    BenderProcess *proc = bender_abstract(&bender_proc_type, sizeof(BenderProcess));
    Bender proc_j = bender_wrap_abstract(proc);
    /* Root across the allocations below (fiber + tables can collect). */
    bender_gcroot(proc_j);
    proc->fiber = NULL;
    /* P1: a fresh directory pid on this VM's lane, unless a routed spawn
     * already reserved one in this lane's shard (proc/lane-spawn). Freed at
     * death by bender_proc_retire. */
    proc->pid = (0 != pid) ? pid : bender_pid_alloc(bender_self_lane(), bender_self_lane());
    proc->registered = 0;
    proc->retired = 0;
    proc->done = 0;
    proc->exit_reason = bender_wrap_nil();
    proc->trap_exit = 0;
    proc->killed = 0;
    proc->isolated_heap = isolated;
    /* Local proc: lane 0 means "this VM", so no handle routing applies.
     * These MUST be initialized: bender_abstract does not zero the payload,
     * and an uninitialized lane would make a local proc look remote. */
    proc->lane = 0;
    proc->remote_killed = 0;
    /* Parent env exists for the proto chain (parent-born, before the
     * override engages). */
    if (NULL != bender_vm.fiber && !bender_vm.fiber->env) {
        bender_vm.fiber->env = bender_table(0);
    }
    /* Attributed construction under try/finally: panics longjmp past
     * straight-line clears, which would strand a dangling override
     * (later births filing into a dead fiber's lists). */
    bender_vm.gc_alloc_ctx = fiber;
    {
        BenderTryState tstate;
        BenderSignal sig = bender_try(&tstate);
        if (!sig) {
            /* Milestone 2b: the mbox is a THREADED channel — any proc
             * must be sendable (and monitorable) from any lane, and an
             * isolated mbox panics on foreign-thread push ("isolated
             * channel used from a foreign thread"), which silently ate
             * lane-N -> lane-0 deliveries. The sup channel stays
             * isolated: only the home-lane proxy takes it. */
            /* B6: the mbox is LAZY — most procs in a spawn burst are
             * never sent anything before they park or die, and a
             * threaded channel costs a malloc'd abstract plus mutex
             * and cond init. It materializes on first use
             * (bender_proc_ensure_mbox: send/try-send/recv/pid).
             * The sup channel stays EAGER: ev.c's completion hook
             * pushes the :down event only when the fiber carries a
             * supervisor channel, and the late-monitor semantic
             * (suite-proc test 11) needs that event buffered in the
             * channel even when nobody monitored during the life. */
            proc->mbox = NULL;
            proc->mailbox = NULL;
            proc->mbox_cap = (int32_t) cap;
            proc->sup = bender_channel_make(8);
            /* P1.2 fields, lazily allocated (density: most procs never
             * stash or monitor — spawn no longer pays 2 arrays + 2
             * root pairs per birth; every mark site null-checks, and
             * the accessors allocate on first use). */
            proc->stash = NULL;
            proc->monitors = NULL;
            if (isolated) {
                /* Marshal-copied entry, attributed to the child (its
                 * code and constants live in its heap). Re-reset the
                 * fresh fiber onto the copy (reuse pattern from thread
                 * workers). */
                BenderFunction *copy = bender_proc_copy_entry(func);
                if (bender_vm.trace_strict) {
                    bender_strict_debug_envs(copy);
                }
                Bender copy_j = bender_wrap_function(copy);
                bender_gcroot(copy_j);
                bender_fiber_reset(fiber, copy, 0, NULL);
                fiber->heap_strict = isolated;
                bender_gcunroot(copy_j);
            }
            /* Env chain (mirrors ev/go) plus :proc-self for proc/self.
             * Importing the parent-born handle into the strict env is
             * allowed (imports pass; exports panic). Masks set here —
             * after any re-reset, which clears flags. */
            fiber->flags |=
                BENDER_FIBER_MASK_ERROR |
                BENDER_FIBER_MASK_USER0 |
                BENDER_FIBER_MASK_USER1 |
                BENDER_FIBER_MASK_USER2 |
                BENDER_FIBER_MASK_USER3 |
                BENDER_FIBER_MASK_USER4;
            /* Erlang-parity fix (c), docs/internals/proc-lanes.md: do NOT
             * proto-chain the child's env to the spawner's FULL env. That
             * chain used to make every top-level `def` the spawner can see
             * -- including a flat array of every sibling proc handle, the
             * natural pattern for joining on a spawn burst -- reachable
             * from this child, which every one of ITS OWN per-actor minor
             * collections then walked: O(N) work x N actors = O(N^2),
             * confirmed via live `sample` profiling (proc-lanes.md's "root
             * cause found" section). Instead: copy forward only the small
             * fixed ambient-binding allowlist (*out* / *err*) BY VALUE (a
             * single bounded proto walk here, not a live chain kept open),
             * matching Erlang's explicit-arguments-only spawn semantic.
             * Legacy full-chain behavior is still available opt-in via
             * (setdyn :proc-inherit-env true) in the SPAWNER before
             * spawning, for code proven to depend on seeing the spawner's
             * other dynamic bindings or top-level defs. BENDER_PROC_ENV_TRACE
             * logs every narrow-env spawn as a migration aid (this is a
             * breaking change to what a spawned proc's (dyn :key) can see;
             * dyn's own nil-on-miss contract is deliberately NOT touched --
             * see proc-lanes.md's loud-error-vs-silent-nil answer). */
            fiber->env = bender_table(0);
            {
                /* P2: a spawn built by the C lane inbox runs with no fiber;
                 * the lane worker's env stands in for the dispatcher's. */
                BenderTable *spawner_env = bender_vm.fiber ? bender_vm.fiber->env : bender_inbox_env;
                /* P3.3 export-rule carve-out: proc/spawn-isolated's strict
                 * heap discipline (bender_strict_debug_envs, the
                 * "shared-store, never captured" escape panic exercised by
                 * suite-proc's P3.3 test) depends on the full proto chain
                 * reaching the real shared parent env so a write through it
                 * is detectably a cross-heap escape, not a copy. Isolated
                 * procs are also not the demonstrated O(n^2) shape (they
                 * already pay marshal-copy per spawn); narrow only the
                 * plain (non-isolated) path here. */
                int inherit_full = isolated || (NULL != spawner_env &&
                    bender_truthy(bender_table_get(spawner_env, bender_ckeywordv("proc-inherit-env"))));
                if (inherit_full) {
                    fiber->env->proto = spawner_env;
                    if (NULL != spawner_env)
                        bender_gc_barrier_table(fiber->env, bender_wrap_table(spawner_env));
                } else {
                    fiber->env->proto = NULL;
                    if (NULL != spawner_env) {
                        Bender v_out = bender_table_get(spawner_env, bender_ckeywordv("out"));
                        if (!bender_checktype(v_out, BENDER_NIL)) {
                            bender_table_put(fiber->env, bender_ckeywordv("out"), v_out);
                        }
                        Bender v_err = bender_table_get(spawner_env, bender_ckeywordv("err"));
                        if (!bender_checktype(v_err, BENDER_NIL)) {
                            bender_table_put(fiber->env, bender_ckeywordv("err"), v_err);
                        }
                    }
                    if (BENDER_PROC_ENV_TRACE_ON()) {
                        fprintf(stderr, "[BENDER_PROC_ENV_TRACE] proc/spawn: narrow "
                                "env (out/err only, no proto-chain to spawner). "
                                "(dyn :key) for any other spawner binding now "
                                "returns nil where it used to resolve. Opt into "
                                "legacy full-chain inheritance with "
                                "(setdyn :proc-inherit-env true) before spawning "
                                "if this proc depends on it.\n");
                    }
                }
            }
            bender_table_put(fiber->env, bender_ckeywordv("proc-self"), proc_j);
            proc->fiber = fiber;
            /* P3.5: back-pointer for auto-trigger routing. */
            fiber->proc = proc;
            fiber->supervisor_channel = proc->sup;
            bender_vm.gc_alloc_ctx = NULL;
            bender_restore(&tstate);
        } else {
            bender_vm.gc_alloc_ctx = NULL;
            bender_restore(&tstate);
            bender_gcunroot(proc_j);
            bender_pid_free(proc->pid, BENDER_PID_EXIT_UNKNOWN);
            proc->pid = 0;
            bender_panicv(tstate.payload);
        }
    }
    /* P0 occupancy probe: counted only once construction succeeded, so a
     * panicking spawn never shows up as a live proc. */
    bender_lane_probe_self()->procs_spawned += 1;
    bender_schedule(fiber, bender_wrap_nil());
    bender_gcunroot(proc_j);
    return proc_j;
}

BENDER_CORE_FN(cfun_proc_spawn,
              "(proc/spawn-prepare thunk &opt capacity)",
              "Internal primitive for proc/spawn; not a stable public API. "
              "Returns a local or accepted routed handle, or an internal "
              "[:proc-spawn-write pid ctl message] plan. The boot wrapper "
              "must complete that blocking write before returning pid.") {
    bender_arity(argc, 1, 2);
    BenderFunction *func = bender_multi_resolve_entry(bender_getfunction(argv, 0), 0); /* AI-authored */
    if (NULL == func || func->def->min_arity > 0) {
        bender_panic("proc thunk must accept 0 arguments");
    }
    int32_t cap = bender_optnat(argv, argc, 1, 16);
    return bender_proc_spawn_routed(func, cap);
}

BENDER_CORE_FN(cfun_proc_spawn_isolated,
              "(proc/spawn-isolated thunk &opt capacity)",
              "P3.2 strict spawn: like proc/spawn, but the entry is "
              "marshal-copied first — captured values arrive by value, "
              "never by alias (fresh fibers copy too; fibers suspended "
              "with C frames refuse with a clear error). First step "
              "toward per-proc majors: the process starts with no shared "
              "references of its own. Reads of shared state afterwards "
              "are still the body's discipline (barrier-checked in P3.3).") {
    bender_arity(argc, 1, 2);
    BenderFunction *func = bender_multi_resolve_entry(bender_getfunction(argv, 0), 0); /* AI-authored */
    if (NULL == func || func->def->min_arity > 0) {
        bender_panic("proc thunk must accept 0 arguments");
    }
    int32_t cap = bender_optnat(argv, argc, 1, 16);
    /* P3.5c: the entry copy happens inside the impl, attributed to
     * the child (its code lives in its heap). */
    return cfun_proc_spawn_impl(func, cap, 1);
}

BENDER_CORE_FN(cfun_proc_isolated,
              "(proc/isolated? p)",
              "P3.2: true for strict (spawn-copied) processes.") {
    bender_fixarity(argc, 1);
    BenderProcess *proc = bender_getproc(argv, 0);
    return bender_wrap_boolean(proc->isolated_heap);
}

BENDER_CORE_FN(cfun_proc_self,
              "(proc/self)",
              "The calling process, or nil outside a process.") {
    bender_fixarity(argc, 0);
    (void) argv;
    if (NULL == bender_vm.fiber || NULL == bender_vm.fiber->env) {
        return bender_wrap_nil();
    }
    Bender self = bender_table_get(bender_vm.fiber->env,
                                 bender_ckeywordv("proc-self"));
    if (bender_checktype(self, BENDER_ABSTRACT) &&
            bender_abstract_type(bender_unwrap_abstract(self)) == &bender_proc_type) {
        return self;
    }
    return bender_wrap_nil();
}

/* ---- P1 routing by pid -------------------------------------------------
 * Every send/try-send/kill/alive? on a handle or a pid tuple goes through
 * here. The directory decides first: a dead pid is dropped silently (Erlang
 * parity; documented in the messaging guide), a live one is delivered on this
 * VM when it lives here, else pushed to its lane's ctl, found by lane id. */

/* The pid a tuple names, or 0 for a legacy/foreign tuple (a tasklet pid, or
 * a serial below 2^24 that no directory pid can have). */
static uint64_t bender_proc_tuple_pid(const Bender *tup) {
    if (!bender_checktype(tup[1], BENDER_NUMBER) || !bender_checktype(tup[2], BENDER_NUMBER)) return 0;
    double node = bender_unwrap_number(tup[1]);
    if (node != floor(node) || node < 0 || node >= BENDER_PID_SHARDS) return 0;
    return bender_pid_from_serial((int32_t) node, bender_unwrap_number(tup[2]));
}

static int bender_proc_is_handle(Bender x) {
    return bender_checktype(x, BENDER_ABSTRACT) &&
           bender_abstract_type(bender_unwrap_abstract(x)) == &bender_proc_type;
}

/* The pid a send/kill target names (handle, local proc or decodable tuple),
 * or 0. *local is set to the local object when x is one. */
static uint64_t bender_proc_target_pid(Bender x, BenderProcess **local) {
    *local = NULL;
    if (bender_proc_is_handle(x)) {
        BenderProcess *p = (BenderProcess *) bender_unwrap_abstract(x);
        if (0 == p->lane) *local = p;
        return p->pid;
    }
    if (bender_proc_is_pid_tuple(x)) {
        /* A tuple routes by directory only when it is one of ours: its chan
         * is nil, the lane's ctl, or the mailbox of the live proc it names.
         * Anything else (tasklet pids, user-built lanes such as
         * examples/proc-lane.ben with their own lane ids and ctls) keeps the
         * legacy carried-channel behaviour. */
        const Bender *tup = bender_unwrap_tuple(x);
        uint64_t pid = bender_proc_tuple_pid(tup);
        if (0 == pid) return 0;
        if (bender_checktype(tup[3], BENDER_NIL)) return pid;
        void *chan = bender_unwrap_abstract(tup[3]);
        int32_t node = BENDER_PID_ORIGIN(pid);
        if (chan == (void *) bender_pid_ctl_for(node)) return pid;
        if (bender_pid_is_retired_ctl(chan)) return pid;
        /* An aux-lane (ev/thread VM) pid is never routed: its tuple's chan
         * is the proc's own mailbox, used directly by bender_proc_send_pid. */
        if (BENDER_PID_AUX_LANE == node) return pid;
        if (node == bender_self_lane()) {
            BenderProcess *p = bender_lane_registry_get(pid);
            if (NULL != p && chan == (void *) p->mbox) {
                *local = p;
                return pid;
            }
        }
        return 0;
    }
    return 0;
}

/* The channel a pid tuple carries, or NULL (not a tuple, or nil chan). */
static BenderChannel *bender_proc_tuple_chan(Bender x) {
    if (!bender_proc_is_pid_tuple(x)) return NULL;
    const Bender *tup = bender_unwrap_tuple(x);
    return bender_checktype(tup[3], BENDER_ABSTRACT) ? (BenderChannel *) bender_unwrap_abstract(tup[3]) : NULL;
}

static Bender bender_proc_op3(const char *op, double serial, Bender arg) {
    Bender t[3];
    t[0] = bender_ckeywordv(op);
    t[1] = bender_wrap_number(serial);
    t[2] = arg;
    return bender_wrap_tuple(bender_tuple_n(t, 3));
}

/* Deliver msg to pid. try_mode: never block; returns 0 only when a live
 * target's queue refused the message. Blocking mode may suspend the caller
 * (bender_await does not return here). A dead pid "succeeds": the message is
 * dropped, exactly like a send to a process that has exited. */
/* P2 probe: a same-VM delivery through the threaded-channel mailbox takes
 * its lock, and marshals anything that is not an immediate. */
static void bender_mb_count_channel(Bender msg) {
    BenderLaneProbe *pr = bender_lane_probe_self();
    pr->mb_locked += 1;
    switch (bender_type(msg)) {
        case BENDER_NIL:
        case BENDER_NUMBER:
        case BENDER_POINTER:
        case BENDER_BOOLEAN:
        case BENDER_CFUNCTION:
            pr->mb_shared += 1;
            break;
        default:
            pr->mb_marshal += 1;
            break;
    }
}

/* Per-sender FIFO for senders on the target's own lane (p2-handoff.md
 * invariant 5; BENDER_P2_SELF_FIFO, default on, read once; needs the C
 * inbox). A send to a routed proc that is not built yet misses this VM's
 * lane registry, so even a sender on the target's own lane forwards it to
 * the tail of the lane ctl, behind the [:spawn]. Once a drain had built the
 * target, the next send hit the registry and went straight into the
 * mailbox -- ahead of the forwarded one whenever that drain ended between
 * the [:spawn] and the forward (a batched backlog under the drain's build
 * bound does it every time: test/suite-p2-self-fwd-fifo.ben). Such a
 * forward is now [:proc-fwd-self serial msg], counted per serial here until
 * the drain delivers it; while a serial's count is non-zero, every later
 * send from this VM to it takes the same ctl path, behind the earlier ones.
 * Open addressing on serial+1 (0 = empty, ~0 = deleted), thread-local. */
typedef struct { uint64_t key; uint32_t n; } BenderSelfFwd;
static BENDER_THREAD_LOCAL BenderSelfFwd *bender_sf_tab = NULL;
static BENDER_THREAD_LOCAL uint32_t bender_sf_cap = 0, bender_sf_used = 0, bender_sf_live = 0;
#define BENDER_SF_DEAD (~(uint64_t) 0)
static int bender_p2_inbox_on(void);
static int bender_self_fifo_on(void) {
    static volatile int on = -1;
    if (on < 0) {
        const char *v = getenv("BENDER_P2_SELF_FIFO");
        on = !(v && v[0] == '0' && v[1] == 0) && bender_p2_inbox_on();
    }
    return on;
}
static uint32_t bender_sf_slot(uint64_t key, uint32_t mask) {
    return (uint32_t) ((key * 0x9E3779B97F4A7C15ull) >> 32) & mask;
}
static BenderSelfFwd *bender_sf_find(uint64_t serial) {
    if (0 == bender_sf_cap) return NULL;
    uint64_t key = serial + 1;
    uint32_t mask = bender_sf_cap - 1;
    for (uint32_t i = bender_sf_slot(key, mask);; i = (i + 1) & mask) {
        if (bender_sf_tab[i].key == key) return &bender_sf_tab[i];
        if (0 == bender_sf_tab[i].key) return NULL;
    }
}
static void bender_sf_rehash(uint32_t cap) {
    BenderSelfFwd *old = bender_sf_tab;
    uint32_t oldcap = bender_sf_cap;
    bender_sf_tab = bender_calloc(cap, sizeof(BenderSelfFwd));
    if (NULL == bender_sf_tab) BENDER_OUT_OF_MEMORY;
    bender_sf_cap = cap;
    bender_sf_used = 0;
    for (uint32_t j = 0; j < oldcap; j++) {
        uint64_t key = old[j].key;
        if (0 == key || BENDER_SF_DEAD == key) continue;
        uint32_t i = bender_sf_slot(key, cap - 1);
        while (0 != bender_sf_tab[i].key) i = (i + 1) & (cap - 1);
        bender_sf_tab[i] = old[j];
        bender_sf_used++;
    }
    bender_free(old);
}
static void bender_sf_inc(uint64_t serial) {
    BenderSelfFwd *e = bender_sf_find(serial);
    if (NULL != e) { e->n++; return; }
    if ((bender_sf_used + 1) * 2 > bender_sf_cap) {
        uint32_t cap = 16;
        while ((bender_sf_live + 1) * 4 > cap) cap *= 2;
        bender_sf_rehash(cap);
    }
    uint64_t key = serial + 1;
    uint32_t mask = bender_sf_cap - 1;
    uint32_t i = bender_sf_slot(key, mask);
    while (0 != bender_sf_tab[i].key && BENDER_SF_DEAD != bender_sf_tab[i].key) i = (i + 1) & mask;
    if (0 == bender_sf_tab[i].key) bender_sf_used++;
    bender_sf_tab[i].key = key;
    bender_sf_tab[i].n = 1;
    bender_sf_live++;
}
static void bender_sf_dec(uint64_t serial) {
    BenderSelfFwd *e = bender_sf_find(serial);
    if (NULL == e) return;
    if (--e->n > 0) return;
    e->key = BENDER_SF_DEAD;
    if (0 == --bender_sf_live) {
        memset(bender_sf_tab, 0, sizeof(BenderSelfFwd) * bender_sf_cap);
        bender_sf_used = 0;
    }
}

/* Forward msg for pid to this VM's own lane ctl as a counted self-forward.
 * -1: no ctl to forward to (the caller goes on as before). */
static int bender_proc_send_self_fwd(uint64_t pid, Bender msg, int try_mode) {
    BenderChannel *dest = bender_pid_ctl_for(bender_self_lane());
    if (NULL == dest) return -1;
    uint64_t serial = (uint64_t) bender_pid_serial(pid);
    Bender payload = bender_proc_op3("proc-fwd-self", (double) serial, msg);
    bender_sf_inc(serial);
    if (try_mode) {
        if (0 == bender_channel_push(dest, payload, 3)) return 1;
        bender_sf_dec(serial);
        return 0;
    }
    if (bender_channel_push(dest, payload, 0)) bender_await();
    return 1;
}

static int bender_proc_send_pid(uint64_t pid, BenderProcess *local, BenderChannel *aux_mbox,
                                Bender msg, int try_mode) {
    BenderChannel *dest = NULL;
    Bender payload = msg;
    /* Earlier sends from this VM to pid are still queued on its own ctl
     * (self-forwards): stay behind them. */
    if (0 != bender_sf_live && 0 != pid &&
            NULL != bender_sf_find((uint64_t) bender_pid_serial(pid)) &&
            (NULL == local || NULL == local->fiber || bender_fiber_can_resume(local->fiber))) {
        int r = bender_proc_send_self_fwd(pid, msg, try_mode);
        if (r >= 0) return r;
    }
    /* A local object is its own authority: deliver unless its fiber has
     * finished. Consulting the directory here would be wrong once lanes-stop
     * has swept this lane's slots while the lane is still waking its procs
     * (a straggler past the join grace): those wakeups must still land. */
    if (NULL != local) {
        if (NULL != local->fiber && !bender_fiber_can_resume(local->fiber)) return 1;
        if (bender_p2_mailbox_on() && NULL == local->mbox) {
            return bender_mb_send(local, payload, try_mode);
        }
        dest = bender_proc_ensure_mbox(local);
        bender_mb_count_channel(payload);
        if (try_mode) return 0 == bender_channel_push(dest, payload, 3);
        if (bender_channel_push(dest, payload, 0)) bender_await();
        return 1;
    }
    int32_t lane = bender_pid_lane(pid);
    if (lane < 0) return 1;
    if (lane == bender_self_lane()) local = bender_lane_registry_get(pid);
    if (NULL != local) {
        if (bender_p2_mailbox_on() && NULL == local->mbox) {
            if (NULL != local->fiber && !bender_fiber_can_resume(local->fiber)) return 1;
            return bender_mb_send(local, payload, try_mode);
        }
        dest = bender_proc_ensure_mbox(local);
        bender_mb_count_channel(payload);
    } else if (BENDER_PID_AUX_LANE == lane) {
        /* Unroutable: only the tuple's carried mailbox reaches it. */
        if (NULL == aux_mbox) return 1;
        dest = aux_mbox;
    } else {
        /* Not resolvable here: a routed spawn whose construction is still
         * queued on its lane ctl resolves there, behind its [:spawn]. That
         * order holds when the [:spawn] was pushed first: always without
         * batching, and with BENDER_SPAWN_BATCH > 1 because every threaded
         * push -- including the one that carried this handle to us --
         * flushes the spawner's pending batch first (ev.c
         * bender_channel_push). */
        if (lane == bender_self_lane() && bender_self_fifo_on()) {
            int r = bender_proc_send_self_fwd(pid, msg, try_mode);
            if (r >= 0) return r;
        }
        dest = bender_pid_ctl_for(lane);
        if (NULL == dest) return 1;
        payload = bender_proc_op3("proc-fwd", bender_pid_serial(pid), msg);
    }
    if (try_mode) return 0 == bender_channel_push(dest, payload, 3);
    if (bender_channel_push(dest, payload, 0)) bender_await();
    return 1;
}

BENDER_CORE_FN(cfun_proc_send,
              "(proc/send p msg)",
              "Deliver `msg` to `p`'s mailbox (marshal-copied, like all "
              "isolated traffic). `p` is a proc, a handle, or a pid tuple. "
              "Handles and tuples are routed by pid through the process-"
              "global pid directory: a send to a dead proc is dropped "
              "silently (Erlang parity), a live proc on this lane gets the "
              "message directly, one on another lane through that lane's "
              "control channel. A tuple whose serial no directory pid can "
              "have (a tasklet pid) delivers through its carried channel, "
              "so cross-kind delivery works if the sender honors the "
              "receiver's convention: proc bodies take single values, "
              "tasklet loops take [tag payload reply] triples. Blocks at "
              "capacity. Returns `p`.") {
    bender_fixarity(argc, 2);
    if (bender_vm.coerce_error) {
        bender_panic("cannot proc/send inside bender_call");
    }
    BenderProcess *local = NULL;
    uint64_t pid = bender_proc_target_pid(argv[0], &local);
    if (BENDER_TRACE_PID_ON())
        bender_eprintf("[send-branch] is_lane=%d lane_id=%d target_lane=%d local=%d\n",
                (int) bender_vm.is_lane_vm, (int) bender_vm.lane_id,
                (int) bender_pid_lane(pid), (NULL != local));
    if (0 != pid) {
        (void) bender_proc_send_pid(pid, local, bender_proc_tuple_chan(argv[0]), argv[1], 0);
        return argv[0];
    }
    /* Legacy tuple: node 0 delivers into the carried channel; another node
     * forwards [:proc-fwd serial msg] over it. */
    if (bender_proc_is_pid_tuple(argv[0])) {
        const Bender *tup = bender_unwrap_tuple(argv[0]);
        if (!bender_checktype(tup[3], BENDER_ABSTRACT)) return argv[0];
        BenderChannel *chan = (BenderChannel *) bender_unwrap_abstract(tup[3]);
        Bender payload = (0 == (int64_t) bender_unwrap_number(tup[1])) ? argv[1]
            : bender_proc_op3("proc-fwd", bender_unwrap_number(tup[2]), argv[1]);
        if (bender_channel_push(chan, payload, 0)) bender_await();
        return argv[0];
    }
    BenderChannel *mbox = bender_proc_resolve_mbox(argv[0]);
    if (bender_channel_push(mbox, argv[1], 0)) {
        bender_await();
    }
    return argv[0];
}

BENDER_CORE_FN(cfun_proc_try_send,
              "(proc/try-send p msg)",
              "Like `proc/send`, but never blocks: delivers when the "
              "mailbox has room (or a reader is parked) and reports "
              "`true`; returns `false` on a full mailbox. Handles and "
              "pid tuples route the same way, also without blocking; a "
              "send to a dead proc is dropped and reports `true`.") {
    bender_fixarity(argc, 2);
    if (bender_vm.coerce_error) {
        bender_panic("cannot proc/send inside bender_call");
    }
    BenderProcess *local = NULL;
    uint64_t pid = bender_proc_target_pid(argv[0], &local);
    if (0 != pid) {
        return bender_wrap_boolean(bender_proc_send_pid(pid, local, bender_proc_tuple_chan(argv[0]),
                                                        argv[1], 1));
    }
    if (bender_proc_is_pid_tuple(argv[0])) {
        const Bender *tup = bender_unwrap_tuple(argv[0]);
        if (!bender_checktype(tup[3], BENDER_ABSTRACT)) return bender_wrap_true();
        BenderChannel *chan = (BenderChannel *) bender_unwrap_abstract(tup[3]);
        Bender payload = (0 == (int64_t) bender_unwrap_number(tup[1])) ? argv[1]
            : bender_proc_op3("proc-fwd", bender_unwrap_number(tup[2]), argv[1]);
        return bender_wrap_boolean(0 == bender_channel_push(chan, payload, 3));
    }
    BenderChannel *mbox = bender_proc_resolve_mbox(argv[0]);
    return bender_wrap_boolean(0 == bender_channel_push(mbox, argv[1], 3));
}

/* P2 recv fast path (gmp-scheduler-design.md section 5.2): a recv that
 * finds a message queued returns it without scheduling itself and yielding
 * to the event loop. Fairness stays with the quantum, which keeps counting
 * down at calls and back-edges, and with the loop's fairness tick.
 * BENDER_P2_RECVFAST=0 (read once) restores the yield. */
static volatile int bender_p2_recvfast_flag = -1;
static int bender_p2_recvfast_on(void) {
    int v = bender_p2_recvfast_flag;
    if (v < 0) {
        const char *e = getenv("BENDER_P2_RECVFAST");
        v = (NULL != e && 0 == strcmp(e, "0")) ? 0 : 1;
        bender_p2_recvfast_flag = v;
    }
    return v;
}

BENDER_CORE_FN(cfun_proc_recv,
              "(proc/recv &opt p)",
              "Take the next message from the calling process's own "
              "mailbox (P1.1: take-next only; selective receive lands in "
              "P1.2). With `p`, it must be the calling process (stealing "
              "from other mailboxes is an error). Suspends when empty.") {
    bender_arity(argc, 0, 1);
    BenderFiber *me = bender_vm.fiber;
    if (NULL == me) {
        bender_panic("proc/recv outside a process");
    }
    /* Phase 1 fast path: the P3.5 back-pointer IS the self identity —
     * one deref instead of an env table get per message (the 100k-agent
     * profile showed the lookup as ~40% of the recv side). */
    BenderProcess *me_proc = me->proc;
    Bender self;
    if (NULL != me_proc) {
        self = bender_wrap_abstract(me_proc);
    } else {
        if (NULL == me->env) {
            bender_panic("proc/recv outside a process");
        }
        self = bender_table_get(me->env, bender_ckeywordv("proc-self"));
        if (!(bender_checktype(self, BENDER_ABSTRACT) &&
                bender_abstract_type(bender_unwrap_abstract(self)) == &bender_proc_type)) {
            bender_panic("proc/recv outside a process");
        }
    }
    if (argc >= 1) {
        /* Own pid (tuple or handle): it must name the caller's pid. */
        BenderProcess *mine = (BenderProcess *) bender_unwrap_abstract(self);
        BenderProcess *ignored = NULL;
        if (bender_proc_target_pid(argv[0], &ignored) != mine->pid) {
            bender_panic("proc/recv reads only the caller's own mailbox");
        }
    }
    BenderProcess *proc = (BenderProcess *) bender_unwrap_abstract(self);
    if (bender_vm.coerce_error) {
        bender_panic("cannot proc/recv inside bender_call");
    }
    /* B6: first recv materializes the mailbox (an empty mailbox and
     * an unallocated one are behaviorally identical: no push site can
     * exist without the channel pointer, which only this, send, or
     * pid-of mint). */
    Bender item;
    if (bender_p2_mailbox_on()) {
        /* P2: the ring first (everything sent before a face existed), then
         * the threaded face if one was minted, else park in the ring. */
        if (bender_mb_pop(proc, &item)) {
            if (bender_p2_recvfast_on()) {
                bender_lane_probe_self()->recv_fast += 1;
                return item;
            }
            bender_lane_probe_self()->recv_ready_yields += 1;
            bender_schedule(bender_vm.root_fiber, item);
            bender_await();
        }
        if (NULL == proc->mbox) {
            bender_mb_park_reader(proc);
            bender_await();
        }
    }
    BenderChannel *mbox = bender_proc_ensure_mbox(proc);
    if (bender_channel_pop(mbox, &item, 0)) {
        if (bender_p2_recvfast_on()) {
            bender_lane_probe_self()->recv_fast += 1;
            return item;
        }
        bender_lane_probe_self()->recv_ready_yields += 1;
        bender_schedule(bender_vm.root_fiber, item);
    }
    bender_await();
}

BENDER_CORE_FN(cfun_proc_kill,
              "(proc/kill p reason)",
              "Untrappable kill: cancel the process fiber with `reason` "
              "(lands at the next resume/quantum boundary; monitors "
              "observe via the supervisor completion in P1.2). Dead "
              "processes are a silent no-op. Returns `p`. "
              "Milestone 2b: a remote pid tuple forwards [:kill serial "
              "reason] to the home lane's dispatcher, which applies the "
              "kill locally. A nil reason wedges the cancel path (the killed "
              "fiber never terminates), so a missing reason defaults to :kill.") {
    bender_arity(argc, 1, 2);
    Bender reason = (argc >= 2) ? argv[1] : bender_ckeywordv("kill");
    if (bender_checktype(reason, BENDER_NIL)) {
        reason = bender_ckeywordv("kill");
    }
    /* Locality is "the target lives on THIS VM's lane", not "node is 0":
     * a worker may kill a lane-0 proc through its tuple (P1 review H1).
     * Handles and our tuples go through the directory: a dead pid is a
     * no-op, a live one on this lane is killed here (a same-VM tuple is
     * refused, as kill needs the object), anything else becomes
     * [:kill serial reason] on its lane's ctl. A foreign tuple keeps the
     * legacy behaviour: node 0 is refused, another node forwards the op
     * through its carried channel. */
    {
        BenderProcess *local = NULL;
        uint64_t pid = bender_proc_target_pid(argv[0], &local);
        int is_tuple = bender_checktype(argv[0], BENDER_TUPLE);
        if (is_tuple && !bender_proc_is_pid_tuple(argv[0])) bender_panic("proc/kill: bad pid tuple");
        if (is_tuple && 0 == pid) {
            const Bender *tup = bender_unwrap_tuple(argv[0]);
            if (0 == (int64_t) bender_unwrap_number(tup[1]) || !bender_checktype(tup[3], BENDER_ABSTRACT)) {
                bender_panic("proc/kill needs a process object, not a local pid tuple");
            }
            bender_channel_push((BenderChannel *) bender_unwrap_abstract(tup[3]),
                                bender_proc_op3("kill", bender_unwrap_number(tup[2]), reason), 0);
            return argv[0];
        }
        if (is_tuple && (NULL != local || bender_pid_lane(pid) == bender_self_lane())) {
            bender_panic("proc/kill needs a process object, not a local pid tuple");
        }
        if (NULL == local && 0 != pid) {
            if (bender_proc_is_handle(argv[0])) {
                ((BenderProcess *) bender_unwrap_abstract(argv[0]))->remote_killed = 1;
            }
            int32_t lane = bender_pid_lane(pid);
            if (lane < 0) return argv[0];
            BenderProcess *here = (lane == bender_self_lane()) ? bender_lane_registry_get(pid) : NULL;
            if (NULL != here) {
                Bender hv[2];
                hv[0] = bender_wrap_abstract(here);
                hv[1] = reason;
                (void) cfun_proc_kill(2, hv);
                return argv[0];
            }
            BenderChannel *ctl = bender_pid_ctl_for(lane);
            if (NULL != ctl) {
                bender_channel_push(ctl, bender_proc_op3("kill", bender_pid_serial(pid), reason), 0);
            }
            return argv[0];
        }
    }
    BenderProcess *proc = bender_getproc(argv, 0);
    BenderFiber *fiber = proc->fiber;
    if (NULL != fiber && bender_fiber_can_resume(fiber)) {
        proc->killed = 1;
        bender_cancel(fiber, reason);
        /* P2: a recv-parked victim's ring record is stale now (the cancel
         * bumped its sched_id); drop it and its root right away. */
        if (NULL != proc->mailbox && proc->mailbox->reader == fiber) {
            uint32_t sid;
            (void) bender_mb_take_reader_p(proc, proc->mailbox, &sid);
        }
        /* P3.5c: retire the mailbox now (purge the victim's pendings —
         * it may be parked in recv — and go quiet so later sends drop
         * silently, Erlang parity). Both objects are listed-valid here
         * (mid-mutator, pre-sweep). */
        if (NULL != proc->mbox) {
            /* P3.5c hook, now real: if the victim is parked in recv on
             * its own mailbox, cancel the pending and land the kill
             * immediately (a parked fiber has no next resume). */
            /* `reason`, never argv[1]: with one argument argv[1] is past
             * the end of the argument array. */
            bender_channel_cancel_reader(proc->mbox, fiber, reason);
        }
    }
    return argv[0];
}
BENDER_CORE_FN(cfun_proc_alive_fast,
              "(proc/alive?-local p)",
              "Liveness without a round trip: a local proc is alive while its "
              "fiber can still resume; a handle or pid tuple is alive while "
              "its directory pid is live (the slot's generation moves on at "
              "death, on whatever lane the proc ran). proc/alive? is this.") {
    bender_fixarity(argc, 1);
    BenderProcess *local = NULL;
    uint64_t pid = bender_proc_target_pid(argv[0], &local);
    if (NULL != local) {
        return bender_wrap_boolean(NULL != local->fiber && bender_fiber_can_resume(local->fiber));
    }
    if (0 != pid) return bender_wrap_boolean(bender_pid_lane(pid) >= 0);
    /* A foreign tuple (not a directory pid): a remote node is not known
     * dead, a node-0 one is not known alive. */
    if (bender_proc_is_pid_tuple(argv[0])) {
        return bender_wrap_boolean(0 != (int64_t) bender_unwrap_number(bender_unwrap_tuple(argv[0])[1]));
    }
    BenderProcess *proc = bender_getproc(argv, 0);
    return bender_wrap_boolean(NULL != proc->fiber && bender_fiber_can_resume(proc->fiber));
}

/* Is `x` a [:pid node serial chan] tuple? Shared so a remote handle can be
 * treated as a handle rather than as an unknown type. */
static int bender_proc_is_pid_tuple(Bender x) {
    if (!bender_checktype(x, BENDER_TUPLE)) return 0;
    const Bender *tup = bender_unwrap_tuple(x);
    return 4 == bender_tuple_length(tup) &&
           bender_checktype(tup[0], BENDER_KEYWORD) &&
           bender_unwrap_keyword(tup[0]) == bender_unwrap_keyword(bender_ckeywordv("pid")) &&
           bender_checktype(tup[1], BENDER_NUMBER) &&
           bender_checktype(tup[2], BENDER_NUMBER) &&
           (bender_checktype(tup[3], BENDER_ABSTRACT) || bender_checktype(tup[3], BENDER_NIL));
}

BENDER_CORE_FN(cfun_proc_pid,
              "(proc/pid? x)",
              "True for a process handle of EITHER shape: a local core/proc\n"
              "object, or the [:pid lane serial chan] tuple that proc/spawn\n"
              "returns once lanes are active. Branch on this instead of the\n"
              "type; proc/pid, proc/serial and proc/alive? accept both.") {
    bender_fixarity(argc, 1);
    if (bender_checktype(argv[0], BENDER_ABSTRACT) &&
            bender_abstract_type(bender_unwrap_abstract(argv[0])) == &bender_proc_type) {
        return bender_wrap_true();
    }
    return bender_wrap_boolean(bender_proc_is_pid_tuple(argv[0]));
}

/* P1.3 pid interop: a proc's portable face is a [:pid node serial
 * mbox] tuple (same shape as tasklet pids). Sends resolve through
 * the carried channel (no registry needed); monitor/kill need the
 * object (C lists/fibers live there). Tasklet.ben stays untouched:
 * tasklets already resolve unknown pids via the carried channel. */
static BenderChannel *bender_proc_resolve_mbox(Bender x) {
    if (bender_checktype(x, BENDER_ABSTRACT) &&
            bender_abstract_type(bender_unwrap_abstract(x)) == &bender_proc_type) {
        BenderProcess *proc = (BenderProcess *) bender_unwrap_abstract(x);
        /* A remote handle has no mailbox HERE. Materializing one on this VM
         * would create a mailbox nobody reads: the message lands in a local
         * queue while the process waits on its home lane. send/try-send
         * intercept handles before this point and forward instead; anything
         * else that needs a mailbox must be called on the home lane. */
        if (proc->lane != 0) {
            bender_panicf("this operation needs the process's home lane "
                          "(lane %d); its mailbox lives there",
                          (int) proc->lane);
        }
        /* B6: lazy mbox — home-VM access only (see ensure helper). */
        return bender_proc_ensure_mbox(proc);
    }
    if (bender_checktype(x, BENDER_TUPLE)) {
        const Bender *tup = bender_unwrap_tuple(x);
        /* Keywords intern to unique pointers: pointer compare is exact. */
        if (4 == bender_tuple_length(tup) &&
                bender_checktype(tup[0], BENDER_KEYWORD) &&
                bender_unwrap_keyword(tup[0]) == bender_unwrap_keyword(bender_ckeywordv("pid")) &&
                bender_checktype(tup[3], BENDER_ABSTRACT)) {
            void *abst = bender_unwrap_abstract(tup[3]);
            /* Carried mailbox: isolated (proc pid) or any channel
             * (tasklet pid — caller owns the triple convention). */
            return (BenderChannel *) abst;
        }
    }
    bender_panic("expected a proc or [:pid node serial chan] pid");
}

BENDER_CORE_FN(cfun_proc_pid_of,
              "(proc/pid p)",
              "Deprecated: the process's pid tuple [:pid lane serial chan], "
              "with lane and serial as proc/lane and proc/serial report them "
              "(same shape as tasklet pids, passes tasklet/pid?). For a local "
              "proc chan is its mailbox; for a handle, its lane's control "
              "channel (nil once lanes stop). Sends through the tuple route "
              "by pid like the handle; monitor/kill need the object.") {
    bender_fixarity(argc, 1);
    if (bender_proc_is_pid_tuple(argv[0])) return argv[0];
    if (bender_proc_is_handle(argv[0])) {
        BenderProcess *hp = (BenderProcess *) bender_unwrap_abstract(argv[0]);
        if (hp->lane != 0) {
            BenderChannel *ctl = bender_pid_ctl_for(hp->lane);
            Bender htup[4];
            htup[0] = bender_ckeywordv("pid");
            htup[1] = bender_wrap_integer((int64_t) hp->lane);
            htup[2] = bender_wrap_number(bender_pid_serial(hp->pid));
            htup[3] = (NULL == ctl) ? bender_wrap_nil() : bender_wrap_abstract(ctl);
            return bender_wrap_tuple(bender_tuple_n(htup, 4));
        }
    }
    BenderProcess *proc = bender_getproc(argv, 0);
    return bender_proc_local_tuple(proc, 0);
}

BENDER_CORE_FN(cfun_proc_serial,
              "(proc/serial p)",
              "The process's serial: its directory pid's generation * 2^24 + "
              "slot, never reused in the life of the process (the N of the "
              "printed <pid L.N>, and slot 2 of its pid tuple). Accepts a "
              "proc, a handle or a pid tuple.") {
    bender_fixarity(argc, 1);
    if (bender_proc_is_pid_tuple(argv[0])) return bender_unwrap_tuple(argv[0])[2];
    if (bender_proc_is_handle(argv[0])) {
        return bender_wrap_number(bender_pid_serial(
                ((BenderProcess *) bender_unwrap_abstract(argv[0]))->pid));
    }
    BenderProcess *proc = bender_getproc(argv, 0);
    return bender_wrap_number(bender_pid_serial(proc->pid));
}

BENDER_CORE_FN(cfun_proc_stash,
              "(proc/stash p)",
              "P1.2: the process's selective-receive stash array (live "
              "object — scan/remove/push from Bender; the match loop in "
              "examples/proc.ben owns the discipline).") {
    bender_fixarity(argc, 1);
    BenderProcess *proc = bender_getproc(argv, 0);
    if (NULL == proc->stash) proc->stash = bender_array(0);
    return bender_wrap_array(proc->stash);
}

BENDER_CORE_FN(cfun_proc_sup_of,
              "(proc/sup-of p)",
              "P1.2: the process's completion (supervisor) channel. "
              "Reapers take completion events here; bodies never touch it.") {
    bender_fixarity(argc, 1);
    BenderProcess *proc = bender_getproc(argv, 0);
    return bender_wrap_abstract(proc->sup);
}

BENDER_CORE_FN(cfun_proc_monitor,
              "(proc/monitor watched watcher tag)",
              "P1.2: record that `watcher` wants [:down tag reason] when\n"
              "`watched` completes. `watcher` is a proc (same-lane) or,\n"
              "since P2.3, any channel (cross-lane monitor targets and\n"
              "same-lane channel taps — reapers give to channels, send\n"
              "to procs). Appends to the watched process's C monitor\n"
              "list. Late monitors (already done) must check proc/done?\n"
              "first — this just records. Returns `watcher`.\n\n"
              "Milestone 2b: when `watched` is a remote pid tuple, the\n"
              "monitor routes to the home lane's dispatcher as\n"
              "[:mon serial watcher tag]; a proxy proc on the home lane\n"
              "takes the watched proc's supervisor channel (same-VM\n"
              "only) and forwards [:down tag status value] to the\n"
              "watcher, whatever lane it lives on. Returns `watcher`.") {
    bender_fixarity(argc, 3);
    /* Milestone 2b: remote pid tuples are handled at the dispatcher
     * level (:proc-monitor op from procx/monitor-chan) -- registration
     * must happen on the watched proc's home lane, where the C
     * completion hook delivers. A pid tuple is refused outright: the
     * monitor list lives on the object (and tuples are deprecated, P1). */
    if (bender_checktype(argv[0], BENDER_TUPLE)) {
        bender_panic("proc/monitor needs a process object, not a pid tuple");
    }
    BenderProcess *watched = bender_getproc(argv, 0);
    if (0 != watched->lane && watched->lane == bender_self_lane()) {
        BenderProcess *obj = bender_lane_registry_get(watched->pid);
        if (NULL == obj) bender_panic("proc/monitor: the watched process is not alive on this lane");
        watched = obj;
    }
    /* A handle names a process whose completion event is delivered on its own
     * lane's VM. Registering locally would silently observe nothing: the
     * supervisor hook fires there, not here. Refuse, exactly as the old tuple
     * form did, so callers use procx/monitor-chan (which routes [:proc-monitor]
     * to the home lane). Silent no-op is worse than a loud error. */
    if (watched->lane != 0) {
        bender_panicf("proc/monitor needs the watched process's home VM (lane "
                      "%d); use monitor-chan to route cross-lane",
                      (int) watched->lane);
    }
    if (NULL == watched->monitors) watched->monitors = bender_array(0);
    bender_array_push(watched->monitors, argv[2]);
    bender_array_push(watched->monitors, argv[1]);
    return argv[1];
}

BENDER_CORE_FN(cfun_proc_monitors_of,
              "(proc/monitors-of p)",
              "P1.2: the flat [tag watcher] monitor array (live — reapers "
              "drain it, then clear it).") {
    bender_fixarity(argc, 1);
    BenderProcess *proc = bender_getproc(argv, 0);
    if (NULL == proc->monitors) proc->monitors = bender_array(0);
    return bender_wrap_array(proc->monitors);
}

BENDER_CORE_FN(cfun_proc_record_exit,
              "(proc/record-exit p reason)",
              "P1.2: mark the process done with `reason` (reapers call "
              "this once, right after taking the completion event).") {
    bender_fixarity(argc, 2);
    BenderProcess *proc = bender_getproc(argv, 0);
    proc->done = 1;
    proc->exit_reason = argv[1];
    return argv[0];
}

BENDER_CORE_FN(cfun_proc_done,
              "(proc/done? p)",
              "P1.2: true once the exit was recorded (late-monitor path).") {
    bender_fixarity(argc, 1);
    BenderProcess *proc = bender_getproc(argv, 0);
    return bender_wrap_boolean(proc->done);
}

/* B7.1 named process registry (erlang:register/2, whereis/1,
 * unregister/1). bender_vm.proc_registry is a lazily-allocated
 * keyword -> core/proc BenderTable, root-marked in gc.c alongside
 * top_dyns/profile_table and reset in vm.c's init/deinit (see those
 * sites for the full reasoning) -- no further GC plumbing needed
 * here; an ordinary BenderTable's own marking covers the registered
 * proc handles, so a live registration correctly keeps its process
 * reachable, and removing a stale entry (below) correctly releases
 * that reference.
 *
 * Known, bounded race: proc->done is set by the reaper path
 * (cfun_proc_record_exit, "right after taking the completion
 * event"), which can run strictly after the underlying fiber has
 * actually finished. There is no earlier authoritative signal
 * available without deeper scheduler plumbing. This means a name
 * can remain "in use" for a brief window after its process is
 * actually gone, but NEVER the other way around (whereis/register
 * never observes a name as free while its proc is still genuinely
 * alive) -- the lag leans in the safe direction, so proc->done is
 * used as-is rather than inventing an unverified workaround. */
static BenderTable *bender_proc_registry_table(void) {
    if (NULL == bender_vm.proc_registry) {
        bender_vm.proc_registry = bender_table(0);
    }
    return bender_vm.proc_registry;
}

BENDER_CORE_FN(cfun_proc_register,
              "(proc/register name proc)",
              "B7.1: register `proc` under keyword `name` for "
              "proc/whereis lookup. Panics if `name` is already "
              "registered to a process that is not proc/done? -- a "
              "live registration is never silently overwritten. If "
              "the previous holder of `name` has completed, the "
              "registration is replaced without requiring an "
              "explicit unregister first. Returns `proc`.") {
    bender_fixarity(argc, 2);
    if (!bender_checktype(argv[0], BENDER_KEYWORD)) {
        bender_panicf("proc/register name must be a keyword, got %v", argv[0]);
    }
    BenderProcess *proc = bender_getproc(argv, 1);
    BenderTable *reg = bender_proc_registry_table();
    Bender prev = bender_table_get(reg, argv[0]);
    if (bender_checktype(prev, BENDER_ABSTRACT) &&
            bender_abstract_type(bender_unwrap_abstract(prev)) == &bender_proc_type) {
        BenderProcess *prevproc = (BenderProcess *) bender_unwrap_abstract(prev);
        if (!prevproc->done) {
            bender_panicf("proc/register: name %v already registered to a live process",
                         argv[0]);
        }
    }
    bender_table_put(reg, argv[0], argv[1]);
    (void) proc;
    return argv[1];
}

BENDER_CORE_FN(cfun_proc_whereis,
              "(proc/whereis name)",
              "B7.1: look up the process registered under keyword "
              "`name`, or nil if unregistered. If the registered "
              "process has since completed, the stale entry is "
              "removed and nil is returned -- a caller never "
              "receives a handle to an already-finished process.") {
    bender_fixarity(argc, 1);
    if (!bender_checktype(argv[0], BENDER_KEYWORD)) {
        bender_panicf("proc/whereis name must be a keyword, got %v", argv[0]);
    }
    if (NULL == bender_vm.proc_registry) return bender_wrap_nil();
    Bender found = bender_table_get(bender_vm.proc_registry, argv[0]);
    if (bender_checktype(found, BENDER_NIL)) return bender_wrap_nil();
    BenderProcess *proc = (BenderProcess *) bender_unwrap_abstract(found);
    if (proc->done) {
        bender_table_remove(bender_vm.proc_registry, argv[0]);
        return bender_wrap_nil();
    }
    return found;
}

BENDER_CORE_FN(cfun_proc_unregister,
              "(proc/unregister name)",
              "B7.1: remove the registration under keyword `name`, "
              "if present. No-op, not an error, if nothing is "
              "registered under that name. Returns nil.") {
    bender_fixarity(argc, 1);
    if (!bender_checktype(argv[0], BENDER_KEYWORD)) {
        bender_panicf("proc/unregister name must be a keyword, got %v", argv[0]);
    }
    if (NULL != bender_vm.proc_registry) {
        bender_table_remove(bender_vm.proc_registry, argv[0]);
    }
    return bender_wrap_nil();
}

BENDER_CORE_FN(cfun_proc_exit_reason,
              "(proc/exit-reason p)",
              "P1.2: the recorded exit reason (:normal on clean exit).") {
    bender_fixarity(argc, 1);
    BenderProcess *proc = bender_getproc(argv, 0);
    return proc->exit_reason;
}

BENDER_CORE_FN(cfun_proc_trap_exit,
              "(proc/trap-exit p flag)",
              "P1.4: set the loop-process trap flag (read back with\n"
              "proc/trap?). Trapping loops observe linked peers' deaths\n"
              "as :down messages and survive; untrapped loops die with\n"
              "the reason. Kill (proc/kill) bypasses the flag. Returns `p`.") {
    bender_fixarity(argc, 2);
    BenderProcess *proc = bender_getproc(argv, 0);
    proc->trap_exit = bender_truthy(argv[1]) ? 1 : 0;
    return argv[0];
}

BENDER_CORE_FN(cfun_proc_trap,
              "(proc/trap? p)",
              "P1.4: the loop-process trap flag.") {
    bender_fixarity(argc, 1);
    BenderProcess *proc = bender_getproc(argv, 0);
    return bender_wrap_boolean(proc->trap_exit);
}

BENDER_CORE_FN(cfun_proc_killed,
              "(proc/killed? p)",
              "P1.4b: true once proc/kill armed this process (terminal; "
              "the dispatch loop re-raises handler errors while armed so "
              "kills of handler-wedged fibers cannot be trapped by the "
              "loop's own protect).") {
    bender_fixarity(argc, 1);
    BenderProcess *proc = bender_getproc(argv, 0);
    return bender_wrap_boolean(proc->killed);
}

static Bender bender_lane_unmarshal_entry_value(Bender b) {
    BenderBuffer *buf = bender_unwrap_buffer(b);
    return bender_unmarshal(buf->data, buf->count, BENDER_MARSHAL_UNSAFE, NULL, NULL);
}

BENDER_CORE_FN(cfun_proc_unmarshal_entry,
              "(proc/lane-unmarshal-entry buffer)",
              "INTERNAL lane-dispatcher protocol. Unmarshal one batched spawn "
              "entry's closure from BUFFER. The spawner marshals eagerly, at "
              "spawn time, because the marshal is what snapshots a closure's "
              "captured values -- deferring it to flush time would let the "
              "closure observe later values of anything the spawner mutates "
              "afterwards. The Bender-level `unmarshal` cannot be used here: "
              "it refuses threaded abstract pointers (a captured thread-chan "
              "is exactly that) because it has no unsafe flag, while the "
              "cross-lane channel path already marshals with "
              "BENDER_MARSHAL_UNSAFE for the same values. Not for general "
              "use: unmarshalling arbitrary bytecode is unsafe by "
              "construction, which is why the safe builtin refuses it.") {
    bender_fixarity(argc, 1);
    BenderBuffer *buf = bender_getbuffer(argv, 0);
    return bender_unmarshal(buf->data, buf->count, BENDER_MARSHAL_UNSAFE,
                            NULL, NULL);
}

/* ===== P2 C lane inbox ===============================================
 * gmp-scheduler-design.md section 4.4 / P2, p2-handoff.md section 3. Each
 * lane's control channel used to be read by the Bender dispatcher fiber
 * proc/lane-worker: every routed spawn and every cross-lane message was
 * decoded on that fiber's heap, so the dispatcher piled up garbage and paid
 * scoped minors over a growing live set (one of 933 ms at 1M,
 * bench/results/code-cache-e79472dd/attribution/stall/), and each
 * [:proc-fwd] was decoded there and then marshalled again into the mailbox.
 *
 * Now the lane loop drains the ctl itself, between tasks, with no fiber
 * running (bender_loop1 top and the fairness tick):
 *   - the ctl stays the one FIFO queue: per-sender FIFO, spawn-before-
 *     message (invariant 5), the code cache (invariant 1: only the owning
 *     lane pops), batching and spawn-write backpressure are unchanged;
 *   - a push that buffers an item posts the lane one wakeup per drain
 *     cycle (drain_signal), through the P2 event queue;
 *   - decodes are host births (owner-0 pages, no fiber heap), so no fiber
 *     accumulates them and no scoped minor ever walks them; a forwarded
 *     message is a fresh private copy and goes into the mailbox as is;
 *   - [:spawn], [:spawn-batch], [:proc-fwd]/[:deliver] and [:kill] run here
 *     under C error guards (invariant 3: no Bender try around them);
 *   - [:stop]: on a worker lane, wake every live proc of the VM with
 *     :lane-stop (never on lane 0), then detach and let the worker exit;
 *   - [:proc-monitor] and [:alive-query] go to the Bender side
 *     (proc/lane-worker keeps them), whose reaper fibers need ev/take.
 * A cross-lane delivery never blocks the lane: it is enqueued past the
 * mailbox limit rather than parking (the dispatcher used to park the whole
 * lane on one full mailbox). BENDER_P2_INBOX=0 (read once) keeps the
 * Bender dispatcher. */
static volatile int bender_p2_inbox_flag = -1;
static int bender_p2_inbox_on(void) {
    int v = bender_p2_inbox_flag;
    if (v < 0) {
        const char *e = getenv("BENDER_P2_INBOX");
        v = (NULL != e && 0 == strcmp(e, "0")) ? 0 : 1;
        bender_p2_inbox_flag = v;
    }
    return v;
}

/* The attachment being drained (the "current" one). A VM normally drains
 * one ctl, but lane 0 can hold two for a moment: proc/lanes-stop queues
 * :stop on the old lane-0 ctl, and a lanes-start right after it (same fiber,
 * no loop turn yet) attaches the new one while the old still has its :stop
 * (and possibly late deliveries) to process. */
static BENDER_THREAD_LOCAL BenderChannel *bender_inbox_ctl = NULL;
static BENDER_THREAD_LOCAL BenderChannel *bender_inbox_rare = NULL;
static BENDER_THREAD_LOCAL int32_t bender_inbox_lane = 0;
static BENDER_THREAD_LOCAL int bender_inbox_draining = 0;
#define BENDER_INBOX_SLOTS 4
typedef struct {
    BenderChannel *ctl;
    BenderChannel *rare;
    int32_t lane;
    BenderTable *env;
} BenderInboxSlot;
/* Lane-0 inbox slots (BENDER_INBOX_SLOTS_GROW, default on, read once). The
 * main VM attaches one slot per lanes-start, and an old slot goes only when
 * a drain processes its [:stop] -- which needs a loop turn. With a fixed
 * table of 4, a fifth start/stop cycle without an await made the attach
 * panic and left lane 0 without a dispatcher
 * (test/suite-p2-lane0-inbox-slots.ben). The table now grows; it is only
 * resized by an attach, which runs on a fiber, never inside a drain. */
static BENDER_THREAD_LOCAL int bender_inbox_nslots = 0;
static BENDER_THREAD_LOCAL BenderInboxSlot bender_inbox_slots_fixed[BENDER_INBOX_SLOTS];
static BENDER_THREAD_LOCAL BenderInboxSlot *bender_inbox_slots = NULL;
static BENDER_THREAD_LOCAL int bender_inbox_slots_cap = 0;
static int bender_inbox_slots_grow_on(void) {
    static volatile int on = -1;
    if (on < 0) {
        const char *v = getenv("BENDER_INBOX_SLOTS_GROW");
        on = !(v && v[0] == '0' && v[1] == 0);
    }
    return on;
}
static int bender_inbox_slot_reserve(void) {
    if (NULL == bender_inbox_slots) {
        bender_inbox_slots = bender_inbox_slots_fixed;
        bender_inbox_slots_cap = BENDER_INBOX_SLOTS;
    }
    if (bender_inbox_nslots < bender_inbox_slots_cap) return 1;
    if (!bender_inbox_slots_grow_on()) return 0;
    int cap = bender_inbox_slots_cap * 2;
    BenderInboxSlot *grown = bender_malloc(sizeof(BenderInboxSlot) * (size_t) cap);
    if (NULL == grown) BENDER_OUT_OF_MEMORY;
    memcpy(grown, bender_inbox_slots, sizeof(BenderInboxSlot) * (size_t) bender_inbox_nslots);
    if (bender_inbox_slots != bender_inbox_slots_fixed) bender_free(bender_inbox_slots);
    bender_inbox_slots = grown;
    bender_inbox_slots_cap = cap;
    return 1;
}

static int bender_inbox_op_is(Bender op, const char *name) {
    return bender_checktype(op, BENDER_KEYWORD) &&
           bender_unwrap_keyword(op) == bender_unwrap_keyword(bender_ckeywordv(name));
}

/* Deliver a freshly decoded cross-lane message to a live local proc. */
static void bender_inbox_deliver(BenderProcess *p, Bender msg) {
    if (NULL == p || (NULL != p->fiber && !bender_fiber_can_resume(p->fiber))) return;
    if (bender_p2_mailbox_on() && NULL == p->mbox) {
        (void) bender_mb_send_ex(p, msg, BENDER_MB_FORCE, 1);
    } else {
        /* A face exists: buffer past its limit (mode 2), never park. */
        (void) bender_channel_push(bender_proc_ensure_mbox(p), msg, 2);
    }
}

/* Procs built by the current drain pass (see bender_inbox_build_bound_on). */
static BENDER_THREAD_LOCAL int32_t bender_inbox_built = 0;

static void bender_inbox_spawn(Bender serial, Bender cap, Bender entry, Bender origin, int has_origin) {
    bender_inbox_built++;
    Bender argv[4];
    argv[0] = serial;
    argv[1] = bender_checktype(cap, BENDER_NUMBER) ? cap : bender_wrap_number(64);
    argv[2] = entry;
    argv[3] = origin;
    (void) cfun_proc_lane_spawn(has_origin ? 4 : 3, argv);
}

/* :stop. Worker lanes wake every live proc of this VM (a child spawned by
 * a lane proc is never registered; left parked it would pin the lane);
 * lane 0's procs outlive the pool and never get :lane-stop as data. */
/* The :stop wake runs in chunks, one per drain, so the woken procs run (and
 * complete) between chunks the way they did between the Bender
 * dispatcher's quantum yields. Waking all of a lane's parked procs in one go
 * queued them all at once, and every completion minor then walked that whole
 * run queue (bender_ev_mark_shallow): O(N^2) for N parked procs (160K per
 * lane missed the lanes-stop join grace). The drain reads no further ctl
 * items while a stop is in progress, as the dispatcher stopped reading at
 * :stop. */
#define BENDER_INBOX_STOP_CHUNK 256
static BENDER_THREAD_LOCAL BenderArray *bender_inbox_stop_locals = NULL;
static BENDER_THREAD_LOCAL int32_t bender_inbox_stop_next = 0;
static BENDER_THREAD_LOCAL BenderChannel *bender_inbox_stop_ctl = NULL;
static BENDER_THREAD_LOCAL uint64_t bender_inbox_stop_last_ns = 0;

static void bender_inbox_stop_finish(void) {
    BenderChannel *ctl = bender_inbox_ctl;
    BenderChannel *rare = bender_inbox_rare;
    bender_inbox_ctl = NULL;
    bender_inbox_rare = NULL;
    bender_inbox_env = NULL;
    bender_channel_set_drainer(ctl, NULL);
    Bender tup[1];
    tup[0] = bender_ckeywordv("stop");
    (void) bender_channel_push(rare, bender_wrap_tuple(bender_tuple_n(tup, 1)), 2);
    bender_gcunroot(bender_wrap_abstract(rare));
    bender_gcunroot(bender_wrap_abstract(ctl));
}

/* One chunk of :lane-stop wakes; finishes the stop after the last one.
 * Returns 1 while wakes remain. */
extern int32_t bender_ev_runq_count(void);
static int bender_inbox_stop_step(int32_t limit) {
    BenderArray *arr = bender_inbox_stop_locals;
    {
        BenderLaneProbe *pr = bender_lane_probe_self();
        double q = (double) bender_ev_runq_count();
        pr->stop_steps += 1;
        pr->stop_runq_sum += q;
        if (q > pr->stop_runq_max) pr->stop_runq_max = q;
    }
    int32_t end = bender_inbox_stop_next + limit;
    if (end > arr->count) end = arr->count;
    for (int32_t i = bender_inbox_stop_next; i < end; i++) {
        BenderProcess *p = (BenderProcess *) bender_unwrap_abstract(arr->data[i]);
        (void) bender_proc_send_pid(p->pid, p, NULL, bender_ckeywordv("lane-stop"), 1);
    }
    bender_inbox_stop_next = end;
    if (end < arr->count) {
        BenderEVGenericMessage m;
        memset(&m, 0, sizeof(m));
        bender_ev_post_internal(&bender_vm, NULL, m);
        return 1;
    }
    bender_gcunroot(bender_wrap_array(arr));
    bender_inbox_stop_locals = NULL;
    bender_inbox_stop_ctl = NULL;
    bender_lane_probe_self()->stop_end_ns = (double) bender_probe_now_ns();
    bender_inbox_stop_finish();
    return 0;
}

/* Probe snapshot at the start of a worker lane's :stop, so the stop window's
 * counter deltas can be reported at thread exit (BENDER_STOP_TRACE=1). */
static BenderLaneProbe bender_lane_probe_stop0[BENDER_LANE_PROBE_SLOTS];

/* Diagnostic: one stderr line per worker lane at thread exit with the stop
 * window (begin -> wake finish -> exit, ms) and counter deltas since :stop. */
static void bender_lane_stop_trace(int32_t lane) {
    if (lane <= 0 || lane >= BENDER_LANE_PROBE_SLOTS) return;
    BenderLaneProbe *pr = &bender_lane_probes[lane];
    pr->exit_ns = (double) bender_probe_now_ns();
    const char *e = getenv("BENDER_STOP_TRACE");
    if (NULL == e || 0 == strcmp(e, "0")) return;
    const BenderLaneProbe *s = &bender_lane_probe_stop0[lane];
    double b = pr->stop_begin_ns;
    fprintf(stderr,
            "stop-trace lane=%d wake_ms=%.1f exit_ms=%.1f steps=%.0f runq_avg=%.0f runq_max=%.0f "
            "fair_ticks=%.0f runq_max_all=%.0f tasks=%.0f done=%.0f "
            "cm_work=%.0f cm_nothing=%.0f cm_global=%.0f cm_ms_work=%.1f cm_ms_nothing=%.1f "
            "gminor=%.0f gminor_ms=%.1f major=%.0f major_ms=%.1f sm=%.0f sm_ms=%.1f\n",
            (int) lane,
            b > 0 ? (pr->stop_end_ns - b) / 1e6 : -1.0,
            b > 0 ? (pr->exit_ns - b) / 1e6 : -1.0,
            pr->stop_steps, pr->stop_steps > 0 ? pr->stop_runq_sum / pr->stop_steps : 0.0,
            pr->stop_runq_max,
            pr->fair_ticks - s->fair_ticks, pr->runq_max,
            pr->tasks_run - s->tasks_run, pr->procs_done - s->procs_done,
            pr->cm_work - s->cm_work, pr->cm_nothing - s->cm_nothing, pr->cm_global - s->cm_global,
            (pr->cm_ns_work - s->cm_ns_work) / 1e6, (pr->cm_ns_nothing - s->cm_ns_nothing) / 1e6,
            pr->gminor - s->gminor, (pr->gminor_ns - s->gminor_ns) / 1e6,
            pr->major - s->major, (pr->major_ns - s->major_ns) / 1e6,
            (pr->sm_proc + pr->sm_other) - (s->sm_proc + s->sm_other),
            ((pr->sm_proc_ns + pr->sm_other_ns) - (s->sm_proc_ns + s->sm_other_ns)) / 1e6);
}

static void bender_inbox_stop(void) {
    if (bender_inbox_lane > 0) {
        {
            BenderLaneProbe *pr = bender_lane_probe_self();
            pr->stop_begin_ns = (double) bender_probe_now_ns();
            int32_t li = bender_inbox_lane;
            if (li < BENDER_LANE_PROBE_SLOTS) bender_lane_probe_stop0[li] = *pr;
        }
        Bender locals = cfun_proc_lane_locals(0, NULL);
        bender_gcroot(locals);
        bender_inbox_stop_locals = bender_unwrap_array(locals);
        bender_inbox_stop_next = 0;
        bender_inbox_stop_ctl = bender_inbox_ctl;
        bender_inbox_stop_last_ns = bender_probe_now_ns();
        (void) bender_inbox_stop_step(BENDER_INBOX_STOP_CHUNK);
        return;
    }
    bender_inbox_stop_finish();
}

/* Rare-op guard (BENDER_INBOX_RARE_GUARD, default on, read once). The Bender
 * side of proc/lane-worker answers :proc-monitor and :alive-query with
 * ev/give, outside any error guard (invariant 3 forbids a Bender try
 * there). A reply target that is not a channel -- a proc handle as the
 * watcher of a monitor on a dead serial, an alive-query reply of 42 --
 * panicked the dispatcher fiber; an idle lane's thread then exited with
 * its ctl still published and itself as drainer, so the next push posted a
 * wakeup into freed thread state (test/suite-p2-rare-op-guard.ben). Such
 * ops are now dropped here with a message: a monitor needs a numeric
 * serial and a channel, proc handle or pid tuple watcher; an alive-query
 * needs a numeric serial and a nil or channel reply. */
static int bender_rare_guard_on(void) {
    static volatile int on = -1;
    if (on < 0) {
        const char *v = getenv("BENDER_INBOX_RARE_GUARD");
        on = !(v && v[0] == '0' && v[1] == 0);
    }
    return on;
}

static int bender_is_channel_value(Bender x) {
    return bender_checktype(x, BENDER_ABSTRACT) &&
           bender_abstract_type(bender_unwrap_abstract(x)) == &bender_channel_type;
}

static int bender_inbox_rare_valid(Bender op, int32_t len, Bender serial, Bender watcher, Bender reply) {
    if (bender_inbox_op_is(op, "proc-monitor")) {
        if (len < 4 || !bender_checktype(serial, BENDER_NUMBER)) return 0;
        return bender_is_channel_value(watcher) || bender_proc_is_handle(watcher) ||
               bender_proc_is_pid_tuple(watcher);
    }
    if (bender_inbox_op_is(op, "alive-query")) {
        if (len < 2 || !bender_checktype(serial, BENDER_NUMBER)) return 0;
        return bender_checktype(reply, BENDER_NIL) || bender_is_channel_value(reply);
    }
    return 1;
}

static int bender_inbox_debug_panic_on(void) {
    static volatile int on = -1;
    if (on < 0) {
        const char *v = getenv("BENDER_INBOX_DEBUG_PANIC");
        on = (NULL != v && 0 == strcmp(v, "1"));
    }
    return on;
}

static void bender_inbox_dispatch(Bender msg) {
    if (!bender_checktype(msg, BENDER_TUPLE)) return;
    const Bender *tup = bender_unwrap_tuple(msg);
    int32_t len = bender_tuple_length(tup);
    if (len < 1) return;
    Bender op = tup[0];
    Bender nil = bender_wrap_nil();
    Bender a1 = len > 1 ? tup[1] : nil;
    Bender a2 = len > 2 ? tup[2] : nil;
    Bender a3 = len > 3 ? tup[3] : nil;
    if (bender_inbox_op_is(op, "proc-fwd") || bender_inbox_op_is(op, "deliver")) {
        bender_inbox_deliver(bender_lane_lookup_serial(a1), a2);
    } else if (bender_inbox_op_is(op, "proc-fwd-self")) {
        /* A counted self-forward (bender_proc_send_self_fwd): uncount it
         * first, so the delivery below and any send it causes see the
         * count of what is still queued. */
        if (bender_checktype(a1, BENDER_NUMBER)) bender_sf_dec((uint64_t) bender_unwrap_number(a1));
        bender_inbox_deliver(bender_lane_lookup_serial(a1), a2);
    } else if (bender_inbox_op_is(op, "spawn")) {
        bender_inbox_spawn(a1, a2, a3, len > 4 ? tup[4] : nil, len > 4);
    } else if (bender_inbox_op_is(op, "spawn-batch")) {
        if (!bender_checktype(a3, BENDER_TUPLE) && !bender_checktype(a3, BENDER_ARRAY)) return;
        const Bender *entries = NULL;
        int32_t n = 0;
        bender_indexed_view(a3, &entries, &n);
        for (int32_t i = 0; i < n; i++) {
            if (!bender_checktype(entries[i], BENDER_TUPLE)) continue;
            const Bender *e = bender_unwrap_tuple(entries[i]);
            int32_t el = bender_tuple_length(e);
            if (el < 4) continue;
            bender_inbox_spawn(e[1], e[2], e[3], el > 4 ? e[4] : nil, el > 4);
        }
    } else if (bender_inbox_op_is(op, "kill")) {
        BenderProcess *p = bender_lane_lookup_serial(a1);
        if (NULL != p) {
            Bender kv[2];
            kv[0] = bender_wrap_abstract(p);
            kv[1] = a2;
            (void) cfun_proc_kill(2, kv);
        }
    } else if (bender_inbox_op_is(op, "debug-panic") && bender_inbox_debug_panic_on()) {
        /* Fault injection for tests (BENDER_INBOX_DEBUG_PANIC=1): an op
         * that roots a value of its own and then panics mid-dispatch. */
        bender_gcroot(a1);
        bender_panicv(a2);
    } else if (bender_inbox_op_is(op, "stop")) {
        bender_inbox_stop();
    } else if (bender_inbox_op_is(op, "overflow") || bender_inbox_op_is(op, "pull")) {
        /* :steal is refused (P0.6): nothing to pull. */
    } else {
        /* :proc-monitor, :alive-query, anything else: the Bender side. */
        if (bender_rare_guard_on() && !bender_inbox_rare_valid(op, len, a1, a3, a2)) {
            bender_eprintf("lane %d: dropped malformed op %v\n", (int) bender_inbox_lane, msg);
            return;
        }
        (void) bender_channel_push(bender_inbox_rare, msg, 2);
    }
}

static void bender_inbox_maybe_collect(void);

/* P2 inbox wakeup fix (BENDER_P2_INBOX_RECHECK, default on). A push posts a
 * wakeup only when the ctl's drain_signal flips 0 -> 1, and the drain clears
 * the flag when it starts. Any poll consumes that event: one from inside a
 * running task (the spawn loop's bender_loop1_poll_now, which cannot drain
 * with a fiber running) leaves the flag at 1 with no event pending, so every
 * later push stays silent and the VM sleeps on a non-empty ctl -- until an
 * unrelated wakeup, which on the main VM is the 50 ms root-fiber poll bound
 * (lanes-comms fan-out: ~10 of 2000 messages 51 ms late, 132K -> 31K
 * msgs/s). Fix: right before a wait that may block, bender_loop1 drains any
 * inbox whose flag is still set (bender_proc_inbox_pending, one atomic load
 * per slot). The drain clears the flag before popping, so after it the flag
 * is 0 with the ctl empty, and any later push flips it and posts a wakeup
 * the wait will see. A flag of 0 already means exactly that, so the common
 * case costs no lock.
 *
 * BENDER_P2_INBOX_RECHECK=0 is a debug-only switch, for reproducing the
 * lost wakeup: the main VM then falls back on its 50 ms root-fiber poll
 * bound, but a worker lane has no such bound and can sleep on a non-empty
 * ctl until some unrelated event arrives (unbounded). Do not run with it. */
int bender_p2_inbox_recheck_on(void) {
    static int on = -1;
    if (on < 0) {
        const char *v = getenv("BENDER_P2_INBOX_RECHECK");
        on = !(v && v[0] == '0' && v[1] == 0);
    }
    return on;
}

/* :stop wake pacing (BENDER_INBOX_STOP_PACE, default on, read once). The
 * wake step ran on every drain, and the fairness tick drains once per ms
 * however deep the run queue already is: once woken procs took more than
 * ~4 us each, every tick added a chunk faster than the lane completed one,
 * every working completion minor walked the growing queue
 * (bender_ev_mark_shallow), tasks slowed further, and the stop went O(N^2)
 * -- the 1M density gate's shutdown took ~60 s instead of ~6 s with ~180K
 * tasks queued per lane (test/suite-p2-stop-pace.ben, p2-handoff.md
 * section 6). Now a step runs only while fewer than a chunk of tasks are
 * queued. After BENDER_INBOX_STOP_MAX_DEFER_NS without a step, a busy queue
 * admits just ONE notification, not another chunk: slow finite work must not
 * accumulate chunks every 10 ms. A queue that never drains still eventually
 * attempts every notification (at most one per 10 ms opportunity), without
 * canceling stragglers or changing the bounded join/detach policy. This is a
 * rate limit, not a universal run-queue bound; a permanently busy lane can
 * take roughly N * 10 ms or longer to notify N remaining procs. A skipped
 * step posts a self-wakeup so the loop cannot sleep with wakes pending. */
#define BENDER_INBOX_STOP_MAX_DEFER_NS 10000000ull
static int bender_inbox_stop_pace_on(void) {
    static volatile int on = -1;
    if (on < 0) {
        const char *v = getenv("BENDER_INBOX_STOP_PACE");
        on = !(v && v[0] == '0' && v[1] == 0);
    }
    return on;
}

/* A failed inbox op's roots (BENDER_INBOX_ROOT_FIX, default on, read once).
 * An op that panicked left its gcroot(msg) behind, plus whatever roots it
 * had taken inside dispatch (a construction's temporaries): one leaked root
 * per bad op, each pinning its message, and a longer linear scan for every
 * later bender_gcunroot (test/suite-p2-inbox-root-leak.ben). gcunroot
 * swap-removes by moving the LAST root into the hole, so roots older than
 * the op never move above roots0: everything at or above roots0 was taken
 * by this op and is dropped. A root an older unroot moved below roots0 is
 * missed (rare: only if the op itself unrooted an older root), as is msg
 * then, which is removed by value. A :stop wake that this op started keeps
 * its locals array rooted. */
static int bender_inbox_root_fix_on(void) {
    static volatile int on = -1;
    if (on < 0) {
        const char *v = getenv("BENDER_INBOX_ROOT_FIX");
        on = !(v && v[0] == '0' && v[1] == 0);
    }
    return on;
}

static void bender_inbox_unroot_failed(size_t roots0, Bender msg, BenderArray *stop0) {
    if (bender_vm.root_count > roots0) {
        bender_vm.root_count = roots0;
    } else if (bender_vm.root_count < roots0 && !bender_checktype(msg, BENDER_NIL)) {
        (void) bender_gcunroot(msg);
    }
    if (NULL != bender_inbox_stop_locals && bender_inbox_stop_locals != stop0) {
        bender_gcroot(bender_wrap_array(bender_inbox_stop_locals));
    }
}

/* Drain build bound (BENDER_INBOX_BUILD_BOUND, default on, read once). The
 * drain budget counts ctl ops, and with BENDER_SPAWN_BATCH=64 one op is a
 * [:spawn-batch] of 64 spawns: one drain could build 4096 x 64 procs and
 * queue them all before any ran, and every completion minor walks the run
 * queue (bender_ev_mark_shallow). A drain now also stops once it has built
 * BENDER_INBOX_BUILD_MAX procs (a batch in progress finishes), and a drain
 * that finds that many tasks already queued waits for them to run while the
 * queue keeps shrinking; after BENDER_INBOX_STOP_MAX_DEFER_NS without
 * progress it drains anyway with a small build budget, so deliveries and
 * :stop on the same ctl still move (test/suite-p2-drain-build-bound.ben). */
#define BENDER_INBOX_BUILD_MAX 4096
#define BENDER_INBOX_BUILD_SLOW 256
static BENDER_THREAD_LOCAL uint64_t bender_inbox_gate_since_ns = 0;
static BENDER_THREAD_LOCAL int32_t bender_inbox_gate_low = 0;
static int bender_inbox_build_bound_on(void) {
    static volatile int on = -1;
    if (on < 0) {
        const char *v = getenv("BENDER_INBOX_BUILD_BOUND");
        on = !(v && v[0] == '0' && v[1] == 0);
    }
    return on;
}

static void bender_proc_inbox_drain_one(void) {
    BenderChannel *ctl = bender_inbox_ctl;
    if (NULL != bender_inbox_stop_ctl && ctl == bender_inbox_stop_ctl) {
        int32_t limit = BENDER_INBOX_STOP_CHUNK;
        if (bender_inbox_stop_pace_on() && bender_inbox_stop_next > 0 &&
                bender_ev_runq_count() >= BENDER_INBOX_STOP_CHUNK) {
            uint64_t now = bender_probe_now_ns();
            if (now - bender_inbox_stop_last_ns < BENDER_INBOX_STOP_MAX_DEFER_NS) {
                BenderEVGenericMessage m;
                memset(&m, 0, sizeof(m));
                bender_ev_post_internal(&bender_vm, NULL, m);
                return;
            }
            /* Preserve eventual notification even if tasks never finish, but
             * do not add another whole chunk to an already busy queue. */
            limit = 1;
        }
        bender_inbox_stop_last_ns = bender_probe_now_ns();
        (void) bender_inbox_stop_step(limit);
        return;
    }
    int bound = bender_inbox_build_bound_on();
    int32_t build_max = BENDER_INBOX_BUILD_MAX;
    if (bound) {
        int32_t q = bender_ev_runq_count();
        if (q >= BENDER_INBOX_BUILD_MAX) {
            /* Enough built and not yet run: let the run queue drain first.
             * While it shrinks, keep waiting; once it has not shrunk for
             * BENDER_INBOX_STOP_MAX_DEFER_NS (long-running tasks), drain
             * anyway so deliveries and :stop on this ctl move, building at
             * most BENDER_INBOX_BUILD_SLOW procs. */
            uint64_t now = bender_probe_now_ns();
            if (0 == bender_inbox_gate_since_ns || q < bender_inbox_gate_low) {
                bender_inbox_gate_since_ns = now;
                bender_inbox_gate_low = q;
            }
            if (now - bender_inbox_gate_since_ns < BENDER_INBOX_STOP_MAX_DEFER_NS) {
                BenderEVGenericMessage m;
                memset(&m, 0, sizeof(m));
                bender_ev_post_internal(&bender_vm, NULL, m);
                return;
            }
            build_max = BENDER_INBOX_BUILD_SLOW;
            bender_inbox_gate_since_ns = now;
        } else {
            bender_inbox_gate_since_ns = 0;
        }
    }
    bender_inbox_built = 0;
    bender_channel_drain_begin(ctl);
    int n;
    for (n = 0; n < 4096 && NULL != bender_inbox_ctl && ctl != bender_inbox_stop_ctl &&
            (!bound || bender_inbox_built < build_max); n++) {
        Bender msg = bender_wrap_nil();
        int got = 0;
        /* Roots before this op, and whether a :stop wake was already
         * running (its locals array is the one root an op keeps). */
        size_t roots0 = bender_vm.root_count;
        BenderArray *stop0 = bender_inbox_stop_locals;
        BenderTryState ts;
        BenderSignal sig = bender_try(&ts);
        if (!sig) {
            got = bender_channel_pop(ctl, &msg, 2);
            if (got) {
                bender_gcroot(msg);
                bender_inbox_dispatch(msg);
                bender_gcunroot(msg);
            }
            bender_restore(&ts);
        } else {
            bender_restore(&ts);
            bender_eprintf("lane %d: inbox op failed: %v\n", (int) bender_inbox_lane, ts.payload);
            got = 1;
            if (bender_inbox_root_fix_on()) bender_inbox_unroot_failed(roots0, msg, stop0);
        }
        if (!got) break;
        if (255 == (n & 255)) bender_inbox_maybe_collect();
    }
    if ((n >= 4096 || (bound && bender_inbox_built >= build_max)) &&
            NULL != bender_inbox_ctl && ctl != bender_inbox_stop_ctl) {
        /* Budget spent with items left: keep this VM from sleeping on them. */
        BenderEVGenericMessage m;
        memset(&m, 0, sizeof(m));
        bender_ev_post_internal(&bender_vm, NULL, m);
    }
}

/* Collection checks for the inbox's own allocation. The drain decodes and
 * builds procs with no fiber running, so nothing it allocates passes through
 * vm.c maybe_collect -- which runs only at a running fiber's instruction
 * boundaries -- and a lane that builds procs faster than they run never
 * reached a major: rss-flat grew to 820 MB at 400K short-lived procs. (The
 * Bender dispatcher's own allocation used to trip those checks, and its
 * scoped minors also freed the proc fibers it had allocated.) So the drain
 * runs maybe_collect's two global tests itself, unchanged: the major test,
 * then the global-minor test. Same policy, same thresholds; only the call
 * site is new. Called every 256 ops and at the end of a drain. */
static void bender_inbox_maybe_collect(void) {
    if (bender_vm.gc_suspend) return; BENDER_PRESSURE_SAFE("inbox");
    if (bender_vm.next_collection >= bender_vm.gc_interval
            + bender_vm.gc_major_live_blocks * 1024) {
        bender_collect();
    } else if (bender_vm.gc_young_bytes >= bender_vm.gc_minor_threshold
               + (size_t) bender_vm.block_count * 256) {
        bender_collect_minor();
    }
}

/* VM teardown (ev.c bender_ev_deinit_common): a VM that exits while still
 * attached as some ctl's drainer -- its dispatcher fiber died, or it never
 * got to :stop -- detaches from every inbox first, under each ctl's lock,
 * so no later push posts a wakeup into this VM's freed state. Pushes after
 * this only queue. Part of the rare-op guard (BENDER_INBOX_RARE_GUARD). */
void bender_proc_inbox_detach_all(void) {
    if (!bender_rare_guard_on()) return;
    for (int i = 0; i < bender_inbox_nslots; i++) {
        if (NULL != bender_inbox_slots[i].ctl) bender_channel_set_drainer(bender_inbox_slots[i].ctl, NULL);
    }
    bender_inbox_nslots = 0;
    bender_inbox_ctl = NULL;
    bender_inbox_rare = NULL;
    bender_inbox_env = NULL;
    bender_inbox_stop_ctl = NULL;
    bender_inbox_stop_locals = NULL;
}

/* Pre-sleep test for bender_loop1: does any attached inbox have a wakeup
 * that may have been consumed without a drain? One atomic load per slot. */
/* AI-authored hook for the uncontested quantum refill (quantum_refill.c):
 * with any inbox attached, every turn drains (and may collect). */
int bender_proc_inbox_attached(void) {
    return 0 != bender_inbox_nslots;
}

int bender_proc_inbox_pending(void) {
    for (int i = 0; i < bender_inbox_nslots; i++)
        if (bender_channel_drain_pending(bender_inbox_slots[i].ctl)) return 1;
    return 0;
}

void bender_proc_inbox_drain(void) {
    if (0 == bender_inbox_nslots || bender_inbox_draining || NULL != bender_vm.fiber) return;
    bender_inbox_draining = 1;
    for (int i = 0; i < bender_inbox_nslots; ) {
        BenderInboxSlot *sl = &bender_inbox_slots[i];
        bender_inbox_ctl = sl->ctl;
        bender_inbox_rare = sl->rare;
        bender_inbox_lane = sl->lane;
        bender_inbox_env = sl->env;
        bender_proc_inbox_drain_one();
        if (NULL == bender_inbox_ctl) {
            /* Detached at :stop: drop the slot. */
            for (int j = i + 1; j < bender_inbox_nslots; j++) bender_inbox_slots[j - 1] = bender_inbox_slots[j];
            bender_inbox_nslots--;
        } else {
            i++;
        }
    }
    bender_inbox_ctl = NULL;
    bender_inbox_rare = NULL;
    bender_inbox_maybe_collect();
    bender_lane_probe_self()->gc_roots = (double) bender_vm.root_count;
    /* Spawns built outside a drain (none today) see the newest lane env. */
    bender_inbox_env = (bender_inbox_nslots > 0) ? bender_inbox_slots[bender_inbox_nslots - 1].env : NULL;
    bender_inbox_draining = 0;
}

BENDER_CORE_FN(cfun_proc_lane_inbox_attach,
              "(proc/lane-inbox-attach ctl lane-id)",
              "Internal (proc/lane-worker): make this VM's loop drain the lane "
              "control channel `ctl` in C (P2 C lane inbox). Returns the "
              "channel on which the ops that need Bender arrive (remote "
              "monitors, liveness queries, and [:stop] last), or nil when "
              "BENDER_P2_INBOX=0 and the caller should dispatch itself.") {
    bender_fixarity(argc, 2);
    if (!bender_p2_inbox_on()) return bender_wrap_nil();
    BenderChannel *ctl = (BenderChannel *) bender_getabstract(argv, 0, &bender_channel_type);
    if (!bender_inbox_slot_reserve()) bender_panic("too many lane inboxes attached on this VM");
    int32_t lane = (int32_t) bender_getinteger(argv, 1);
    BenderChannel *rare = bender_channel_make(64);
    bender_gcroot(bender_wrap_abstract(rare));
    bender_gcroot(argv[0]);
    BenderInboxSlot *sl = &bender_inbox_slots[bender_inbox_nslots++];
    sl->ctl = ctl;
    sl->rare = rare;
    sl->lane = lane;
    sl->env = (NULL != bender_vm.fiber) ? bender_vm.fiber->env : NULL;
    bender_channel_set_drainer(ctl, &bender_vm);
    /* Items queued before the attach (the launch :overflow, early spawns)
     * get drained at the next loop turn. */
    BenderEVGenericMessage m;
    memset(&m, 0, sizeof(m));
    bender_ev_post_internal(&bender_vm, NULL, m);
    return bender_wrap_abstract(rare);
}

static const BenderRegExt proc_cfuns_ext[] = {
    BENDER_CORE_REG("proc/lane-unmarshal-entry", cfun_proc_unmarshal_entry),
    BENDER_CORE_REG("proc/spawn-prepare", cfun_proc_spawn),
    BENDER_CORE_REG("proc/spawn-isolated", cfun_proc_spawn_isolated),
        BENDER_CORE_REG("proc/self-pid", cfun_proc_self_pid),
        BENDER_CORE_REG("proc/spawn-local", cfun_proc_spawn_local),
        BENDER_CORE_REG("proc/lane-register", cfun_proc_lane_register),
        BENDER_CORE_REG("proc/lane-lookup", cfun_proc_lane_lookup),
    BENDER_CORE_REG("proc/lane-spawn", cfun_proc_lane_spawn),
    BENDER_CORE_REG("proc/lane-registered", cfun_proc_lane_registered),
    BENDER_CORE_REG("proc/lane-exit", cfun_proc_lane_exit),
    BENDER_CORE_REG("proc/spawn-commit", cfun_proc_spawn_commit),
    BENDER_CORE_REG("proc/lane-locals", cfun_proc_lane_locals),
    BENDER_CORE_REG("proc/lane-inbox-attach", cfun_proc_lane_inbox_attach),
    BENDER_CORE_REG("proc/self-lane", cfun_proc_self_lane),
    BENDER_CORE_REG("proc/debug-pid-force-gen", cfun_proc_debug_pid_force_gen),
        BENDER_CORE_REG("proc/lanes", cfun_proc_lanes),
        BENDER_CORE_REG("proc/lanes-start", cfun_proc_lanes_start),
        BENDER_CORE_REG("proc/lanes-policy", cfun_proc_lanes_policy),
        BENDER_CORE_REG("proc/make-handle", cfun_proc_make_handle),
        BENDER_CORE_REG("proc/lane", cfun_proc_lane_of),
        BENDER_CORE_REG("proc/lane-ctl", cfun_proc_lane_ctl),
        BENDER_CORE_REG("proc/lanes-stats", cfun_proc_lanes_stats),
        BENDER_CORE_REG("proc/code-cache-stats", cfun_proc_code_cache_stats),
        BENDER_CORE_REG("proc/lane-pull", cfun_proc_lane_pull),
        BENDER_CORE_REG("proc/lanes-stop", cfun_proc_lanes_stop),
        BENDER_CORE_REG("proc/lane-pin", cfun_proc_lane_pin),
    BENDER_CORE_REG("proc/isolated?", cfun_proc_isolated),
    BENDER_CORE_REG("proc/self", cfun_proc_self),
    BENDER_CORE_REG("proc/send", cfun_proc_send),
    BENDER_CORE_REG("proc/try-send", cfun_proc_try_send),
    BENDER_CORE_REG("proc/recv", cfun_proc_recv),
    BENDER_CORE_REG("proc/kill", cfun_proc_kill),
    BENDER_CORE_REG("proc/alive?-local", cfun_proc_alive_fast),
    BENDER_CORE_REG("proc/pid?", cfun_proc_pid),
    BENDER_CORE_REG("proc/pid", cfun_proc_pid_of),
    BENDER_CORE_REG("proc/serial", cfun_proc_serial),
    BENDER_CORE_REG("proc/stash", cfun_proc_stash),
    BENDER_CORE_REG("proc/sup-of", cfun_proc_sup_of),
    BENDER_CORE_REG("proc/monitor", cfun_proc_monitor),
    BENDER_CORE_REG("proc/monitors-of", cfun_proc_monitors_of),
    BENDER_CORE_REG("proc/record-exit", cfun_proc_record_exit),
    BENDER_CORE_REG("proc/done?", cfun_proc_done),
    BENDER_CORE_REG("proc/exit-reason", cfun_proc_exit_reason),
    BENDER_CORE_REG("proc/trap-exit", cfun_proc_trap_exit),
    BENDER_CORE_REG("proc/trap?", cfun_proc_trap),
    BENDER_CORE_REG("proc/killed?", cfun_proc_killed),
    BENDER_CORE_REG("proc/register", cfun_proc_register),
    BENDER_CORE_REG("proc/whereis", cfun_proc_whereis),
    BENDER_CORE_REG("proc/unregister", cfun_proc_unregister),
    BENDER_REG_END
};

void bender_lib_proc(BenderTable *env) {
    bender_core_cfuns_ext(env, NULL, (BenderRegExt *) proc_cfuns_ext);
    bender_register_abstract_type(&bender_proc_type);
}

#endif /* BENDER_EV */

/* AI-authored lane pool lifecycle. Included by proc.c after the routing,
 * spawn batching and code-cache helpers it uses. */
#ifndef BENDER_PROC_LANE_LIFECYCLE_H
#define BENDER_PROC_LANE_LIFECYCLE_H

#ifndef BENDER_AMALG
#include "marsh_claims.h"
#endif

#define BENDER_LANE_STOP_GRACE_SECONDS 2

typedef struct BenderLaneLaunch {
#ifdef BENDER_WINDOWS
    HANDLE thread;
#else
    pthread_t thread;
    pthread_cond_t cond;
    int exited;
#endif
    BenderProcMutex lock;
    volatile BenderAtomicInt finished;
    struct BenderLaneLaunch *next;
    BenderBuffer *buf;
    BenderMarshalClaims claims;
    uint32_t sandbox_flags;
    int32_t lane_id;
    BenderChannel *ctl;
} BenderLaneLaunch;

enum {
    BENDER_LANE_POOL_FREE,
    BENDER_LANE_POOL_RUNNING,
    BENDER_LANE_POOL_STOPPING
};

/* Worker IDs, PID shards and probe slots are shared by all VMs. The final
 * detached completion releases ownership if stop could not join everyone. */
static volatile BenderAtomicInt bender_lane_pool_state;
static BENDER_THREAD_LOCAL BenderLaneLaunch **bender_lane_launches;
static BENDER_THREAD_LOCAL BenderLaneLaunch *bender_lane_pending_exits;

int bender_proc_lanes_exits_pending(void) {
    return NULL != bender_lane_pending_exits;
}

static void bender_lane_acquire_pool(void) {
    for (;;) {
        BenderAtomicInt state = bender_atomic_int_load_sc(&bender_lane_pool_state);
        if (state == BENDER_LANE_POOL_STOPPING) {
            bender_panic("the previous lane pool is still stopping");
        }
        if (state == BENDER_LANE_POOL_RUNNING) {
            bender_panic("a lane pool is already running in another VM of this "
                         "process; stop it there (proc/lanes-stop) before starting another");
        }
        if (bender_atomic_int_cas_acq_rel(&bender_lane_pool_state,
                BENDER_LANE_POOL_FREE, BENDER_LANE_POOL_RUNNING)) return;
    }
}

static void bender_lane_launch_free(BenderLaneLaunch *launch) {
#ifndef BENDER_WINDOWS
    pthread_cond_destroy(&launch->cond);
#endif
#ifndef _MSC_VER
    pthread_mutex_destroy(&launch->lock);
#endif
    bender_free(launch);
}

static void bender_lane_launch_complete(BenderLaneLaunch *launch) {
    bender_gcunroot(bender_wrap_abstract(launch->ctl));
    bender_ev_dec_refcount();
    bender_lane_launch_free(launch);
}

void bender_proc_lanes_reap_exits(void) {
    if (NULL == bender_lane_pending_exits) return;
    BenderLaneLaunch **link = &bender_lane_pending_exits;
    while (NULL != *link) {
        BenderLaneLaunch *launch = *link;
        if (!bender_atomic_int_load_sc(&launch->finished)) {
            link = &launch->next;
            continue;
        }
        *link = launch->next;
        /* Stragglers keep their slots until accepted control work has drained. */
        bender_pid_sweep_worker_lane(launch->lane_id);
        bender_lane_launch_complete(launch);
    }
    if (NULL == bender_lane_pending_exits) {
        bender_atomic_store_release(&bender_lane_pool_state, BENDER_LANE_POOL_FREE);
    }
}

static void bender_lane_stop_trace(int32_t lane);
#ifdef BENDER_WINDOWS
static DWORD WINAPI bender_lane_thread_body(LPVOID p) {
#else
static void *bender_lane_thread_body(void *p) {
#endif
    BenderLaneLaunch *launch = p;
    /* The owner holds this lock from before thread creation until it commits
     * or cancels startup. A canceled thread has no VM, roots or loop refs. */
    bender_proc_mutex_lock(&launch->lock);
    BenderBuffer *buf = launch->buf;
    bender_proc_mutex_unlock(&launch->lock);
    if (NULL == buf) return 0;

    bender_vm.is_lane_vm = 1;
    bender_vm.lane_id = launch->lane_id;
    bender_lane_own_ctl = launch->ctl;
    BenderEVGenericMessage args = {0};
    args.tag = 0x1 /* :n — the caller never awaits us */
        | BENDER_THREAD_LANE_FLAG;
    args.argi = launch->sandbox_flags;
    args.argp = buf;
    bender_go_thread_subr(args);
    bender_proc_inbox_detach_all();
    /* The lane skips full VM teardown, but foreign abstract releases must
     * stop routing to this VM, whose event loop will no longer drain. */
    bender_abstract_home_unregister();
    bender_lane_stop_trace(launch->lane_id);
    bender_cc_consumer_clear();
    bender_lane_own_ctl = NULL;
    bender_vm.is_lane_vm = 0;
    bender_vm.lane_id = 0;

#ifndef BENDER_WINDOWS
    bender_proc_mutex_lock(&launch->lock);
    launch->exited = 1;
    pthread_cond_signal(&launch->cond);
    bender_proc_mutex_unlock(&launch->lock);
#endif
    /* The detached reaper may destroy the lock once this final access
     * publishes that the worker is done with it. */
    bender_atomic_store_release(&launch->finished, 1);
    return 0;
}

#if defined(BENDER_CALLPROF) && defined(BENDER_CALLPROF_TEST)
static BENDER_THREAD_LOCAL int32_t bender_lane_test_create_failure;

void bender_lane_test_fail_create(int32_t lane) {
    bender_lane_test_create_failure = lane;
}
#endif

/* Return a joinable worker with its entry gate still locked. */
static BenderLaneLaunch *bender_lane_launch_create(int32_t lane) {
    BenderLaneLaunch *launch = bender_calloc(1, sizeof(BenderLaneLaunch));
    if (NULL == launch) BENDER_OUT_OF_MEMORY;
    launch->lane_id = lane;
    launch->sandbox_flags = (uint32_t) bender_vm.sandbox_flags;
#ifdef _MSC_VER
    InitializeSRWLock(&launch->lock);
#else
    if (pthread_mutex_init(&launch->lock, NULL)) {
        bender_free(launch);
        return NULL;
    }
#endif
#ifndef BENDER_WINDOWS
    if (pthread_cond_init(&launch->cond, NULL)) {
        pthread_mutex_destroy(&launch->lock);
        bender_free(launch);
        return NULL;
    }
#endif
    bender_proc_mutex_lock(&launch->lock);
    int failed;
#if defined(BENDER_CALLPROF) && defined(BENDER_CALLPROF_TEST)
    if (lane == bender_lane_test_create_failure) {
        failed = 1;
    } else
#endif
    {
#ifdef BENDER_WINDOWS
        launch->thread = BENDER_CALLPROF_CREATE(CALLPROF_LANE_START,
                CreateThread(NULL, 0, bender_lane_thread_body, launch, 0, NULL), NULL);
        failed = NULL == launch->thread;
#else
        failed = BENDER_CALLPROF_CREATE(CALLPROF_LANE_START,
                pthread_create(&launch->thread, NULL, bender_lane_thread_body, launch), 1);
#endif
    }
    if (!failed) return launch;
    bender_proc_mutex_unlock(&launch->lock);
    bender_lane_launch_free(launch);
    return NULL;
}

static Bender bender_lane_launch_tuple(BenderChannel *ctl, int32_t lane, int affinity) {
    Bender tuple[3] = {
        bender_wrap_abstract(ctl), bender_wrap_number(lane), bender_wrap_boolean(affinity)
    };
    return bender_wrap_tuple(bender_tuple_n(tuple, 3));
}

static void bender_lane_launch_pack(BenderLaneLaunch *launch, BenderFunction *worker, int affinity) {
    /* Use raw allocation: the worker frees the buffer in its own VM.
     * Mirror bender_go_thread_subr's layout, including the raw registry copy. */
    BenderBuffer *buf = bender_malloc(sizeof(BenderBuffer));
    if (NULL == buf) BENDER_OUT_OF_MEMORY;
    bender_buffer_init(buf, 256);
    launch->buf = buf;
    bender_marshal_with_claims(buf, bender_wrap_table(bender_vm.abstract_registry),
            NULL, BENDER_MARSHAL_UNSAFE, &launch->claims);
    uint32_t count = (uint32_t) bender_vm.registry_count;
    bender_buffer_push_bytes(buf, (uint8_t *) &count, sizeof(count));
    bender_buffer_push_bytes(buf, (uint8_t *) bender_vm.registry,
            (int32_t) (count * sizeof(BenderCFunRegistry)));
    bender_marshal_with_claims(buf, bender_wrap_function(worker),
            NULL, BENDER_MARSHAL_UNSAFE, &launch->claims);
    Bender args = bender_lane_launch_tuple(launch->ctl, launch->lane_id, affinity);
    bender_marshal_with_claims(buf, args, NULL, BENDER_MARSHAL_UNSAFE, &launch->claims);
}

static void bender_lane_pool_clear(void) {
    if (NULL != bender_lane0_ctl) bender_gcunroot(bender_wrap_abstract(bender_lane0_ctl));
    if (NULL != bender_lane_overflow) bender_gcunroot(bender_wrap_abstract(bender_lane_overflow));
    bender_lane0_ctl = NULL;
    bender_lane_overflow = NULL;
    bender_lane_overflow_pushed = 0;
    bender_lane_overflow_pulled = 0;
    bender_free(bender_lane_ctls);
    bender_free(bender_lane_launches);
    bender_lane_ctls = NULL;
    bender_lane_launches = NULL;
    bender_lane_count = 0;
    bender_lane_rr = 0;
}

static void bender_lane_cancel_start(int32_t created) {
    bender_cc_pool_stop();
    for (int32_t i = 0; i < created; i++) {
        BenderLaneLaunch *launch = bender_lane_launches[i];
        BenderBuffer *buf = launch->buf;
        launch->buf = NULL;
        bender_proc_mutex_unlock(&launch->lock);
        /* A canceled worker only crosses the gate and returns. */
#ifdef BENDER_WINDOWS
        WaitForSingleObject(launch->thread, INFINITE);
        CloseHandle(launch->thread);
#else
        pthread_join(launch->thread, NULL);
#endif
        bender_marshal_claims_finish(&launch->claims, 0);
        if (NULL != buf) {
            bender_buffer_deinit(buf);
            bender_free(buf);
        }
        if (NULL != launch->ctl) bender_gcunroot(bender_wrap_abstract(launch->ctl));
        bender_lane_launch_free(launch);
    }
    bender_lane_pool_clear();
    bender_atomic_store_release(&bender_lane_pool_state, BENDER_LANE_POOL_FREE);
}

static void bender_lane_prepare_pool(BenderFunction *worker, int32_t count, int affinity) {
    bender_cc_pool_start(count);
    bender_lane_overflow = bender_channel_make_threaded_c(4096);
    bender_gcroot(bender_wrap_abstract(bender_lane_overflow));
    Bender overflow[2] = {bender_ckeywordv("overflow"), bender_wrap_abstract(bender_lane_overflow)};
    Bender overflow_msg = bender_wrap_tuple(bender_tuple_n(overflow, 2));
    for (int32_t i = 0; i < count; i++) {
        BenderLaneLaunch *launch = bender_lane_launches[i];
        BenderChannel *ctl = bender_channel_make_lane_ctl(4096);
        bender_gcroot(bender_wrap_abstract(ctl));
        launch->ctl = bender_lane_ctls[i] = ctl;
        bender_cc_attach(i, ctl);
        if (affinity) bender_lane_pin_core(i);
        bender_lane_launch_pack(launch, worker, affinity);
    }
    /* The pool owner's dispatcher runs on the owner VM as lane 0. */
    bender_lane0_ctl = bender_channel_make_lane_ctl(4096);
    bender_gcroot(bender_wrap_abstract(bender_lane0_ctl));
    Bender args = bender_lane_launch_tuple(bender_lane0_ctl, 0, 0);
    BenderFiber *dispatcher = bender_fiber(worker, 64, 1, &args);
    if (NULL == dispatcher) bender_panic("proc/lane-worker must accept a launch tuple");
    /* Queue overflow only after all worker images and the owner dispatcher
     * are ready, before any spawn traffic can reach a ctl. */
    for (int32_t i = 0; i < count; i++) {
        (void) bender_channel_push(bender_lane_ctls[i], overflow_msg, 0);
    }
    bender_schedule(dispatcher, bender_wrap_nil());
    /* active_tasks normally maps a scheduled fiber to true. Mark the
     * owner dispatcher with its lane number until scheduler completion.
     * It can still be queued when every worker has already joined. */
    bender_table_put(&bender_vm.active_tasks, bender_wrap_fiber(dispatcher), bender_wrap_integer(0));
}

static void bender_lane_start_pool(BenderFunction *worker, int32_t count, int affinity) {
    bender_lane_ctls = bender_calloc(count, sizeof(BenderChannel *));
    bender_lane_launches = bender_calloc(count, sizeof(BenderLaneLaunch *));
    if (NULL == bender_lane_ctls || NULL == bender_lane_launches) BENDER_OUT_OF_MEMORY;
    for (int32_t i = 0; i < count; i++) {
        BenderLaneLaunch *launch = bender_lane_launch_create(i + 1);
        if (NULL == launch) {
            bender_lane_cancel_start(i);
            bender_panic("failed to spawn worker lane thread");
        }
        bender_lane_launches[i] = launch;
    }

    memset(bender_lane_probes, 0, sizeof(bender_lane_probes));
    bender_p2_wake_counters_reset();
    memset((void *) bender_lane_routed, 0, sizeof(bender_lane_routed));
    bender_lane_spawn_parked = 0;
    for (int32_t i = 1; i < BENDER_LANE_PROBE_SLOTS; i++) {
        bender_atomic_u64_store(&bender_registered_by_slot[i], 0, RELAXED);
    }

    BenderTryState state;
    BenderSignal signal = bender_try(&state);
    if (!signal) bender_lane_prepare_pool(worker, count, affinity);
    bender_restore(&state);
    if (signal) {
        bender_gcroot(state.payload);
        bender_lane_cancel_start(count);
        bender_gcunroot(state.payload);
        bender_panicv(state.payload);
    }

    bender_pid_publish_ctl(0, bender_lane0_ctl);
    for (int32_t i = 0; i < count; i++) {
        bender_pid_publish_ctl(i + 1, bender_lane_ctls[i]);
    }
    bender_lane_count = count;
    for (int32_t i = 0; i < count; i++) {
        /* The owner event loop remains alive through a late completion. */
        bender_marshal_claims_finish(&bender_lane_launches[i]->claims, 1);
        bender_ev_inc_refcount();
        bender_proc_mutex_unlock(&bender_lane_launches[i]->lock);
    }
}

static void bender_lane_stop_worker(BenderLaneLaunch *launch, int wait_for_grace) {
#ifdef BENDER_WINDOWS
    if (wait_for_grace) WaitForSingleObject(launch->thread, BENDER_LANE_STOP_GRACE_SECONDS * 1000);
    bender_proc_mutex_lock(&launch->lock);
    int done = bender_atomic_int_load_sc(&launch->finished);
#else
    bender_proc_mutex_lock(&launch->lock);
    if (wait_for_grace) {
        struct timespec deadline;
        clock_gettime(CLOCK_REALTIME, &deadline);
        deadline.tv_sec += BENDER_LANE_STOP_GRACE_SECONDS;
        while (!launch->exited) {
            if (pthread_cond_timedwait(&launch->cond, &launch->lock, &deadline)) break;
        }
    }
    int done = launch->exited;
#endif
    if (!done) {
        launch->next = bender_lane_pending_exits;
        bender_lane_pending_exits = launch;
    }
#ifdef BENDER_WINDOWS
    CloseHandle(launch->thread);
#else
    if (!done) pthread_detach(launch->thread);
#endif
    bender_proc_mutex_unlock(&launch->lock);
    if (done) {
#ifndef BENDER_WINDOWS
        pthread_join(launch->thread, NULL);
#endif
        bender_pid_sweep_worker_lane(launch->lane_id);
        bender_lane_launch_complete(launch);
    }
}

/* Also called at normal script exit. Stop the dispatcher, then give each
 * worker a bounded grace. A straggler retains its ctl root and event ref. */
void bender_proc_lanes_stop_all(void) {
    int32_t count = bender_lane_count;
    if (0 == count) return;
    bender_atomic_store_release(&bender_lane_pool_state, BENDER_LANE_POOL_STOPPING);
    /* Commit the owner's pending spawn batch before sealing the controls.
     * Close linearizes against writers that already have a ctl pointer;
     * unpublishing alone cannot stop those writers. The reader generates
     * :stop only after all accepted items have drained. */
    bender_spawn_batch_push(1);
    for (int32_t lane = 0; lane <= count; lane++) {
        BenderChannel *ctl = bender_pid_ctl_for(lane);
        bender_channel_close(ctl);
        bender_pid_retire_ctl(ctl);
        bender_atomic_ptr_store_release(&bender_pid_lane_ctl[lane], NULL);
    }
    bender_cc_pool_stop();
    /* Explicit teardown drives the scheduler to service dependencies on
     * the owner rather than waiting out each worker's grace first. */
    int wait_for_grace = !bender_vm_is_deinitializing();
    for (int32_t i = 0; i < count; i++) {
        bender_lane_stop_worker(bender_lane_launches[i], wait_for_grace);
    }
    /* The scheduled lane-0 fiber (or attached inbox) holds its own ctl. */
    bender_lane_pool_clear();
    if (NULL == bender_lane_pending_exits) {
        bender_atomic_store_release(&bender_lane_pool_state, BENDER_LANE_POOL_FREE);
    }
}

#endif

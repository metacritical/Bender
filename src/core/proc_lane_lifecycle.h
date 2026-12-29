/* AI-authored lane pool lifecycle. Included by proc.c after the routing,
 * spawn batching and code-cache helpers it uses. */
#ifndef BENDER_PROC_LANE_LIFECYCLE_H
#define BENDER_PROC_LANE_LIFECYCLE_H

#define BENDER_LANE_STOP_GRACE_SECONDS 2

typedef struct {
#ifdef BENDER_WINDOWS
    HANDLE thread;
#else
    pthread_t thread;
    pthread_cond_t cond;
#endif
    BenderProcMutex lock;
    int exited;
    int detached;
    BenderVM *owner;
    BenderBuffer *buf;
    int32_t registry_end;
    int32_t payload_start;
    int32_t payload_end;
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
static BENDER_THREAD_LOCAL int32_t bender_lane_pending_exits;

static void bender_lane_acquire_pool(void) {
    if (bender_atomic_int_cas_acq_rel(&bender_lane_pool_state,
            BENDER_LANE_POOL_FREE, BENDER_LANE_POOL_RUNNING)) return;
    if (BENDER_LANE_POOL_STOPPING == bender_atomic_int_load_sc(&bender_lane_pool_state)) {
        bender_panic("the previous lane pool is still stopping");
    }
    bender_panic("a lane pool is already running in another VM of this "
                 "process; stop it there (proc/lanes-stop) before starting another");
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

static void bender_lane_detached_complete(BenderEVGenericMessage msg) {
    BenderLaneLaunch *launch = msg.argp;
    /* Stop invalidated the handles it knew about. A straggler may have
     * spawned locally since then; sweep again before its ID can be reused. */
    bender_pid_sweep_worker_lane(launch->lane_id);
    bender_lane_launch_complete(launch);
    if (0 == --bender_lane_pending_exits) {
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
        | 0x8 /* BENDER_THREAD_NODEINIT_FLAG — see ev.c */;
    args.argi = launch->sandbox_flags;
    args.argp = buf;
    bender_go_thread_subr(args);
    bender_proc_inbox_detach_all();
    bender_lane_stop_trace(launch->lane_id);
    bender_cc_consumer_clear();
    bender_lane_own_ctl = NULL;
    bender_vm.is_lane_vm = 0;
    bender_vm.lane_id = 0;

    bender_proc_mutex_lock(&launch->lock);
    launch->exited = 1;
    int detached = launch->detached;
    BenderVM *owner = launch->owner;
#ifndef BENDER_WINDOWS
    pthread_cond_signal(&launch->cond);
#endif
    bender_proc_mutex_unlock(&launch->lock);
    if (detached) {
        BenderEVGenericMessage done = {0};
        done.argp = launch;
        /* This is the final access to the owner and launch. The post's
         * reference is separate from the one the callback releases. Use
         * the self-pipe/IOCP post, which needn't access the VM after delivery. */
        bender_ev_post_event(owner, bender_lane_detached_complete, done);
    }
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
    launch->owner = &bender_vm;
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
    bender_marshal(buf, bender_wrap_table(bender_vm.abstract_registry), NULL, BENDER_MARSHAL_UNSAFE);
    launch->registry_end = buf->count;
    uint32_t count = (uint32_t) bender_vm.registry_count;
    bender_buffer_push_bytes(buf, (uint8_t *) &count, sizeof(count));
    bender_buffer_push_bytes(buf, (uint8_t *) bender_vm.registry,
            (int32_t) (count * sizeof(BenderCFunRegistry)));
    launch->payload_start = buf->count;
    bender_marshal(buf, bender_wrap_function(worker), NULL, BENDER_MARSHAL_UNSAFE);
    launch->payload_end = buf->count;
    Bender args = bender_lane_launch_tuple(launch->ctl, launch->lane_id, affinity);
    bender_marshal(buf, args, NULL, BENDER_MARSHAL_UNSAFE);
    launch->payload_end = buf->count;
}

/* Return transit claims from complete values if pool preparation panicked.
 * An unfinished marshal has no complete value for the decoder to consume. */
static void bender_lane_launch_discard(BenderLaneLaunch *launch, BenderBuffer *buf) {
    if (NULL == buf) return;
    BenderTryState state;
    if (!bender_try(&state)) {
        int flags = BENDER_MARSHAL_UNSAFE | BENDER_MARSHAL_DECREF;
        if (launch->registry_end > 0) {
            bender_unmarshal(buf->data, launch->registry_end, flags, NULL, NULL);
        }
        if (launch->payload_end > launch->payload_start) {
            const uint8_t *next = buf->data + launch->payload_start;
            const uint8_t *end = buf->data + launch->payload_end;
            while (next < end) bender_unmarshal(next, end - next, flags, NULL, &next);
        }
    }
    bender_restore(&state);
    bender_buffer_deinit(buf);
    bender_free(buf);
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
        bender_lane_launch_discard(launch, buf);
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
        BenderChannel *ctl = bender_channel_make_threaded_c(4096);
        bender_gcroot(bender_wrap_abstract(ctl));
        launch->ctl = bender_lane_ctls[i] = ctl;
        bender_cc_attach(i, ctl);
        if (affinity) bender_lane_pin_core(i);
        bender_lane_launch_pack(launch, worker, affinity);
        /* Keep overflow out of the launch tuple as before; hand it over
         * through the worker control channel before any spawn traffic. */
        (void) bender_channel_push(ctl, overflow_msg, 0);
    }

    /* The pool owner's dispatcher runs on the owner VM as lane 0. */
    bender_lane0_ctl = bender_channel_make_threaded_c(4096);
    bender_gcroot(bender_wrap_abstract(bender_lane0_ctl));
    Bender args = bender_lane_launch_tuple(bender_lane0_ctl, 0, 0);
    BenderFiber *dispatcher = bender_fiber(worker, 64, 1, &args);
    if (NULL == dispatcher) bender_panic("proc/lane-worker must accept a launch tuple");
    bender_schedule(dispatcher, bender_wrap_nil());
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
        bender_ev_inc_refcount();
        bender_proc_mutex_unlock(&bender_lane_launches[i]->lock);
    }
}

static void bender_lane_stop_worker(BenderLaneLaunch *launch) {
#ifdef BENDER_WINDOWS
    WaitForSingleObject(launch->thread, BENDER_LANE_STOP_GRACE_SECONDS * 1000);
    bender_proc_mutex_lock(&launch->lock);
#else
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += BENDER_LANE_STOP_GRACE_SECONDS;
    bender_proc_mutex_lock(&launch->lock);
    while (!launch->exited) {
        if (pthread_cond_timedwait(&launch->cond, &launch->lock, &deadline)) break;
    }
#endif
    int done = launch->exited;
    if (!done) {
        launch->detached = 1;
        bender_lane_pending_exits++;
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
        bender_lane_launch_complete(launch);
    }
}

/* Also called at normal script exit. Stop the dispatcher, then give each
 * worker a bounded grace. A straggler retains its ctl root and event ref. */
void bender_proc_lanes_stop_all(void) {
    int32_t count = bender_lane_count;
    if (0 == count) return;
    bender_atomic_store_release(&bender_lane_pool_state, BENDER_LANE_POOL_STOPPING);
    for (int32_t lane = 0; lane <= count; lane++) {
        bender_pid_retire_ctl(bender_pid_ctl_for(lane));
        bender_atomic_ptr_store_release(&bender_pid_lane_ctl[lane], NULL);
    }
    bender_spawn_batch_push(1);
    Bender stop = bender_ckeywordv("stop");
    Bender msg = bender_wrap_tuple(bender_tuple_n(&stop, 1));
    /* Append even if a ctl is full: mode 2 never parks the owner. Lane
     * 0's dispatcher exits without waking or killing the owner's procs. */
    (void) bender_channel_push(bender_lane0_ctl, msg, 2);
    for (int32_t i = 0; i < count; i++) {
        (void) bender_channel_push(bender_lane_ctls[i], msg, 2);
    }
    bender_cc_pool_stop();
    for (int32_t i = 0; i < count; i++) {
        bender_lane_stop_worker(bender_lane_launches[i]);
        bender_pid_sweep_worker_lane(i + 1);
    }
    /* The scheduled lane-0 fiber (or attached inbox) holds its own ctl. */
    bender_lane_pool_clear();
    if (0 == bender_lane_pending_exits) {
        bender_atomic_store_release(&bender_lane_pool_state, BENDER_LANE_POOL_FREE);
    }
}

#endif

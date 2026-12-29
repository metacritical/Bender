/* AI-authored POSIX regression: close a saturated worker's select waiters
 * after pool stop has committed, before that worker can drain and exit. */
#ifndef BENDER_WINDOWS
static pthread_mutex_t exit_gate_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t exit_gate = PTHREAD_COND_INITIALIZER;
static BenderVM *exiting_worker;
static BenderFiber *exit_dispatcher;
static int exit_worker_released;
static int exit_pipe_count;
static int exit_pipe_dispatched;
static int exit_close_resumed;

static int exit_waiter_roots(BenderFiber *fiber) {
    int count = 0;
    for (size_t i = 0; i < bender_vm.root_count; i++) {
        Bender root = bender_vm.roots[i];
        if (bender_checktype(root, BENDER_FIBER) && bender_unwrap_fiber(root) == fiber) count++;
    }
    return count;
}

static void exit_pipe_callback(BenderEVGenericMessage msg) {
    assert(bender_vm.lane_id == 1);
    assert(msg.argi == exit_pipe_dispatched++);
}

static Bender exit_fill_and_gate(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    assert(bender_vm.lane_id == 1);
    exit_dispatcher = bender_vm.root_fiber;
    /* The local select clause won. Both foreign registrations remain,
     * along with the other fiber's live select on the first channel. */
    assert(exit_waiter_roots(exit_dispatcher) == 2);
    BenderFiber *live = bender_getfiber(argv, 0);
    assert(exit_waiter_roots(live) == 1);
    bender_loop1_poll_now();
    assert(bender_atomic_load(&bender_vm.listener_count) == 1);
    assert(!bender_atomic_load(&bender_vm.quantum_posts));
    exit_pipe_count = fill_lane_selfpipe(exit_pipe_callback);

    assert(!pthread_mutex_lock(&exit_gate_lock));
    exiting_worker = &bender_vm;
    assert(!pthread_cond_signal(&exit_gate));
    while (!exit_worker_released) {
        assert(!pthread_cond_wait(&exit_gate, &exit_gate_lock));
    }
    assert(!pthread_mutex_unlock(&exit_gate_lock));
    /* Return from the dispatcher without pumping: the worker's normal
     * exit path must drain the pipe and run the posted closes. */
    return bender_wrap_nil();
}

static Bender exit_accept_close(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 2);
    assert(bender_vm.lane_id == 1);
    const Bender *result = bender_gettuple(argv, 0);
    assert(bender_tuple_length(result) == 2);
    assert(bender_equals(result[0], bender_ckeywordv("close")));
    assert(bender_equals(result[1], argv[1]));
    assert(exit_pipe_dispatched == exit_pipe_count);
    assert(bender_fiber_status(exit_dispatcher) == BENDER_STATUS_DEAD);
    assert(exit_waiter_roots(exit_dispatcher) == 1); /* The open channel still owns one. */
    assert(!exit_waiter_roots(bender_vm.root_fiber));
    assert(!bender_atomic_load(&bender_vm.listener_count));
    assert(!bender_atomic_load(&bender_vm.quantum_posts));
    assert(++exit_close_resumed == 1);
    return bender_wrap_nil();
}

static void run_lane_exit_overflow(void) {
    assert(!setenv("BENDER_P2_WAKE", "0", 1));
    assert(!setenv("BENDER_LANES", "0", 1));
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_register("fixture/exit-fill-and-gate", exit_fill_and_gate);
    bender_register("fixture/exit-accept-close", exit_accept_close);
    bender_def(env, "fixture/exit-fill-and-gate", bender_wrap_cfunction(exit_fill_and_gate), NULL);
    bender_def(env, "fixture/exit-accept-close", bender_wrap_cfunction(exit_accept_close), NULL);
    Bender fixture, result;
    assert(!bender_dostring(env,
            "(let [closing (ev/thread-chan 1) after-exit (ev/thread-chan 1)]"
            "  [closing after-exit (fn []"
            "    (setdyn :proc-lane-worker (fn [launch]"
            "      (if (zero? (launch 1)) (proc/lane-worker launch)"
            "        (do"
            "          (ev/timeslice false)"
            "          (def winner (ev/chan))"
            /* Park the live reader before the local sender can win, so
             * registering it cannot prune the dispatcher's losing read. */
            "          (def live (ev/go (fn []"
            "            (ev/go (fn [] (ev/give winner :won)))"
            "            (fixture/exit-accept-close (ev/select closing) closing))))"
            "          (assert (= [:take winner :won] (ev/select closing after-exit winner)))"
            "          (fixture/exit-fill-and-gate live)))))"
            "    (proc/lanes-start 1))])",
            "lane-exit-overflow", &fixture));
    bender_gcroot(fixture);
    const Bender *items = bender_unwrap_tuple(fixture);
    BenderChannel *closing = bender_unwrap_abstract(items[0]);
    BenderChannel *after_exit = bender_unwrap_abstract(items[1]);
    assert(BENDER_SIGNAL_OK == bender_pcall(bender_unwrap_function(items[2]), 0, NULL, &result, NULL));
    assert(bender_unwrap_number(result) == 1);

    assert(!pthread_mutex_lock(&exit_gate_lock));
    while (!exiting_worker) assert(!pthread_cond_wait(&exit_gate, &exit_gate_lock));
    assert(!pthread_mutex_unlock(&exit_gate_lock));

    /* The gate outlasts the stop grace: the close below targets a worker
     * whose owner has committed to shutdown but that cannot poll yet. */
    bender_proc_lanes_stop_all();
    assert(bender_proc_lanes_exits_pending());
    uint64_t posts = bender_atomic_u64_load(&bender_p2_event_posts[1], RELAXED);
    uint64_t writes = bender_atomic_u64_load(&bender_p2_pipe_writes[1], RELAXED);
    bender_channel_close(closing);
    bender_channel_close(closing); /* Idempotent even while delivery is pending. */
    assert(bender_atomic_u64_load(&bender_p2_event_posts[1], RELAXED) == posts + 2);
    assert(bender_atomic_u64_load(&bender_p2_pipe_writes[1], RELAXED) == writes);
    assert(bender_atomic_load(&exiting_worker->listener_count) == exit_pipe_count + 3);
    assert(bender_atomic_load(&exiting_worker->quantum_posts) == exit_pipe_count + 2);

    assert(!pthread_mutex_lock(&exit_gate_lock));
    exit_worker_released = 1;
    assert(!pthread_cond_signal(&exit_gate));
    assert(!pthread_mutex_unlock(&exit_gate_lock));
    bender_loop();
    assert(!bender_proc_lanes_exits_pending());
    assert(exit_close_resumed == 1);

    /* The open loser was detached before exit publication. An erroneous
     * post to the former worker would count against slot zero after exit. */
    posts = bender_atomic_u64_load(&bender_p2_event_posts[0], RELAXED);
    writes = bender_atomic_u64_load(&bender_p2_pipe_writes[0], RELAXED);
    bender_channel_close(after_exit);
    assert(bender_atomic_u64_load(&bender_p2_event_posts[0], RELAXED) == posts);
    assert(bender_atomic_u64_load(&bender_p2_pipe_writes[0], RELAXED) == writes);
    bender_gcunroot(fixture);
    bender_deinit();
}

static void check_lane_exit_overflow(void) {
    run_lane_child("lane exit overflow", run_lane_exit_overflow);
}
#else
static void check_lane_exit_overflow(void) {}
#endif

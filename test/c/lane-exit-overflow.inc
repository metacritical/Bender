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
static int exit_release_resumed;
static uint32_t exit_reparked_sched_id;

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
    bender_fixarity(argc, 2);
    assert(bender_vm.lane_id == 1);
    exit_dispatcher = bender_vm.root_fiber;
    /* The dispatcher's local clause won. The closing channel still has
     * its loser, the reparked fiber's loser, and a live read. */
    assert(exit_waiter_roots(exit_dispatcher) == 2);
    BenderFiber *live = bender_getfiber(argv, 0);
    assert(exit_waiter_roots(live) == 1);
    BenderFiber *reparked = bender_getfiber(argv, 1);
    assert(exit_waiter_roots(reparked) == 1);
    assert(bender_fiber_status(reparked) == BENDER_STATUS_USER9);
    exit_reparked_sched_id = reparked->sched_id;
    bender_loop1_poll_now();
    assert(bender_atomic_load(&bender_vm.listener_count) == 2);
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
    bender_fixarity(argc, 3);
    assert(bender_vm.lane_id == 1);
    const Bender *result = bender_gettuple(argv, 0);
    assert(bender_tuple_length(result) == 2);
    assert(bender_equals(result[0], bender_ckeywordv("close")));
    assert(bender_equals(result[1], argv[1]));
    assert(exit_pipe_dispatched == exit_pipe_count);
    assert(bender_fiber_status(exit_dispatcher) == BENDER_STATUS_DEAD);
    assert(exit_waiter_roots(exit_dispatcher) == 1); /* The open channel still owns one. */
    assert(!exit_waiter_roots(bender_vm.root_fiber));
    /* The stale close must drop its root without even scheduling this
     * still-resumable fiber. The live reader has yet to give its release. */
    BenderFiber *reparked = bender_getfiber(argv, 2);
    assert(!exit_waiter_roots(reparked));
    assert(bender_fiber_status(reparked) == BENDER_STATUS_USER9);
    assert(reparked->sched_id == exit_reparked_sched_id);
    assert(!exit_release_resumed);
    assert(bender_atomic_load(&bender_vm.listener_count) == 1);
    assert(!bender_atomic_load(&bender_vm.quantum_posts));
    assert(++exit_close_resumed == 1);
    return bender_wrap_nil();
}

static Bender exit_accept_release(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    assert(bender_vm.lane_id == 1);
    assert(bender_equals(argv[0], bender_ckeywordv("release")));
    assert(exit_close_resumed == 1);
    assert(++exit_release_resumed == 1);
    assert(!bender_atomic_load(&bender_vm.listener_count));
    assert(!bender_atomic_load(&bender_vm.quantum_posts));
    return bender_wrap_nil();
}

static void run_lane_exit_overflow(void) {
    assert(!setenv("BENDER_P2_WAKE", "0", 1));
    assert(!setenv("BENDER_LANES", "0", 1));
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_register("fixture/exit-fill-and-gate", exit_fill_and_gate);
    bender_register("fixture/exit-accept-close", exit_accept_close);
    bender_register("fixture/exit-accept-release", exit_accept_release);
    bender_def(env, "fixture/exit-fill-and-gate", bender_wrap_cfunction(exit_fill_and_gate), NULL);
    bender_def(env, "fixture/exit-accept-close", bender_wrap_cfunction(exit_accept_close), NULL);
    bender_def(env, "fixture/exit-accept-release", bender_wrap_cfunction(exit_accept_release), NULL);
    Bender fixture, result;
    assert(!bender_dostring(env,
            "(let [closing (ev/thread-chan 1) after-exit (ev/thread-chan 1)]"
            "  [closing after-exit (fn []"
            "    (setdyn :proc-lane-worker (fn [launch]"
            "      (if (zero? (launch 1)) (proc/lane-worker launch)"
            "        (do"
            "          (ev/timeslice false)"
            "          (def winner (ev/chan)) (def repark-winner (ev/chan)) (def release (ev/chan))"
            /* The live reader parks before the first local send, so its
             * registration cannot prune either losing read. The reparked
             * fiber then waits for release before the dispatcher can win. */
            "          (def reparked (ev/go (fn []"
            "            (assert (= [:take repark-winner :won] (ev/select closing repark-winner)))"
            "            (ev/go (fn [] (ev/give winner :won)))"
            "            (fixture/exit-accept-release (ev/take release)))))"
            "          (def live (ev/go (fn []"
            "            (ev/go (fn [] (ev/give repark-winner :won)))"
            "            (fixture/exit-accept-close (ev/select closing) closing reparked)"
            "            (ev/give release :release))))"
            "          (assert (= [:take winner :won] (ev/select closing after-exit winner)))"
            "          (fixture/exit-fill-and-gate live reparked)))))"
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
    assert(bender_atomic_u64_load(&bender_p2_event_posts[1], RELAXED) == posts + 3);
    assert(bender_atomic_u64_load(&bender_p2_pipe_writes[1], RELAXED) == writes);
    /* Two suspended tasks plus the three queued closes, beyond the pipe prefix. */
    assert(bender_atomic_load(&exiting_worker->listener_count) == exit_pipe_count + 5);
    assert(bender_atomic_load(&exiting_worker->quantum_posts) == exit_pipe_count + 3);

    assert(!pthread_mutex_lock(&exit_gate_lock));
    exit_worker_released = 1;
    assert(!pthread_cond_signal(&exit_gate));
    assert(!pthread_mutex_unlock(&exit_gate_lock));
    bender_loop();
    assert(!bender_proc_lanes_exits_pending());
    assert(exit_close_resumed == 1);
    assert(exit_release_resumed == 1);

    /* A leftover reader could swallow the give without posting anything.
     * Check the value while the channel is open, then verify no stray post
     * to the former worker (whose lane id has been reset to zero). */
    posts = bender_atomic_u64_load(&bender_p2_event_posts[0], RELAXED);
    writes = bender_atomic_u64_load(&bender_p2_pipe_writes[0], RELAXED);
    Bender sentinel = bender_wrap_integer(37);
    assert(!bender_channel_give(after_exit, sentinel));
    assert(bender_channel_take(after_exit, &result));
    assert(bender_equals(result, sentinel));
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

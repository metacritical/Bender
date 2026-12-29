/* AI-authored POSIX regression, run by test-lane-ownership and
 * test-lane-jit-teardown before the parent initializes a VM. */
#ifndef BENDER_WINDOWS
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include "platform_atomic.h"
#include "quantum_auto.h"
#include "util.h"

static pthread_mutex_t overflow_gate_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t overflow_gate = PTHREAD_COND_INITIALIZER;
static BenderVM *overflow_worker;
static int overflow_pipe_count;
static int overflow_dispatched;
static int overflow_late_dispatched;
static int overflow_stop_returned;
static int overflow_owner_dispatched;
static int overflow_worker_released;

enum { OVERFLOW_LATE_POSTS = 4 };

/* Exercise the opposite pressure: internal callbacks keep the queue
 * occupied while a later public frame waits in the pipe. */
static int chain_count, public_count, prepare_during_drain;

static void check_public_turn(BenderEVGenericMessage msg) {
    (void) msg;
    assert(chain_count == 2 && public_count == 0);
    public_count++;
}

static void chain_turn(BenderEVGenericMessage msg) {
    assert(msg.argi == chain_count++);
    if (msg.argi == 0) bender_ev_post_event(NULL, check_public_turn, msg);
    if (msg.argi < 30) {
        msg.argi += 2;
        bender_ev_post_internal(NULL, chain_turn, msg);
    }
    if (chain_count == 1 && prepare_during_drain) {
        sigset_t all, old;
        sigfillset(&all);
        assert(!sigprocmask(SIG_BLOCK, &all, &old));
        bender_ev_fork_prepare();
        assert(!sigprocmask(SIG_SETMASK, &old, NULL));
    }
}

static void check_overflow_batches(int prepare) {
    sigset_t all, old;
    sigfillset(&all);
    assert(!sigprocmask(SIG_BLOCK, &all, &old));
    chain_count = public_count = 0;
    prepare_during_drain = prepare;
    BenderEVGenericMessage msg = {0};
    bender_ev_post_event(NULL, chain_turn, msg);
    msg.argi = 1;
    bender_ev_post_event(NULL, chain_turn, msg);
    /* Before any worker exists, move the first two frames into the queue. */
    bender_ev_fork_prepare();
    assert(!sigprocmask(SIG_SETMASK, &old, NULL));
    bender_loop();
    assert(chain_count == 32 && public_count == 1);
    assert(!bender_vm.listener_count && !bender_vm.quantum_posts);
}

static void overflow_late_callback(BenderEVGenericMessage msg) {
    assert(bender_vm.lane_id == 1);
    assert(overflow_dispatched == overflow_pipe_count + 2);
    assert(msg.argi == overflow_late_dispatched++);
    if (++msg.argi < OVERFLOW_LATE_POSTS) {
        bender_ev_post_event(NULL, overflow_late_callback, msg);
        assert(overflow_late_dispatched == msg.argi);
    }
}

static void overflow_fifo_callback(BenderEVGenericMessage msg) {
    assert(bender_vm.lane_id == 1);
    assert(msg.argi == overflow_dispatched++);
    if (overflow_dispatched == overflow_pipe_count) {
        /* The older prefix has crossed the read end, but there is always
         * another readable frame by the time the drain tries its next read. */
        bender_ev_post_event(NULL, overflow_late_callback, (BenderEVGenericMessage) {0});
        assert(overflow_late_dispatched == 0);
    }
}

static void overflow_owner_callback(BenderEVGenericMessage msg) {
    (void) msg;
    assert(overflow_stop_returned && "stop dispatched an unrelated owner callback");
    overflow_owner_dispatched++;
}

static int fill_lane_selfpipe(BenderCallback callback) {
    /* Use complete callback records so normal draining can verify FIFO.
     * The public poster retries on EAGAIN, so fill via the descriptor. */
    struct {
        BenderEVGenericMessage msg;
        BenderCallback cb;
    } event = {0};
    event.cb = callback;
    for (;;) {
        ssize_t n = write(bender_vm.selfpipe[1], &event, sizeof(event));
        if (n == -1 && errno == EINTR) continue;
        if (n == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        assert(n == (ssize_t) sizeof(event));
        bender_ev_inc_refcount();
        bender_quantum_auto_post(&bender_vm);
        event.msg.argi++;
    }
    assert(event.msg.argi > 0);
    return event.msg.argi;
}

static Bender overflow_fill_and_gate(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    assert(bender_vm.lane_id == 1);
    /* Consume the inbox-attach wake before measuring this worker's refs. */
    bender_loop1_poll_now();
    BenderAtomicInt listeners = bender_atomic_load(&bender_vm.listener_count);
    BenderAtomicInt posts = bender_atomic_load(&bender_vm.quantum_posts);
    int pipe_count = fill_lane_selfpipe(overflow_fifo_callback);
    assert(!pthread_mutex_lock(&overflow_gate_lock));
    overflow_pipe_count = pipe_count;
    overflow_worker = &bender_vm;
    assert(!pthread_cond_signal(&overflow_gate));
    while (!overflow_worker_released) {
        assert(!pthread_cond_wait(&overflow_gate, &overflow_gate_lock));
    }
    assert(!pthread_mutex_unlock(&overflow_gate_lock));

    for (int i = 0; i <= OVERFLOW_LATE_POSTS; i++) bender_loop1_poll_now();
    assert(overflow_dispatched == overflow_pipe_count + 2);
    assert(overflow_late_dispatched == OVERFLOW_LATE_POSTS);
    assert(bender_atomic_load(&bender_vm.listener_count) == listeners);
    assert(bender_atomic_load(&bender_vm.quantum_posts) == posts);
    /* After draining overflow, the next ordinary post uses the pipe again. */
    uint64_t writes = bender_atomic_u64_load(&bender_p2_pipe_writes[1], RELAXED);
    bender_ev_post_internal(&bender_vm, NULL, (BenderEVGenericMessage) {0});
    assert(bender_atomic_u64_load(&bender_p2_pipe_writes[1], RELAXED) == writes + 1);
    return bender_wrap_nil();
}

static void run_lane_close_overflow(void) {
    assert(!setenv("BENDER_P2_WAKE", "0", 1));
    assert(!setenv("BENDER_P2_INBOX", "1", 1));
    assert(!setenv("BENDER_LANES", "0", 1));
    assert(!bender_init());
    check_overflow_batches(0);
    check_overflow_batches(1);
    bender_register("fixture/fill-and-gate", overflow_fill_and_gate);
    BenderTable *env = bender_core_env(NULL);
    bender_def(env, "fixture/fill-and-gate", bender_wrap_cfunction(overflow_fill_and_gate), NULL);
    Bender start, result;
    assert(!bender_dostring(env,
            "(fn []"
            "  (setdyn :proc-lane-worker"
            "    (fn [worker-launch]"
            "      (def [control lane-id] worker-launch)"
            "      (if (zero? lane-id) (proc/lane-worker worker-launch)"
            "        (let [rare (proc/lane-inbox-attach control lane-id)]"
            "          (fixture/fill-and-gate)"
            "          (assert (= [:stop] (ev/take rare)))))))"
            "  (proc/lanes-start 1))",
            "lane-close-overflow", &start));
    assert(BENDER_SIGNAL_OK == bender_pcall(bender_unwrap_function(start), 0, NULL, &result, NULL));
    assert(bender_unwrap_number(result) == 1);

    assert(!pthread_mutex_lock(&overflow_gate_lock));
    while (!overflow_worker) assert(!pthread_cond_wait(&overflow_gate, &overflow_gate_lock));
    assert(!pthread_mutex_unlock(&overflow_gate_lock));
    BenderAtomicInt listeners = bender_atomic_load(&overflow_worker->listener_count);
    BenderAtomicInt posts = bender_atomic_load(&overflow_worker->quantum_posts);
    uint64_t overflow = bender_atomic_u64_load(&bender_p2_event_posts[1], RELAXED);
    uint64_t writes = bender_atomic_u64_load(&bender_p2_pipe_writes[1], RELAXED);
    uint64_t wakes = bender_atomic_u64_load(&bender_p2_wake_signals[1], RELAXED);
    BenderEVGenericMessage msg = {0};
    bender_ev_post_event(NULL, overflow_owner_callback, msg);

    /* The worker cannot drain the saturated pipe until stop returns.
     * Its inbox close must enqueue one wake and reach the stop grace. */
    bender_proc_lanes_stop_all();
    overflow_stop_returned = 1;
    assert(bender_proc_lanes_exits_pending());
    assert(overflow_owner_dispatched == 0);
    for (int i = 0; i < 2; i++) {
        msg.argi = overflow_pipe_count + i;
        bender_ev_post_internal(overflow_worker, overflow_fifo_callback, msg);
    }
    assert(bender_atomic_u64_load(&bender_p2_event_posts[1], RELAXED) == overflow + 3);
    assert(bender_atomic_u64_load(&bender_p2_pipe_writes[1], RELAXED) == writes);
    assert(bender_atomic_u64_load(&bender_p2_wake_signals[1], RELAXED) == wakes);
    assert(bender_atomic_load(&overflow_worker->listener_count) == listeners + 3);
    assert(bender_atomic_load(&overflow_worker->quantum_posts) == posts + 3);

    assert(!pthread_mutex_lock(&overflow_gate_lock));
    overflow_worker_released = 1;
    assert(!pthread_cond_signal(&overflow_gate));
    assert(!pthread_mutex_unlock(&overflow_gate_lock));
    bender_loop();
    assert(overflow_owner_dispatched == 1);
    assert(overflow_dispatched == overflow_pipe_count + 2);
    assert(!bender_proc_lanes_exits_pending());
    bender_deinit();
}

static void run_lane_child(const char *name, void (*test)(void)) {
    pid_t child = fork();
    assert(child >= 0);
    if (!child) {
        alarm(12);
        test();
        _exit(0);
    }
    int status;
    pid_t waited;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited == -1 && errno == EINTR);
    assert(waited == child);
    if (!WIFEXITED(status) || WEXITSTATUS(status)) {
        fprintf(stderr, "%s child failed: wait status %d\n", name, status);
        abort();
    }
}

static void check_lane_close_overflow(void) {
    run_lane_child("lane close overflow", run_lane_close_overflow);
}
#else
static void check_lane_close_overflow(void) {}
#endif

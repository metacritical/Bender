/* AI-authored deterministic native blocker fixture. No production hooks.
 * Compile against the current build's headers/archive/feature+ASan ABI.
 * Watchdog is independent of lane VMs, releases every native blocker on
 * timeout/error, marks failure, and can never turn timeout into test success. */
#include <bender.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

static int entered, released, finished, timed_out, seen_lanes;

static void release_all(void) {
    __atomic_store_n(&released, 1, __ATOMIC_RELEASE);
}

static void *watchdog(void *unused) {
    (void) unused;
    for (int i = 0; i < 5000; i++) {
        if (__atomic_load_n(&finished, __ATOMIC_ACQUIRE)) return NULL;
        usleep(1000);
    }
    __atomic_store_n(&timed_out, 1, __ATOMIC_RELEASE);
    release_all();
    return NULL;
}

static Bender native_block(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    int32_t lane = bender_getinteger(argv, 0);
    if (lane < 1 || lane > 2) bender_panic("fixture worker on unexpected lane");
    int bit = 1 << lane;
    int prior = __atomic_fetch_or(&seen_lanes, bit, __ATOMIC_ACQ_REL);
    if (prior & bit) bender_panic("fixture workers did not use distinct lanes");
    __atomic_add_fetch(&entered, 1, __ATOMIC_RELEASE);
    while (!__atomic_load_n(&released, __ATOMIC_ACQUIRE)) usleep(1000);
    return bender_wrap_nil();
}

static Bender wait_entered(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    while (__atomic_load_n(&entered, __ATOMIC_ACQUIRE) < 2 &&
           !__atomic_load_n(&timed_out, __ATOMIC_ACQUIRE)) usleep(1000);
    if (__atomic_load_n(&timed_out, __ATOMIC_ACQUIRE)) bender_panic("fixture watchdog before entered");
    if (__atomic_load_n(&seen_lanes, __ATOMIC_ACQUIRE) != 6) bender_panic("fixture lane mask");
    return bender_wrap_true();
}

static Bender release_workers(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    release_all();
    return bender_wrap_nil();
}

int main(void) {
    if (bender_init()) return 1;
    bender_register("test/map-block", native_block);
    bender_register("test/map-entered", wait_entered);
    bender_register("test/map-release", release_workers);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    bender_def(env, "fixture/block", bender_wrap_cfunction(native_block), NULL);
    bender_def(env, "fixture/entered", bender_wrap_cfunction(wait_entered), NULL);
    bender_def(env, "fixture/release", bender_wrap_cfunction(release_workers), NULL);
    pthread_t timer;
    assert(!pthread_create(&timer, NULL, watchdog, NULL));
    const char *source =
        "(proc/lanes-start 2) "
        "(def tasks0 (ev/all-tasks)) "
        "(def pids0 ((proc/lanes-stats) :pid-live)) "
        "(def announced (ev/thread-chan 2)) "
        "(def supervisor (ev/chan 1)) "
        "(def task (ev/go (fn [] "
        "  (proc/map (fn [x] (ev/give announced (proc/self-pid)) "
        "    (fixture/block (proc/self-lane)) x) [1 2] {:workers 2 :chunk 1})) nil supervisor)) "
        "(def first (ev/take announced)) "
        "(def second (ev/take announced)) "
        "(assert (not= (proc/lane first) (proc/lane second))) "
        "(assert (fixture/entered)) "
        "(eprint :both-native-entered) "
        /* Queue only after both lane threads are demonstrably blocked. */
        "(def ctl (proc/lane-ctl first)) "
        "(def capacity (ev/capacity ctl)) "
        "(var refused false) "
        "(for i 0 (inc capacity) "
        "  (when (nil? (ev/try-give ctl [:pull])) (set refused true) (break))) "
        "(assert refused) "
        "(assert (= capacity (ev/count ctl))) "
        "(assert (= nil (ev/try-give ctl [:kill (proc/serial first) :probe-refused]))) "
        "(eprint :full-and-kill-refused) "
        "(ev/cancel task :cancel-full-ctl) "
        "(def event (ev/take supervisor)) "
        "(assert (= :error (event 0))) "
        "(assert (= :cancel-full-ctl (fiber/last-value task))) "
        "(eprint :caller-canceled-before-release) "
        "(fixture/release) "
        "(ev/with-deadline 3 "
        "  (while (or (> ((proc/lanes-stats) :pid-live) pids0) "
        "    (not (all (fn [f] (some |(= $ f) tasks0)) (ev/all-tasks)))) (ev/sleep 0))) "
        "(assert (= pids0 ((proc/lanes-stats) :pid-live))) "
        "(assert (all (fn [f] (some |(= $ f) tasks0)) (ev/all-tasks))) "
        "(eprint :workers-and-new-tasks-settled) "
        "(proc/lanes-stop) "
        "(print :saturated-cleanup-ok)";
    Bender value;
    /* Any Bender signal is caught by dostring. Release BEFORE teardown/join
     * on all paths, including assertion/source errors. */
    int status = bender_dostring(env, source, "saturated-fixture", &value);
    release_all();
    __atomic_store_n(&finished, 1, __ATOMIC_RELEASE);
    assert(!pthread_join(timer, NULL));
    int expired = __atomic_load_n(&timed_out, __ATOMIC_ACQUIRE);
    bender_deinit();
    if (status || expired) {
        fprintf(stderr, "fixture failed: status=%d watchdog=%d\n", status, expired);
        return 1;
    }
    return 0;
}

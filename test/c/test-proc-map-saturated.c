/* AI-authored deterministic native blocker fixture. No production hooks.
 * Current headers/archive/feature+ASan ABI. The single top-level Bender form
 * preserves suspended continuation order. A private root protects errors,
 * releases native blockers BEFORE any cleanup wait, then stops owned lanes.
 * Independent watchdog releases blockers on timeout and always marks failure. */
#include <bender.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int entered, released, finished, timed_out, seen_lanes;
static int verdict, settled, stopped;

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
    int count = __atomic_add_fetch(&entered, 1, __ATOMIC_RELEASE);
    fprintf(stderr, "native-entered lane=%d count=%d mask=%d\n", lane, count,
            __atomic_load_n(&seen_lanes, __ATOMIC_ACQUIRE));
    while (!__atomic_load_n(&released, __ATOMIC_ACQUIRE)) usleep(1000);
    return bender_wrap_nil();
}

static Bender wait_entered(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    while (__atomic_load_n(&entered, __ATOMIC_ACQUIRE) < 2 &&
           !__atomic_load_n(&timed_out, __ATOMIC_ACQUIRE)) usleep(1000);
    if (__atomic_load_n(&timed_out, __ATOMIC_ACQUIRE)) bender_panic("fixture watchdog before entered");
    if (__atomic_load_n(&entered, __ATOMIC_ACQUIRE) != 2 ||
        __atomic_load_n(&seen_lanes, __ATOMIC_ACQUIRE) != 6) bender_panic("fixture lane count/mask");
    fprintf(stderr, "native-confirmed count=2 mask=6\n");
    return bender_wrap_true();
}

static Bender release_workers(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    fprintf(stderr, "explicit-release count=%d mask=%d\n",
            __atomic_load_n(&entered, __ATOMIC_ACQUIRE),
            __atomic_load_n(&seen_lanes, __ATOMIC_ACQUIRE));
    release_all();
    return bender_wrap_nil();
}

static Bender record_verdict(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 3);
    verdict = bender_getinteger(argv, 0);
    settled = bender_getinteger(argv, 1);
    stopped = bender_getinteger(argv, 2);
    fprintf(stderr, "native-verdict=%d settled=%d shutdown=%d\n", verdict, settled, stopped);
    return bender_wrap_nil();
}

int main(int argc, char **argv) {
    if (bender_init()) return 1;
    bender_register("test/map-block", native_block);
    bender_register("test/map-entered", wait_entered);
    bender_register("test/map-release", release_workers);
    bender_register("test/map-verdict", record_verdict);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    bender_def(env, "fixture/block", bender_wrap_cfunction(native_block), NULL);
    bender_def(env, "fixture/entered", bender_wrap_cfunction(wait_entered), NULL);
    bender_def(env, "fixture/release", bender_wrap_cfunction(release_workers), NULL);
    bender_def(env, "fixture/verdict", bender_wrap_cfunction(record_verdict), NULL);
    bender_def(env, "fixture/failure-stage", bender_wrap_integer(argc > 1 ? atoi(argv[1]) : 0), NULL);
    pthread_t timer;
    assert(!pthread_create(&timer, NULL, watchdog, NULL));
    const char *source =
        "(do (proc/lanes-start 2) "
        "(def root (fiber/current)) (def tasks0 (ev/all-tasks)) "
        "(defn allowed? [f] (or (= f root) (some |(= $ f) tasks0))) "
        "(defn make-callback [ann] (fn [x] (ev/give ann (proc/self-pid)) "
        "  (fixture/block (proc/self-lane)) x)) "
        "(def pids0 ((proc/lanes-stats) :pid-live)) "
        "(def announced (ev/thread-chan 2)) "
        "(def supervisor (ev/chan 1)) "
        "(var task nil) "
        "(def outcome (protect (ev/with-deadline 3 "
        "(when (= fixture/failure-stage 1) (error :intentional-before-workers)) "
        "(set task (ev/go (fn [] "
        "  (proc/map (make-callback announced) [1 2] {:workers 2 :chunk 1})) nil supervisor)) "
        "(def sel1 (ev/select announced supervisor)) "
        "(when (= supervisor (sel1 1)) (error (fiber/last-value task))) "
        "(def first (sel1 2)) "
        "(def sel2 (ev/select announced supervisor)) "
        "(when (= supervisor (sel2 1)) (error (fiber/last-value task))) "
        "(def second (sel2 2)) "
        "(eprintf \"announced lane1=%d serial1=%.0f lane2=%d serial2=%.0f\" (proc/lane first) (proc/serial first) (proc/lane second) (proc/serial second)) "
        "(assert (not= (proc/lane first) (proc/lane second))) "
        "(assert (fixture/entered)) "
        "(eprint :both-native-entered) "
        "(when (= fixture/failure-stage 2) (error :intentional-after-entered)) "
        /* Queue only AFTER both distinct lane threads are natively blocked. */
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
        "(eprint :caller-canceled-before-release) true))) "
        /* Root is private. Native release is first action after outcome on
         * success/error; cleanup guards never have a shared-stack ancestor. */
        "(fixture/release) "
        "(when (and task (not (outcome 0))) (ev/cancel task :fixture-cleanup)) "
        "(def cleanup (protect (ev/with-deadline 3 "
        "  (while (or (> ((proc/lanes-stats) :pid-live) pids0) "
        "    (not (all allowed? (ev/all-tasks)))) (ev/sleep 0))) "
        "(assert (= pids0 ((proc/lanes-stats) :pid-live))) "
        "(assert (all allowed? (ev/all-tasks))) "
        "(eprint :workers-and-new-tasks-settled))) "
        "(eprint :shutdown-begin) "
        "(def shutdown (protect (ev/with-deadline 3 (proc/lanes-stop)))) "
        "(when (shutdown 0) (eprint :shutdown-complete)) "
        "(var code 4) "
        "(cond (and (= fixture/failure-stage 0) (outcome 0)) (set code 1) "
        "  (and (= fixture/failure-stage 1) (not (outcome 0)) "
        "       (= :intentional-before-workers (outcome 1))) "
        "    (do (set code 2) (eprint :intentional-before-workers)) "
        "  (and (= fixture/failure-stage 2) (not (outcome 0)) "
        "       (= :intentional-after-entered (outcome 1))) "
        "    (do (set code 3) (eprint :intentional-after-entered))) "
        "(fixture/verdict code (if (cleanup 0) 1 0) (if (shutdown 0) 1 0)))";
    Bender value;
    /* Redundant C-level release is not the primary unwind mechanism:
     * dostring drains event tasks before returning. The single-form program
     * must itself release BEFORE cleanup waits and original error propagation. */
    int status = bender_dostring(env, source, "saturated-fixture", &value);
    release_all();
    __atomic_store_n(&finished, 1, __ATOMIC_RELEASE);
    assert(!pthread_join(timer, NULL));
    int expired = __atomic_load_n(&timed_out, __ATOMIC_ACQUIRE);
    bender_deinit();
    fprintf(stderr, "fixture-final status=%d verdict=%d watchdog=%d\n", status, verdict, expired);
    int stage = argc > 1 ? atoi(argv[1]) : 0;
    /* Status alone misses post-await root errors. Mandatory native completion
     * fields distinguish expected failure1 from infrastructure failure2. */
    if (status || expired || !settled || !stopped || verdict != stage + 1) return 2;
    return stage ? 1 : 0;
}

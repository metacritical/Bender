/* AI-authored deterministic native blocker fixture. No production hooks.
 * Current headers/archive/feature+ASan ABI. The single top-level Bender form
 * preserves suspended continuation order. A private root protects errors,
 * releases native blockers BEFORE any cleanup wait, then stops owned lanes.
 * Independent watchdog releases blockers on timeout and always marks failure. */
#if defined(_WIN32) || defined(WIN32)
#define BENDER_API
#endif
#include <bender.h>
#include "../../src/core/platform_atomic.h"
#include <stdio.h>
#include <stdlib.h>

#ifdef BENDER_WINDOWS
#include <process.h>
#include <windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif

static BenderAtomicInt entered, released, timed_out, seen_lanes;
static int verdict, settled, stopped;

static void release_all(void) {
    bender_atomic_int_store_sc(&released, 1);
}

static void watchdog_expired(void) {
    bender_atomic_int_store_sc(&timed_out, 1);
    release_all();
}

#ifdef BENDER_WINDOWS
typedef HANDLE WatchdogThread;
static HANDLE finished;

static unsigned __stdcall watchdog(void *unused) {
    (void) unused;
    if (WaitForSingleObject(finished, 5000) != WAIT_OBJECT_0) watchdog_expired();
    return 0;
}

static int start_watchdog(WatchdogThread *timer) {
    finished = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (!finished) return 0;
    *timer = (HANDLE) _beginthreadex(NULL, 0, watchdog, NULL, 0, NULL);
    if (*timer) return 1;
    CloseHandle(finished);
    return 0;
}

static int stop_watchdog(WatchdogThread timer) {
    BOOL signaled = SetEvent(finished);
    DWORD result = WaitForSingleObject(timer, INFINITE);
    CloseHandle(timer);
    CloseHandle(finished);
    return signaled && result == WAIT_OBJECT_0;
}

static void sleep_one_ms(void) {
    Sleep(1);
}
#else
typedef pthread_t WatchdogThread;
static BenderAtomicInt finished;

static void sleep_one_ms(void) {
    usleep(1000);
}

static void *watchdog(void *unused) {
    (void) unused;
    for (int i = 0; i < 5000; i++) {
        if (bender_atomic_load(&finished)) return NULL;
        sleep_one_ms();
    }
    watchdog_expired();
    return NULL;
}

static int start_watchdog(WatchdogThread *timer) {
    return !pthread_create(timer, NULL, watchdog, NULL);
}

static int stop_watchdog(WatchdogThread timer) {
    bender_atomic_int_store_sc(&finished, 1);
    return !pthread_join(timer, NULL);
}
#endif

static int increment_entered(void) {
#ifdef BENDER_WINDOWS
    return (int) InterlockedIncrement(&entered);
#else
    return __atomic_add_fetch(&entered, 1, __ATOMIC_RELEASE);
#endif
}

static Bender native_block(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    int32_t lane = bender_getinteger(argv, 0);
    if (lane < 1 || lane > 2) bender_panic("fixture worker on unexpected lane");
    int bit = 1 << lane;
#ifdef BENDER_WINDOWS
    int prior = (int) InterlockedOr(&seen_lanes, bit);
#else
    int prior = __atomic_fetch_or(&seen_lanes, bit, __ATOMIC_ACQ_REL);
#endif
    if (prior & bit) bender_panic("fixture workers did not use distinct lanes");
    int count = increment_entered();
    fprintf(stderr, "native-entered lane=%d count=%d mask=%d\n", lane, count,
            (int) bender_atomic_load(&seen_lanes));
    while (!bender_atomic_load(&released)) sleep_one_ms();
    return bender_wrap_nil();
}

static Bender wait_entered(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    while (bender_atomic_load(&entered) < 2 && !bender_atomic_load(&timed_out)) sleep_one_ms();
    if (bender_atomic_load(&timed_out)) bender_panic("fixture watchdog before entered");
    if (bender_atomic_load(&entered) != 2 ||
        bender_atomic_load(&seen_lanes) != 6) bender_panic("fixture lane count/mask");
    fprintf(stderr, "native-confirmed count=2 mask=6\n");
    return bender_wrap_true();
}

static Bender release_workers(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    fprintf(stderr, "explicit-release count=%d mask=%d\n",
            (int) bender_atomic_load(&entered), (int) bender_atomic_load(&seen_lanes));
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
    WatchdogThread timer;
    if (!start_watchdog(&timer)) {
        fputs("could not start the fixture watchdog\n", stderr);
        return 2;
    }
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
    if (!stop_watchdog(timer)) {
        fputs("could not stop the fixture watchdog\n", stderr);
        return 2;
    }
    int expired = (int) bender_atomic_load(&timed_out);
    bender_deinit();
    fprintf(stderr, "fixture-final status=%d verdict=%d watchdog=%d\n", status, verdict, expired);
    int stage = argc > 1 ? atoi(argv[1]) : 0;
    /* Status alone misses post-await root errors. Mandatory native completion
     * fields distinguish expected failure1 from infrastructure failure2. */
    if (status || expired || !settled || !stopped || verdict != stage + 1) return 2;
    return stage ? 1 : 0;
}

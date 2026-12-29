/* AI-authored regression; link against a BENDER_CALLPROF_TEST library built
 * with BENDER_CALLPROF enabled (as for test-callprof-routes). */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <bender.h>
#include "callprof.h"
#include "ev.h"
#include "proc.h"
#include "state.h"

void bender_lane_test_fail_create(int32_t lane);

static void check_partial_marshal(BenderTable *env) {
    Bender fixture;
    /* One tuple fixes wire order: five threaded channels are encoded before
     * the local proc rejects the launch. This also exercises journal spill. */
    assert(!bender_dostring(env,
            "(let [channels [(ev/thread-chan 1) (ev/thread-chan 1) (ev/thread-chan 1)"
            "                 (ev/thread-chan 1) (ev/thread-chan 1)]"
            "       p (proc/spawn-local (fn [] :done)) captures [channels p]]"
            "  [channels (fn [_] captures)])",
            "lane-ownership", &fixture));
    bender_gcroot(fixture);
    const Bender *values = bender_unwrap_tuple(fixture);
    const Bender *channels = bender_unwrap_tuple(values[0]);
    BenderAbstractHead *heads[5];
    BenderAtomicInt before[5];
    int exported[5];
    for (int i = 0; i < 5; i++) {
        heads[i] = bender_abstract_head(bender_unwrap_abstract(channels[i]));
        before[i] = bender_atomic_load(&heads[i]->gc.data.refcount);
        exported[i] = heads[i]->exported;
    }
    Bender key = bender_ckeywordv("proc-lane-worker");
    Bender original = bender_table_get(env, key);
    bender_gcroot(original);
    bender_table_put(env, key, values[1]);
    Bender result;
    assert(!bender_dostring(env,
            "(let [[ok err] (protect (proc/lanes-start 2))]"
            "  (and (not ok) (string/find \"cannot marshal a local proc\" (string err))"
            "       (zero? (proc/lanes))))",
            "lane-ownership", &result));
    assert(bender_truthy(result));
    for (int i = 0; i < 5; i++) {
        assert(bender_atomic_load(&heads[i]->gc.data.refcount) == before[i]);
        assert(heads[i]->exported == exported[i]);
    }
    bender_table_put(env, key, original);
    bender_gcunroot(original);
    bender_gcunroot(fixture);
}

static int release_calls;

static BenderAtomicInt pending_interrupts(void) {
    return bender_atomic_load(&bender_vm.auto_suspend) & ~BENDER_AUTO_SUSPEND_ARM;
}

static Bender interrupt_during_deinit(int32_t argc, const Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    assert(bender_vm_is_deinitializing());
    assert(pending_interrupts() == 1);
    /* Acknowledge a preexisting request and post new ones while an owner
     * task is running. Its next bytecode safepoint must still make progress. */
    bender_interpreter_interrupt_handled(NULL);
    bender_interpreter_interrupt(NULL);
    bender_interpreter_interrupt(NULL);
    assert(pending_interrupts() == 2);
    return bender_wrap_nil();
}

static void release_for_deinit(BenderEVGenericMessage msg) {
    release_calls++;
    assert(pending_interrupts() == 2);
    bender_interpreter_interrupt_handled(NULL);
    bender_interpreter_interrupt_handled(NULL);
    assert(pending_interrupts() == 0);
    assert(!bender_channel_push(msg.argp, bender_wrap_true(), 2));
}

static BenderSignal try_deinit(Bender *payload) {
    BenderTryState state;
    BenderSignal sig = bender_try(&state);
    if (!sig) bender_deinit();
    bender_restore(&state);
    if (sig) *payload = state.payload;
    return sig;
}

static void check_deinit_with_detached_lane(BenderTable *env) {
    bender_def(env, "fixture/interrupt-during-deinit",
            bender_wrap_cfunction(interrupt_during_deinit), NULL);
    Bender fixture;
    assert(!bender_dostring(env,
            "(let [io-gate (ev/thread-chan 1) task-gate (ev/thread-chan 1)"
            "       closed-supervisor (ev/chan 1)]"
            "  (ev/chan-close closed-supervisor)"
            "  [io-gate (fn []"
            "    (setdyn :proc-lane-worker"
            "      (fn [&opt launch] (when (pos? (launch 1))"
            "        (ev/take io-gate) (ev/take task-gate))))"
            "    (proc/lanes-start 1)"
            "    (proc/lanes-stop)"
            "    (ev/go (fn []"
            "      (fixture/interrupt-during-deinit)"
            "      (for [i 0 32] i)"
            "      :done) nil closed-supervisor)"
            "    (ev/go (fn []"
            "      (ev/sleep 0.01)"
            "      (def [ok err] (protect (proc/lanes-start 1)))"
            "      (unless (and (not ok) (= err \"cannot start a lane pool during VM teardown\"))"
            "        (eprint \"unexpected restart result during VM teardown\" [ok err])"
            "        (os/exit 1 true))"
            "      (ev/give task-gate :released)))"
            "    nil)])",
            "lane-ownership", &fixture));
    bender_gcroot(fixture);
    const Bender *values = bender_unwrap_tuple(fixture);
    Bender result;
    assert(BENDER_SIGNAL_OK == bender_pcall(bender_unwrap_function(values[1]), 0, NULL, &result, NULL));
    assert(bender_proc_lanes_exits_pending());

    /* A scheduler-side panic (reporting completion to a closed channel)
     * unwinds teardown while the worker is still waiting. The guard and the
     * embedder's pending request must both survive a retry correctly. */
    bender_interpreter_interrupt(NULL);
    assert(BENDER_SIGNAL_ERROR == try_deinit(&result));
    assert(bender_checktype(result, BENDER_STRING));
    assert(!strcmp((const char *) bender_unwrap_string(result), "cannot write to closed channel"));
    assert(!bender_vm_is_deinitializing());
    assert(bender_proc_lanes_exits_pending());
    assert(pending_interrupts() == 2);
    assert(bender_vm_quiesce_pending());

    /* The worker needs both an I/O callback and a queued owner fiber that
     * wakes from a timer. Neither runs before explicit VM teardown. */
    BenderEVGenericMessage msg = {0};
    msg.argp = bender_unwrap_abstract(values[0]);
    bender_ev_post_event(&bender_vm, release_for_deinit, msg);
    bender_deinit();
    assert(release_calls == 1);
    assert(!bender_vm_is_deinitializing());
    assert(!bender_vm_quiesce_pending());
    assert(!bender_proc_lanes_exits_pending());
}

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender result;
    assert(!bender_dostring(env, "(proc/lanes)", "lane-ownership", &result));
    size_t roots = bender_vm.root_count;
    BenderAtomicInt listeners = bender_vm.listener_count;

    uint32_t creates = callprof_test_creates();
    assert(!bender_dostring(env,
            "(let [worker (dyn :proc-lane-worker)]"
            "  (setdyn :proc-lane-worker (fn [x y] [x y]))"
            "  (def [ok err] (protect (proc/lanes-start 2)))"
            "  (setdyn :proc-lane-worker worker)"
            "  (and (not ok) (= err \"proc/lane-worker must accept a launch tuple\")"
            "       (zero? (proc/lanes))))",
            "lane-ownership", &result));
    assert(bender_truthy(result));
    assert(callprof_test_creates() == creates);
    assert(bender_vm.root_count == roots);
    assert(bender_vm.listener_count == listeners);

    bender_lane_test_fail_create(2);
    assert(!bender_dostring(env,
            "(let [[ok err] (protect (proc/lanes-start 3))]"
            "  (and (not ok) (string/find \"failed to spawn worker lane thread\" (string err))"
            "       (zero? (proc/lanes))))",
            "lane-ownership", &result));
    assert(bender_truthy(result));
    assert(callprof_test_creates() & CALLPROF_LANE_START);
    assert(!(callprof_test_order_failures() & CALLPROF_LANE_START));
    assert(callprof_vm_count() == 1);
    assert(bender_vm.root_count == roots);
    assert(bender_vm.listener_count == listeners);

    bender_lane_test_fail_create(0);
    check_partial_marshal(env);
    assert(!bender_dostring(env,
            "(let [started (proc/lanes-start 2)] (proc/lanes-stop) started)",
            "lane-ownership", &result));
    assert(bender_checktype(result, BENDER_NUMBER) && bender_unwrap_number(result) == 2);
    assert(bender_vm.root_count == roots);
    assert(bender_vm.listener_count == listeners);

    /* The worker stays alive through the stop grace. bender_dostring drains
     * its late completion before returning, including the owner-loop ref. */
    assert(!bender_dostring(env,
            "(let [worker (dyn :proc-lane-worker) gate (ev/thread-chan 1)]"
            "  (setdyn :proc-lane-worker (fn [launch]"
            "    (worker launch) (when (pos? (launch 1)) (ev/take gate))))"
            "  (proc/lanes-start 1)"
            "  (setdyn :proc-lane-worker worker)"
            "  (proc/lanes-stop)"
            "  (ev/give gate true))",
            "lane-ownership", &result));
    assert(bender_vm.root_count == roots);
    assert(bender_vm.listener_count == listeners);
    check_deinit_with_detached_lane(env);

    /* Explicit teardown releases process-wide ownership for a fresh VM. */
    assert(!bender_init());
    env = bender_core_env(NULL);
    assert(!bender_dostring(env,
            "(let [started (proc/lanes-start 1)] (proc/lanes-stop) started)",
            "lane-ownership", &result));
    assert(bender_checktype(result, BENDER_NUMBER) && bender_unwrap_number(result) == 1);
    bender_deinit();
    puts("PASS lane ownership after partial startup, detached completion and VM teardown");
    return 0;
}

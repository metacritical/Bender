/* AI-authored regression; link against a BENDER_CALLPROF_TEST library built
 * with BENDER_CALLPROF enabled (as for test-callprof-routes). */
#include <assert.h>
#include <stdio.h>

#include <bender.h>
#include "callprof.h"
#include "state.h"

void bender_lane_test_fail_create(int32_t lane);

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender result;
    assert(!bender_dostring(env, "(proc/lanes)", "lane-ownership", &result));
    size_t roots = bender_vm.root_count;
    BenderAtomicInt listeners = bender_vm.listener_count;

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
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    puts("PASS lane ownership after partial startup and detached completion");
    return 0;
}

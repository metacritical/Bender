/* AI-authored diagnostic-only companion for wpo_jit_modes.py.
 * Generated executors maintain their own counters in telemetry builds.
 * Selecting a report destination here leaves the launcher JIT enabled
 * and the interpreter's work counters off. Only executor counts are used. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

extern void native_work_profile_path(const char *);
static uint64_t branch_hits, retired;

void wpo_measure_retire(void) {
    __atomic_fetch_add(&retired, 1, __ATOMIC_RELAXED);
}

void wpo_measure_branch(void) {
    __atomic_fetch_add(&branch_hits, 1, __ATOMIC_RELAXED);
}

static void report_branches(void) {
    fprintf(stderr, "wpo-retired: %llu\n",
            (unsigned long long)__atomic_load_n(&retired, __ATOMIC_RELAXED));
    fprintf(stderr, "wpo-branch-hits: %llu\n",
            (unsigned long long)__atomic_load_n(&branch_hits, __ATOMIC_RELAXED));
}

__attribute__((constructor)) static void select_report(void) {
    const char *path = getenv("WPO_JOINT_REPORT");
    if (path) native_work_profile_path(path);
    if (atexit(report_branches)) abort();
}

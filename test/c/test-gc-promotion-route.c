/* AI-authored promotion boundary regression using the actual collector.
 * Only the pacing inputs are seeded; no fabricated heap objects, allocator
 * observer, pause timing assertion, or changes to collection policy. */
#include "state.h"
#include "gc.h"
#include "gc_minor_reclaim.h"
#include <stdio.h>
#include <stdlib.h>

#define MIB ((size_t) 1024 * 1024)
#define REQUIRE(name, expr) do { if (!(expr)) { \
    fprintf(stderr, "%s: promotion route check failed: %s\n", name, #expr); \
    exit(1); \
} } while (0)

static void check_route(const char *name, size_t live, size_t interval,
                        size_t debt, int want_major, int suspended) {
    /* Give each test a real freshly collected heap. Save the actual live
     * census, then substitute only policy inputs for this single request. */
    bender_collect();
    size_t original_live = bender_vm.gc_live_bytes;
    size_t original_interval = bender_vm.gc_interval;
    REQUIRE(name, !bender_vm.gc_suspend && !bender_vm.gc_active);
    REQUIRE(name, bender_vm.next_collection == 0 && bender_vm.gc_promoted == 0);
    bender_vm.gc_live_bytes = live;
    bender_vm.gc_interval = interval;
    bender_gc_promoted(debt);
    REQUIRE(name, bender_vm.gc_promoted == debt);
    REQUIRE(name, bender_gc_promotion_due() == want_major);

    BenderLaneProbe *probe = bender_lane_probe_self();
    double major = probe->major, minor = probe->gminor;
    int lock = suspended ? bender_gclock() : 0;
    bender_collect_minor();
    if (suspended) bender_gcunlock(lock);
    REQUIRE(name, !bender_vm.gc_active && !bender_vm.gc_suspend);
    REQUIRE(name, probe->major == major + (!suspended && want_major));
    REQUIRE(name, probe->gminor == minor + (!suspended && !want_major));
    if (!suspended && want_major) {
        REQUIRE(name, bender_vm.gc_promoted == 0 && bender_vm.next_collection == 0);
        REQUIRE(name, !bender_gc_promotion_due());
    } else {
        if (suspended) REQUIRE(name, bender_vm.gc_promoted == debt);
        REQUIRE(name, bender_vm.gc_live_bytes == live);
        bender_vm.gc_live_bytes = original_live;
        /* Discard synthetic debt before the next independent trial. */
        bender_vm.gc_promoted = 0;
    }
    bender_vm.gc_interval = original_interval;
}

int main(void) {
    REQUIRE("initialization", bender_init() == 0);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    size_t real_live = bender_vm.gc_live_bytes, real_interval = bender_vm.gc_interval;
    REQUIRE("zero guard", bender_vm.gc_promoted == 0);
    bender_vm.gc_live_bytes = bender_vm.gc_interval = 0;
    REQUIRE("zero guard", !bender_gc_promotion_due());
    bender_vm.gc_live_bytes = real_live;
    bender_vm.gc_interval = real_interval;

    check_route("interval-dominant below", 4*MIB, 8*MIB, 8*MIB-1, 0, 0);
    check_route("interval-dominant exact", 4*MIB, 8*MIB, 8*MIB, 1, 0);
    check_route("live-dominant below", 8*MIB, 4*MIB, 8*MIB-1, 0, 0);
    check_route("live-dominant exact", 8*MIB, 4*MIB, 8*MIB, 1, 0);
    check_route("suspended at limit", 8*MIB, 4*MIB, 8*MIB, 1, 1);
    Bender result;
    REQUIRE("after collection", bender_dostring(env,"(+ 20 22)","after-promotion",&result) == 0);
    REQUIRE("after collection", bender_equals(result,bender_wrap_integer(42)));
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    puts("GC promotion route: exact floor and live thresholds, suspended request, zero guard");
    return 0;
}

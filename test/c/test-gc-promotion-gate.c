/* AI-authored routing fixture: real slab promotion debt, controlled
 * dispatch counters and interval, real interpreter C-return boundaries. */
#include "state.h"
#include "gc.h"
#include "gc_internal.h"
#include "gc_minor_reclaim.h"
#include "vm_gc_gate_impl.h"
#include <stdio.h>
#include <stdlib.h>

#define COHORT 512
#define REQUIRE(expr) do { if (!(expr)) { \
    fprintf(stderr, "GC promotion gate failed: %s (line %d)\n", #expr, __LINE__); \
    exit(1); \
} } while (0)

static BenderArray *holder;
static BenderFiber *fiber;
static BenderLaneProbe *probe;
static double major, minor, scoped;
static size_t debt, original_interval;
static int stage;

static void verify_population(void) {
    REQUIRE(holder->count == COHORT);
    for (int32_t i = 0; i < COHORT; ++i) {
        REQUIRE(bender_checktype(holder->data[i], BENDER_ARRAY));
        BenderArray *cell = bender_unwrap_array(holder->data[i]);
        REQUIRE(cell->count == 2);
        REQUIRE(bender_equals(cell->data[0], bender_wrap_integer(i)));
        REQUIRE(bender_equals(cell->data[1], bender_wrap_integer(-i)));
    }
}

static void verify_route(int majors, int scopes) {
    REQUIRE(probe->major == major + majors);
    REQUIRE(probe->gminor == minor);
    REQUIRE(probe->sm_other == scoped + scopes);
    verify_population();
}

static Bender boundary(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    REQUIRE(bender_equals(argv[0], bender_wrap_integer(stage)));
    REQUIRE(bender_vm.fiber == fiber && fiber->gc_owner && !fiber->proc && !fiber->heap_strict);
    REQUIRE(bender_vm.next_collection == 0 && !bender_vm.gc_suspend && !bender_vm.gc_active);
    switch (stage++) {
        case 0:
            /* Debt alone is not a gate input. Both dispatch counters are zero. */
            verify_route(0, 0);
            REQUIRE(bender_gc_promotion_due());
            REQUIRE(!fiber->gc_nursery_bytes && !bender_vm.gc_young_bytes);
            break;
        case 1:
            verify_route(0, 0);
            REQUIRE(bender_vm.gc_promoted == debt && bender_gc_promotion_due());
            /* Both gates due: a real scoped minor wins without spending
             * promotion debt. No ordinary major-pressure crossing. */
            fiber->gc_nursery_bytes = bender_vm.gc_minor_threshold + BENDER_FIBER_MINOR_EXTRA(fiber);
            bender_vm.gc_young_bytes = bender_vm.gc_minor_threshold +
                (size_t)bender_vm.block_count * BENDER_FIBER_MINOR_SCALE;
            break;
        case 2:
            verify_route(0, 1);
            REQUIRE(!fiber->gc_nursery_bytes && fiber->gc_minor_blocks == bender_vm.block_count);
            REQUIRE(bender_vm.gc_promoted == debt && bender_gc_promotion_due());
            /* Re-establish the controlled global trigger explicitly. Only
             * this request reaches the promotion check in the global minor. */
            bender_vm.gc_young_bytes = bender_vm.gc_minor_threshold +
                (size_t)bender_vm.block_count * BENDER_FIBER_MINOR_SCALE;
            break;
        case 3:
            verify_route(1, 1);
            REQUIRE(!bender_vm.gc_promoted && !bender_gc_promotion_due());
            REQUIRE(!bender_vm.gc_young_bytes);
            bender_vm.gc_interval = original_interval;
            break;
        default:
            REQUIRE(0);
    }
    return argv[0];
}

int main(void) {
    REQUIRE(bender_init() == 0);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    bender_def(env, "fixture-boundary", bender_wrap_cfunction(boundary), NULL);
    Bender fn, out;
    REQUIRE(bender_dostring(env,
        "(fn [] (fixture-boundary 0) (fixture-boundary 1) (fixture-boundary 2) (fixture-boundary 3) 4)",
        "promotion-gate", &fn) == 0);
    REQUIRE(bender_checktype(fn, BENDER_FUNCTION));
    bender_gcroot(fn);
    fiber = bender_fiber(bender_unwrap_function(fn), 64, 0, NULL);
    REQUIRE(fiber != NULL);
    bender_gcroot(bender_wrap_fiber(fiber));
    holder = bender_array(COHORT);
    bender_gcroot(bender_wrap_array(holder));
    for (int32_t i = 0; i < COHORT; ++i) {
        Bender pair[] = {bender_wrap_integer(i), bender_wrap_integer(-i)};
        bender_array_push(holder, bender_wrap_array(bender_array_n(pair, 2)));
    }
    bender_collect();
    original_interval = bender_vm.gc_interval;
    debt = bender_vm.gc_live_bytes;
    REQUIRE(debt >= COHORT * 32u && !bender_vm.gc_promoted);
    bender_vm.gc_interval = debt;
    probe = bender_lane_probe_self();
    major = probe->major;
    minor = probe->gminor;
    for (int age = 1; age <= BENDER_SLAB_OLD_AGE; ++age) {
        REQUIRE(!bender_gc_promotion_due());
        bender_collect_minor();
        REQUIRE(probe->major == major && probe->gminor == minor + age);
    }
    REQUIRE(bender_vm.gc_promoted == debt && bender_gc_promotion_due());
    minor = probe->gminor;
    scoped = probe->sm_other;
    REQUIRE(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    REQUIRE(stage == 4 && bender_equals(out, bender_wrap_integer(4)));
    verify_route(1, 1);
    bender_gcunroot(bender_wrap_array(holder));
    bender_gcunroot(bender_wrap_fiber(fiber));
    bender_gcunroot(fn);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    puts("GC promotion gate: debt alone idle, scoped minor preserves debt, global request redirects");
    return 0;
}

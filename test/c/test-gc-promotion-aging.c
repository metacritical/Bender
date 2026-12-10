/* AI-authored promotion accounting witness using only real rooted objects.
 * No synthetic debt, page mutation, allocator interception, or timing. */
#include "state.h"
#include "gc.h"
#include "gc_internal.h"
#include "gc_minor_reclaim.h"
#include <stdio.h>
#include <stdlib.h>

#define COHORT 512
#define REQUIRE(expr) do { if (!(expr)) { \
    fprintf(stderr, "GC promotion aging failed at %d: %s\n", __LINE__, #expr); \
    exit(1); \
} } while (0)

static size_t live_at_age(int age) {
    BenderSlabState *ss = bender_vm.slab_state;
    REQUIRE(ss != NULL);
    size_t bytes = 0;
    for (int i = 0; i < BENDER_SLAB_NCLASSES; ++i) {
        for (BenderSlabPage *p = ss->pages[i]; p; p = p->next) {
            REQUIRE(p->age >= 0 && p->age <= BENDER_SLAB_OLD_AGE && p->live >= 0);
            if (p->age == age) bytes += (size_t)p->live * bender_slab_classes[i];
        }
    }
    return bytes;
}

static void check_cohort(BenderArray *root) {
    REQUIRE(root->count == COHORT);
    for (int32_t i = 0; i < COHORT; ++i) {
        REQUIRE(bender_checktype(root->data[i], BENDER_ARRAY));
        BenderArray *cell = bender_unwrap_array(root->data[i]);
        REQUIRE(cell->count == 2);
        REQUIRE(bender_equals(cell->data[0], bender_wrap_integer(i)));
        REQUIRE(bender_equals(cell->data[1], bender_wrap_integer(-i)));
    }
}

static void check_epoch(BenderArray *root) {
    bender_collect();
    check_cohort(root);
    const size_t occupied = live_at_age(0);
    REQUIRE(occupied >= COHORT * 32u && occupied < bender_vm.gc_interval);
    REQUIRE(occupied == bender_vm.gc_live_bytes && bender_vm.gc_promoted == 0);
    REQUIRE(live_at_age(1) == 0 && live_at_age(2) == 0);
    BenderLaneProbe *probe = bender_lane_probe_self();
    const double major = probe->major, minor = probe->gminor;
    for (int step = 1; step <= 3; ++step) {
        REQUIRE(!bender_gc_promotion_due());
        bender_collect_minor();
        REQUIRE(probe->major == major && probe->gminor == minor + step);
        check_cohort(root);
        REQUIRE(live_at_age(0) == 0);
        REQUIRE(live_at_age(1) == (step == 1 ? occupied : 0));
        REQUIRE(live_at_age(2) == (step >= 2 ? occupied : 0));
        REQUIRE(bender_vm.gc_promoted == (step >= 2 ? occupied : 0));
        REQUIRE(bender_vm.gc_live_bytes == occupied);
    }
}

int main(void) {
    REQUIRE(bender_init() == 0);
    BenderArray *root = bender_array(COHORT);
    bender_gcroot(bender_wrap_array(root));
    for (int32_t i = 0; i < COHORT; ++i) {
        Bender pair[] = {bender_wrap_integer(i), bender_wrap_integer(-i)};
        bender_array_push(root, bender_wrap_array(bender_array_n(pair, 2)));
    }
    /* Keep the redirect out of this test so a third minor can demonstrate
     * no double charge. The separate route test covers redirect equality. */
    const size_t interval = bender_vm.gc_interval;
    bender_vm.gc_interval = (size_t)32 * 1024 * 1024;
    check_epoch(root);
    check_epoch(root);
    bender_gcunroot(bender_wrap_array(root));
    bender_vm.gc_interval = interval;
    bender_collect();
    REQUIRE(bender_vm.gc_promoted == 0);
    bender_deinit();
    puts("GC promotion aging: real surviving slots charged once per epoch, reset and re-aged");
    return 0;
}

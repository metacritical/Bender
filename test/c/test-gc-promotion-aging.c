/* AI-authored promotion accounting witness using only real rooted objects.
 * The fixture sets an interval to bracket the real post-major watermark.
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

static void check_population(BenderArray *root, size_t occupied, int age) {
    check_cohort(root);
    for (int i = 0; i <= BENDER_SLAB_OLD_AGE; ++i)
        REQUIRE(live_at_age(i) == (i == age ? occupied : 0));
    REQUIRE(bender_vm.gc_live_bytes == occupied);
    REQUIRE(bender_vm.gc_promoted == (age == BENDER_SLAB_OLD_AGE ? occupied : 0));
    REQUIRE(bender_vm.next_collection == 0);
}

/* Begin with an unmodified real major and derive the limit only from the
 * surviving slots. Keep allocation pressure at the observed post-major
 * zero; the only test override is the interval, never the debt or census. */
static size_t check_epoch(BenderArray *root, int redirect) {
    bender_collect();
    const size_t occupied = live_at_age(0);
    REQUIRE(occupied >= COHORT * 32u && occupied < SIZE_MAX);
    check_population(root, occupied, 0);
    const size_t interval = bender_vm.gc_interval;
    bender_vm.gc_interval = occupied + (redirect ? 0 : 1);
    BenderLaneProbe *probe = bender_lane_probe_self();
    const double major = probe->major, minor = probe->gminor;
    for (int step = 1; step <= BENDER_SLAB_OLD_AGE; ++step) {
        REQUIRE(!bender_gc_promotion_due());
        bender_collect_minor();
        REQUIRE(probe->major == major && probe->gminor == minor + step);
        check_population(root, occupied, step);
    }
    REQUIRE(bender_gc_promotion_due() == redirect);
    REQUIRE(bender_vm.next_collection < bender_vm.gc_interval);
    bender_collect_minor();
    REQUIRE(probe->major == major + redirect);
    REQUIRE(probe->gminor == minor + BENDER_SLAB_OLD_AGE + !redirect);
    check_population(root, occupied, redirect ? 0 : BENDER_SLAB_OLD_AGE);
    REQUIRE(!bender_gc_promotion_due());
    bender_vm.gc_interval = interval;
    return occupied;
}

int main(void) {
    REQUIRE(bender_init() == 0);
    BenderArray *root = bender_array(COHORT);
    bender_gcroot(bender_wrap_array(root));
    for (int32_t i = 0; i < COHORT; ++i) {
        Bender pair[] = {bender_wrap_integer(i), bender_wrap_integer(-i)};
        bender_array_push(root, bender_wrap_array(bender_array_n(pair, 2)));
    }
    /* Same survivors: one byte below stays minor without recharging; exact
     * equality redirects. Both epochs independently re-age rooted slots. */
    const size_t below = check_epoch(root, 0);
    const size_t exact = check_epoch(root, 1);
    REQUIRE(below == exact);
    bender_gcunroot(bender_wrap_array(root));
    bender_collect();
    REQUIRE(bender_vm.gc_promoted == 0);
    bender_deinit();
    puts("GC promotion aging: real debt one below stays minor; equality redirects to major");
    return 0;
}

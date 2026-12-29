/* AI-authored VM birth/promotion fixture for inline small-array storage
 * (docs/internals/inline-small-arrays.md), ported from the inline8 layout's
 * promotion fixture (test-inline8-promotion.c, which is kept): the same
 * eight-element VM MAKE_ARRAY cohort, built once with inline storage (the
 * default) and once with -DBENDER_ARRAY_INLINE_MAX=0 (classic separate
 * storage) as the control. */
#include "../../src/core/bender-features.h"
#include <stdio.h>
#include <stdlib.h>
#include ARRAY_INLINE_PROMOTION_AMALGAMATION

#if BENDER_ARRAY_INLINE_MAX > 0
#define BORN_INLINE 1
#else
#define BORN_INLINE 0
#endif

#define COHORT 49152
#define INITIAL_INTERVAL ((size_t)4 * 1024 * 1024)
#define REQUIRE(expr) do { if (!(expr)) { \
    fprintf(stderr, "inline array promotion failed at %d: %s\n", __LINE__, #expr); \
    exit(1); \
} } while (0)

static size_t occupied_at(int age) {
    BenderSlabState *ss = bender_vm.slab_state;
    REQUIRE(ss != NULL);
    size_t bytes = 0;
    for (int i = 0; i < BENDER_SLAB_NCLASSES; ++i)
        for (BenderSlabPage *p = ss->pages[i]; p; p = p->next) {
            REQUIRE(p->live >= 0 && p->age >= 0 && p->age <= BENDER_SLAB_OLD_AGE);
            if (p->age == age) bytes += (size_t)p->live * bender_slab_classes[i];
        }
    return bytes;
}

static void witness(BenderArray *holder, int born_inline, int age, int32_t count) {
    REQUIRE(holder->count == count);
    const size_t expected_slot = born_inline ? 96 : 32;
    for (int32_t i = 0; i < count; ++i) {
        Bender item = holder->data[i];
        REQUIRE(bender_checktype(item, BENDER_ARRAY));
        BenderArray *a = bender_unwrap_array(item);
        REQUIRE(a->count == 8 && a->capacity == 8);
        REQUIRE(!!(a->gc.flags & BENDER_ARRAY_FLAG_INLINE) == born_inline);
        BenderSlabPage *page = bender_slab_page_for(a);
        REQUIRE(page != NULL && page->class_index >= 0 && page->class_index < BENDER_SLAB_NCLASSES);
        REQUIRE(bender_slab_classes[page->class_index] == expected_slot);
        if (age >= 0) REQUIRE(page->age == age);
        if (born_inline)
            REQUIRE((void *)a->data == (void *)((char *)a + BENDER_ARRAY_INLINE_OFFSET));
        for (int j = 0; j < 8; ++j)
            REQUIRE(bender_equals(a->data[j], bender_wrap_integer(i + j)));
    }
}

static size_t occupied_in_class(int class_index) {
    BenderSlabState *ss = bender_vm.slab_state;
    size_t bytes = 0;
    for (BenderSlabPage *p = ss->pages[class_index]; p; p = p->next)
        bytes += (size_t)p->live * bender_slab_classes[class_index];
    return bytes;
}

static void check_route(BenderArray *holder, int born_inline, int drop) {
    bender_collect();
    witness(holder, born_inline, 0, COHORT);
    const size_t occupied = occupied_at(0);
    REQUIRE(occupied == bender_vm.gc_live_bytes && bender_vm.gc_promoted == 0);
    REQUIRE(occupied >= COHORT * (born_inline ? 96u : 32u));
    REQUIRE(bender_vm.gc_interval == INITIAL_INTERVAL);
    REQUIRE(born_inline ? occupied > INITIAL_INTERVAL : occupied < INITIAL_INTERVAL);

    BenderLaneProbe *probe = bender_lane_probe_self();
    const double major = probe->major, minor = probe->gminor;
    for (int age = 1; age <= BENDER_SLAB_OLD_AGE; ++age) {
        REQUIRE(!bender_gc_promotion_due());
        bender_collect_minor();
        REQUIRE(probe->major == major && probe->gminor == minor + age);
        witness(holder, born_inline, age, COHORT);
        REQUIRE(occupied_at(age) == occupied);
        REQUIRE(bender_vm.gc_promoted == (age == BENDER_SLAB_OLD_AGE ? occupied : 0));
    }
    /* No allocations since the baseline major. Above the interval, the
     * real post-major live watermark itself sets the promotion limit. */
    REQUIRE(bender_vm.next_collection == 0 && bender_vm.gc_live_bytes == occupied);
    REQUIRE(bender_vm.gc_interval == INITIAL_INTERVAL && bender_gc_promotion_due() == born_inline);
    const size_t slot = born_inline ? 96u : 32u;
    const int class_index = bender_slab_class_for(slot);
    REQUIRE(class_index >= 0 && class_index < BENDER_SLAB_NCLASSES && bender_slab_classes[class_index] == slot);
    const size_t class_before = occupied_in_class(class_index);
    const int32_t kept = drop ? COHORT / 2 : COHORT;
    const size_t release = (size_t)(COHORT - kept) * slot;
    REQUIRE(class_before >= release && occupied >= release);
    if (drop) bender_array_setcount(holder, kept);
    REQUIRE(bender_vm.next_collection == 0 && bender_vm.gc_promoted == occupied);
    REQUIRE(occupied_at(BENDER_SLAB_OLD_AGE) == occupied);

    bender_collect_minor();
    REQUIRE(probe->major == major + born_inline);
    REQUIRE(probe->gminor == minor + BENDER_SLAB_OLD_AGE + !born_inline);
    const int age = born_inline ? 0 : BENDER_SLAB_OLD_AGE;
    const size_t released_on_request = born_inline ? release : 0;
    witness(holder, born_inline, age, kept);
    REQUIRE(occupied_at(age) == occupied - released_on_request);
    REQUIRE(bender_vm.gc_live_bytes == occupied - released_on_request);
    REQUIRE(occupied_in_class(class_index) == class_before - released_on_request);
    REQUIRE(bender_vm.gc_promoted == (born_inline ? 0 : occupied));
    REQUIRE(bender_vm.next_collection == 0 && bender_vm.gc_interval == INITIAL_INTERVAL);
    if (drop && !born_inline) {
        bender_collect();
        REQUIRE(probe->major == major + 1 && probe->gminor == minor + BENDER_SLAB_OLD_AGE + 1);
        witness(holder, born_inline, 0, kept);
        REQUIRE(occupied_at(0) == occupied - release && bender_vm.gc_live_bytes == occupied - release);
        REQUIRE(occupied_in_class(class_index) == class_before - release);
        REQUIRE(bender_vm.gc_promoted == 0 && bender_vm.next_collection == 0);
    }
    printf("Inline array promotion: %d witnessed %s births (%zu-byte slots); "
           "live-slots=%zu interval=%zu next=%s dropped=%d reclaimed-by-request=%zu reclaimed-by-explicit-major=%zu\n",
           COHORT, born_inline ? "inline" : "classic", slot, occupied, INITIAL_INTERVAL,
           born_inline ? "major" : "minor", COHORT-kept, released_on_request, release-released_on_request);
}

int main(int argc, char **argv) {
    /* argv[1] states the arm the binary was built for; a mismatch fails. */
    REQUIRE(argc == 3 && (strcmp(argv[1], "0") == 0 || strcmp(argv[1], "1") == 0));
    REQUIRE(strcmp(argv[2], "keep") == 0 || strcmp(argv[2], "drop") == 0);
    const int born_inline = argv[1][0] == '1';
    const int drop = strcmp(argv[2], "drop") == 0;
    REQUIRE(born_inline == BORN_INLINE);
    REQUIRE(bender_init() == 0);
    REQUIRE(bender_vm.gc_interval == INITIAL_INTERVAL);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender maker;
    REQUIRE(bender_dostring(env,"(fn [i] @[i (+ i 1) (+ i 2) (+ i 3) (+ i 4) (+ i 5) (+ i 6) (+ i 7)])",
                            "inline-array-maker",&maker) == 0);
    REQUIRE(bender_checktype(maker, BENDER_FUNCTION));
    bender_gcroot(maker);
    BenderArray *holder = bender_array(COHORT);
    bender_gcroot(bender_wrap_array(holder));
    BenderFiber *fiber = NULL;
    for (int32_t i = 0; i < COHORT; ++i) {
        Bender value = bender_wrap_integer(i), item;
        REQUIRE(bender_pcall(bender_unwrap_function(maker), 1, &value, &item, &fiber) == BENDER_SIGNAL_OK);
        /* The holder was preallocated; this push cannot resize it. */
        bender_array_push(holder, item);
        if (i == 0) bender_gcroot(bender_wrap_fiber(fiber));
    }
    bender_gcunroot(bender_wrap_fiber(fiber));
    witness(holder, born_inline, -1, COHORT);
    check_route(holder, born_inline, drop);
    bender_gcunroot(bender_wrap_array(holder));
    bender_gcunroot(maker);
    bender_gcunroot(bender_wrap_table(env));
    bender_collect();
    REQUIRE(bender_vm.gc_promoted == 0);
    bender_deinit();
    return 0;
}

/* AI-authored matched VM birth/promotion fixture for the checked-in inline8
 * experiment. It does not exercise the archived variable-width patch. */
#include <stdio.h>
#include <stdlib.h>
#include INLINE8_PROMOTION_AMALGAMATION

#ifndef BENDER_EXPERIMENTAL_ARRAY_INLINE8
#error "This test must compile the opt-in layout in both comparison arms"
#endif

#define COHORT 49152
#define INITIAL_INTERVAL ((size_t)4 * 1024 * 1024)
#define REQUIRE(expr) do { if (!(expr)) { \
    fprintf(stderr, "inline8 promotion failed at %d: %s\n", __LINE__, #expr); \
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

static void witness(BenderArray *holder, int born_inline, int age) {
    REQUIRE(holder->count == COHORT);
    const size_t expected_slot = born_inline ? 96 : 32;
    for (int32_t i = 0; i < COHORT; ++i) {
        Bender item = holder->data[i];
        REQUIRE(bender_checktype(item, BENDER_ARRAY));
        BenderArray *a = bender_unwrap_array(item);
        REQUIRE(a->count == 8 && a->capacity == 8);
        REQUIRE(!!(a->gc.flags & BENDER_ARRAY_FLAG_INLINE8) == born_inline);
        BenderSlabPage *page = bender_slab_page_for(a);
        REQUIRE(page != NULL && page->class_index >= 0 && page->class_index < BENDER_SLAB_NCLASSES);
        REQUIRE(bender_slab_classes[page->class_index] == expected_slot);
        if (age >= 0) REQUIRE(page->age == age);
        if (born_inline)
            REQUIRE((void *)a->data == (void *)((char *)a + offsetof(BenderArrayInline8, values)));
        for (int j = 0; j < 8; ++j)
            REQUIRE(bender_equals(a->data[j], bender_wrap_integer(i + j)));
    }
}

static void check_route(BenderArray *holder, int born_inline) {
    bender_collect();
    witness(holder, born_inline, 0);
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
        witness(holder, born_inline, age);
        REQUIRE(occupied_at(age) == occupied);
        REQUIRE(bender_vm.gc_promoted == (age == BENDER_SLAB_OLD_AGE ? occupied : 0));
    }
    /* No allocations since the baseline major. Above the interval, the
     * real post-major live watermark itself sets the promotion limit. */
    REQUIRE(bender_vm.next_collection == 0 && bender_vm.gc_live_bytes == occupied);
    REQUIRE(bender_vm.gc_interval == INITIAL_INTERVAL && bender_gc_promotion_due() == born_inline);
    bender_collect_minor();
    REQUIRE(probe->major == major + born_inline);
    REQUIRE(probe->gminor == minor + BENDER_SLAB_OLD_AGE + !born_inline);
    const int age = born_inline ? 0 : BENDER_SLAB_OLD_AGE;
    witness(holder, born_inline, age);
    REQUIRE(occupied_at(age) == occupied && bender_vm.gc_live_bytes == occupied);
    REQUIRE(bender_vm.gc_promoted == (born_inline ? 0 : occupied));
    REQUIRE(bender_vm.next_collection == 0 && bender_vm.gc_interval == INITIAL_INTERVAL);
    printf("Inline8 promotion: %d witnessed %s births (%u-byte slots); "
           "live-slots=%zu interval=%zu next=%s\n", COHORT, born_inline ? "inline" : "classic",
           born_inline ? 96u : 32u, occupied, INITIAL_INTERVAL, born_inline ? "major" : "minor");
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2 && (strcmp(argv[1], "0") == 0 || strcmp(argv[1], "1") == 0));
    const int born_inline = argv[1][0] == '1';
    REQUIRE(bender_init() == 0 && bender_vm.array_inline8 == born_inline);
    REQUIRE(bender_vm.gc_interval == INITIAL_INTERVAL);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender maker;
    REQUIRE(bender_dostring(env,"(fn [i] @[i (+ i 1) (+ i 2) (+ i 3) (+ i 4) (+ i 5) (+ i 6) (+ i 7)])",
                            "inline8-maker",&maker) == 0);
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
    witness(holder, born_inline, -1);
    check_route(holder, born_inline);
    bender_gcunroot(bender_wrap_array(holder));
    bender_gcunroot(maker);
    bender_gcunroot(bender_wrap_table(env));
    bender_collect();
    REQUIRE(bender_vm.gc_promoted == 0);
    bender_deinit();
    return 0;
}

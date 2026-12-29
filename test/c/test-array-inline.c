/* AI-authored: inline small-array storage contract (array_cells.h).
 * Births, capacity rounding to the slab class, spill on growth with its
 * pressure charge, trim, weak arrays and collections. The allocator hooks
 * abort if any free or realloc ever receives a pointer inside a GC slab page,
 * which is where inline elements live. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
static int hooks_on;
static int slab_pointer_seen;
static int in_slab(void *p);
static void *test_realloc(void *p, size_t n) {
    if (hooks_on && p && in_slab(p)) slab_pointer_seen++;
    return realloc(p, n);
}
static void test_free(void *p) {
    if (hooks_on && p && in_slab(p)) slab_pointer_seen++;
    free(p);
}
#define bender_realloc(P, N) test_realloc((P), (N))
#define bender_free(P) test_free((P))
#include ARRAY_INLINE_AMALGAMATION

static int in_slab(void *p) {
    return bender_vm.slab_state && bender_slab_page_for(p) != NULL;
}

static Bender *inline_slots(BenderArray *a) {
    return ((BenderArrayInline *) a)->values;
}

static void births(void) {
    for (int32_t k = 1; k <= BENDER_ARRAY_INLINE_MAX; k++) {
        BenderArray *a = bender_array(k);
        assert(bender_array_is_inline(a));
        assert(a->data == inline_slots(a) && a->count == 0 && a->capacity >= k);
        size_t bytes = BENDER_ARRAY_INLINE_OFFSET + (size_t) a->capacity * sizeof(Bender);
        int cls = bender_gcalloc_fast_class(bytes);
        assert(cls >= 0 && bender_slab_classes[cls] == bytes);
        BenderArray *w = bender_array_weak(k);
        assert(bender_array_is_inline(w) && w->data == inline_slots(w) && w->capacity == a->capacity);
    }
    int32_t classic[] = {0, -1, INT32_MIN, BENDER_ARRAY_INLINE_MAX + 1, 1000};
    for (size_t i = 0; i < sizeof(classic) / sizeof(classic[0]); i++) {
        BenderArray *a = bender_array(classic[i]);
        assert(!bender_array_is_inline(a) && a->capacity == classic[i]);
        if (classic[i] > 0) assert(a->data && !in_slab(a->data));
    }
    Bender v[BENDER_ARRAY_INLINE_MAX + 1];
    for (int i = 0; i <= BENDER_ARRAY_INLINE_MAX; i++) v[i] = bender_wrap_integer(i * 7);
    for (int32_t n = 0; n <= BENDER_ARRAY_INLINE_MAX + 1; n++) {
        BenderArray *a = bender_array_n(v, n);
        assert(a->count == n);
        assert(bender_array_is_inline(a) == (n >= 1 && n <= BENDER_ARRAY_INLINE_MAX));
        for (int32_t i = 0; i < n; i++) assert(bender_unwrap_integer(a->data[i]) == i * 7);
    }
}

static void growth(void) {
    Bender two[2] = {bender_wrap_integer(1), bender_wrap_integer(2)};
    BenderArray *a = bender_array_n(two, 2);
    bender_gcroot(bender_wrap_array(a));
    int32_t cap = a->capacity;
    Bender *slots = inline_slots(a);
    while (a->count < cap) {
        size_t before = bender_vm.next_collection;
        bender_array_push(a, bender_wrap_integer(a->count + 1));
        assert(bender_vm.next_collection == before && a->data == slots && bender_array_is_inline(a));
    }
    size_t before = bender_vm.next_collection;
    bender_array_push(a, bender_wrap_integer(a->count + 1));
    assert(!bender_array_is_inline(a) && a->data != slots && !in_slab(a->data));
    assert(a->capacity == 2 * (cap + 1));
    /* The first spill charges the whole new buffer. */
    assert(bender_vm.next_collection - before == (size_t) a->capacity * sizeof(Bender));
    for (int32_t i = 0; i < a->count; i++) assert(bender_unwrap_integer(a->data[i]) == i + 1);
    /* Later growth is the classic resize. */
    for (int i = 0; i < 100; i++) bender_array_push(a, bender_wrap_integer(a->count + 1));
    bender_collect();
    for (int32_t i = 0; i < a->count; i++) assert(bender_unwrap_integer(a->data[i]) == i + 1);
    bender_gcunroot(bender_wrap_array(a));
}

static void trim(void) {
    BenderArray *a = bender_array(3);
    bender_gcroot(bender_wrap_array(a));
    bender_array_push(a, bender_wrap_integer(5));
    Bender argv[1] = {bender_wrap_array(a)};
    /* Trim lowers the logical capacity to the count (docstring) but keeps
     * the elements in the object; growth past it spills normally. */
    cfun_array_trim(1, argv);
    assert(bender_array_is_inline(a) && a->capacity == 1 && a->data == inline_slots(a) && a->count == 1);
    bender_array_push(a, bender_wrap_integer(6));
    assert(!bender_array_is_inline(a) && a->count == 2 &&
           bender_unwrap_integer(a->data[0]) == 5 && bender_unwrap_integer(a->data[1]) == 6);
    bender_gcunroot(bender_wrap_array(a));
    /* Trimming an empty inline array drops to the empty classic state. */
    a = bender_array(3);
    bender_gcroot(bender_wrap_array(a));
    argv[0] = bender_wrap_array(a);
    cfun_array_trim(1, argv);
    assert(!bender_array_is_inline(a) && a->capacity == 0 && a->data == NULL);
    bender_array_push(a, bender_wrap_integer(9));
    assert(a->count == 1 && bender_unwrap_integer(a->data[0]) == 9);
    bender_array_ensure(a, 64, 1);
    assert(!bender_array_is_inline(a));
    cfun_array_trim(1, argv);
    assert(a->capacity == 1 && bender_unwrap_integer(a->data[0]) == 9);
    bender_gcunroot(bender_wrap_array(a));
}

static void collections(void) {
    /* A rooted chain of inline nodes survives, everything else dies. */
    BenderArray *root = bender_array(2);
    bender_gcroot(bender_wrap_array(root));
    BenderArray *cur = root;
    for (int i = 0; i < 20000; i++) {
        Bender pair[2] = {bender_wrap_integer(i), bender_wrap_nil()};
        BenderArray *garbage = bender_array_n(pair, 2);
        (void) garbage;
        BenderArray *next = bender_array_n(pair, 2);
        bender_array_push(cur, bender_wrap_array(next));
        cur = next;
        if (i % 5000 == 0) bender_collect();
    }
    bender_collect();
    cur = root;
    int i = 0;
    while (cur->count) {
        BenderArray *next = bender_unwrap_array(cur->data[cur->count - 1]);
        assert(bender_unwrap_integer(next->data[0]) == i);
        cur = next;
        i++;
        if (cur->count < 3) break;
    }
    assert(i == 20000);
    bender_gcunroot(bender_wrap_array(root));
    bender_collect();
    /* Weak inline array: a dead referent is cleared. */
    BenderArray *w = bender_array_weak(2);
    bender_gcroot(bender_wrap_array(w));
    bender_array_push(w, bender_wrap_table(bender_table(1)));
    bender_array_push(w, bender_wrap_integer(3));
    assert(bender_array_is_inline(w));
    bender_collect();
    assert(bender_checktype(w->data[0], BENDER_NIL) && bender_unwrap_integer(w->data[1]) == 3);
    bender_gcunroot(bender_wrap_array(w));
}

int main(void) {
    assert(!bender_init());
    bender_vm.quantum = 0;
    hooks_on = 1;
    births();
    growth();
    trim();
    collections();
    bender_collect();
    hooks_on = 0;
    assert(!slab_pointer_seen);
    bender_deinit();
    printf("AI-authored inline small-array tests passed (max %d)\n", BENDER_ARRAY_INLINE_MAX);
    return 0;
}

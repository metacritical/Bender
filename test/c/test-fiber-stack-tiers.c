/* AI-authored: fiber value-stack tiers (pooled classes, 1 MiB windows,
 * malloc past the window) and the parked-stack shrink at majors.
 * Run with BENDER_LANE_PAGES unset or 0, and under BENDER_HEAP_VERIFY=1
 * (which audits every pool slot and window against the fiber census). */
#include "state.h"
#include "fiber.h"
#include "gc.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int tiers_on;

static Bender eval(BenderTable *env, const char *source) {
    Bender out;
    assert(!bender_dostring(env, source, "stack-tiers", &out));
    return out;
}

static BenderGcArenaStats stats(void) {
    BenderGcArenaStats s;
    bender_gc_arena_stats(&s);
    return s;
}

/* Mirror of the shrink target: next power of two >= 2 * top, at least 32. */
static size_t bender_stack_target_bytes(int32_t top) {
    size_t cap = 32;
    while (cap < 2 * (size_t) top) cap <<= 1;
    return cap * sizeof(Bender);
}

static int is_window(const BenderFiber *f) {
    return NULL != f->value_stack_page &&
           0x53574E44u == *(const uint32_t *) f->value_stack_page;
}

static void fill(BenderFiber *f, int32_t from, int32_t to, int salt) {
    for (int32_t j = from; j < to; j++) f->data[j] = bender_wrap_integer(j ^ salt);
}

static void check(BenderFiber *f, int32_t from, int32_t to, int salt) {
    for (int32_t j = from; j < to; j++)
        assert(bender_unwrap_integer(f->data[j]) == (j ^ salt));
}

/* Resume through quantum preemptions (INTERRUPT is a parked status too). */
static BenderSignal resume(BenderFiber *f, Bender *out) {
    BenderSignal sig;
    do {
        sig = bender_continue(f, bender_wrap_nil(), out);
    } while (sig == BENDER_SIGNAL_INTERRUPT);
    return sig;
}

/* Growth through every class, into a window (in place, stable address),
 * past the window (malloc) and back down. Contents survive every move. */
static void test_growth(BenderFunction *fn) {
    BenderFiber *f = bender_fiber(fn, 32, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    fill(f, 8, 32, 7);
    for (int32_t cap = 64; cap <= 256; cap *= 2) {
        bender_fiber_setcapacity(f, cap);
        assert(tiers_on ? (f->value_stack_page && !is_window(f)) : !f->value_stack_page);
        check(f, 8, 32, 7);
    }
    fill(f, 32, 256, 7);
    BenderGcArenaStats s0 = stats();
    /* 4 KiB to 16 KiB: below the window minimum, malloc as before. */
    for (int32_t cap = 512; cap <= 2048; cap *= 2) {
        bender_fiber_setcapacity(f, cap);
        assert(!f->value_stack_page);
        check(f, 8, 256, 7);
    }
    /* 128 KiB is at or above the window minimum on every page size. */
    bender_fiber_setcapacity(f, 16384);
    check(f, 8, 256, 7);
    assert(tiers_on == is_window(f));
    assert(stats().stack_window_allocs == s0.stack_window_allocs + (size_t) tiers_on);
    Bender *base = f->data;
    for (int32_t cap = 32768; cap <= 131072; cap *= 2) {
        fill(f, cap / 2 - 4, cap / 2, 7); /* top of the old capacity */
        bender_fiber_setcapacity(f, cap);
        if (tiers_on) assert(f->data == base); /* in place: no copy */
        check(f, 8, 256, 7);
        check(f, cap / 2 - 4, cap / 2, 7);
        f->data[cap - 1] = bender_wrap_integer(cap);
    }
    BenderGcArenaStats s1 = stats();
    if (tiers_on) {
        assert(s1.stack_window_grows - s0.stack_window_grows == 3);
        assert(s1.stack_windows == s0.stack_windows + 1);
    }
    /* Past 1 MiB: malloc, the window goes back. */
    bender_fiber_setcapacity(f, 131072 * 2);
    assert(!f->value_stack_page);
    check(f, 8, 256, 7);
    assert(bender_unwrap_integer(f->data[131071]) == 131072);
    assert(stats().stack_windows == s0.stack_windows);
    /* Down again: a window, malloc below its minimum, then a pooled class. */
    bender_fiber_setcapacity(f, 16384);
    assert(tiers_on == is_window(f));
    check(f, 8, 256, 7);
    bender_fiber_setcapacity(f, 1024);
    assert(!f->value_stack_page);
    check(f, 8, 256, 7);
    bender_fiber_setcapacity(f, 32);
    assert(tiers_on ? (f->value_stack_page && !is_window(f)) : !f->value_stack_page);
    check(f, 8, 32, 7);
    bender_gcunroot(bender_wrap_fiber(f));
}

/* A parked fiber after a deep excursion shrinks at the next major, to a
 * pooled class; it regrows on resume and finishes with the right answer. */
static void test_shrink_regrow(BenderTable *env) {
    Bender fn = eval(env,
        "(fn [] (defn d [k] (if (= k 0) 0 (+ 1 (d (- k 1)))))"
        "  (def keep @{:a 1}) (def a (d 3000)) (yield a)"
        "  (def b (d 3000)) (yield (+ a b (keep :a))) :done)");
    bender_gcroot(fn);
    BenderFiber *f = bender_fiber(bender_unwrap_function(fn), 32, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    Bender out;
    assert(resume(f, &out) == BENDER_SIGNAL_YIELD);
    assert(bender_unwrap_integer(out) == 3000);
    int32_t grown = f->capacity;
    assert(grown >= 4 * 3000);
    assert(tiers_on == is_window(f));
    BenderGcArenaStats s0 = stats();
    bender_collect();
    BenderGcArenaStats s1 = stats();
    assert(s1.stack_shrinks == s0.stack_shrinks + 1);
    assert(f->capacity < grown && f->capacity >= 2 * f->stacktop);
    assert(f->capacity <= 256);
    assert(tiers_on ? (f->value_stack_page && !is_window(f)) : !f->value_stack_page);
    bender_collect(); /* already small: untouched */
    assert(stats().stack_shrinks == s1.stack_shrinks);
    assert(resume(f, &out) == BENDER_SIGNAL_YIELD);
    assert(bender_unwrap_integer(out) == 6001);
    assert(f->capacity >= 4 * 3000);
    assert(resume(f, &out) == BENDER_SIGNAL_OK);
    assert(bender_checktype(out, BENDER_KEYWORD));
    bender_gcunroot(bender_wrap_fiber(f));
    bender_gcunroot(fn);
}

/* Parked deep (live extent > 128 slots) after a deeper excursion: the stack
 * stays in its window, at the same address, and only gives pages back. */
static void test_shrink_in_window(BenderTable *env) {
    Bender fn = eval(env,
        "(fn [] (defn d [k] (if (= k 0) 0 (+ 1 (d (- k 1)))))"
        "  (defn park [k] (if (= k 0) (do (d 6000) (yield :parked) :up) (park (- k 1))))"
        "  (defn nest [k] (if (= k 0) (park 0) (let [r (nest (- k 1))] r)))"
        "  (nest 600))");
    bender_gcroot(fn);
    BenderFiber *f = bender_fiber(bender_unwrap_function(fn), 32, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    Bender out;
    assert(resume(f, &out) == BENDER_SIGNAL_YIELD);
    int32_t grown = f->capacity;
    int32_t top = f->stacktop;
    assert(top > 128 && grown > 4 * top);
    /* Window-sized before and after (>= 128 KiB covers every page size). */
    assert((size_t) grown * sizeof(Bender) <= ((size_t) 1 << 20));
    assert(bender_stack_target_bytes(top) >= ((size_t) 128 << 10));
    Bender *base = f->data;
    BenderGcArenaStats s0 = stats();
    bender_collect();
    BenderGcArenaStats s1 = stats();
    assert(s1.stack_shrinks == s0.stack_shrinks + 1);
    assert(f->capacity < grown && f->capacity >= 2 * top);
    if (tiers_on) {
        assert(is_window(f) && f->data == base);
        assert(s1.stack_window_trimmed > s0.stack_window_trimmed);
    }
    assert(resume(f, &out) == BENDER_SIGNAL_OK);
    assert(bender_checktype(out, BENDER_KEYWORD));
    bender_gcunroot(bender_wrap_fiber(f));
    bender_gcunroot(fn);
}

/* A parked stack above 1 MiB (a huge malloc block) keeps its capacity: the
 * system allocator may keep a freed huge block resident, so moving it would
 * not lower the footprint. */
static void test_huge_not_shrunk(BenderTable *env) {
    Bender fn = eval(env,
        "(fn [] (defn d [k] (if (= k 0) 0 (+ 1 (d (- k 1))))) (d 100000) (yield 1) :done)");
    bender_gcroot(fn);
    BenderFiber *f = bender_fiber(bender_unwrap_function(fn), 32, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    Bender out;
    assert(resume(f, &out) == BENDER_SIGNAL_YIELD);
    assert((size_t) f->capacity * sizeof(Bender) > ((size_t) 1 << 20));
    assert(!f->value_stack_page);
    int32_t cap = f->capacity;
    BenderGcArenaStats s0 = stats();
    bender_collect();
    assert(f->capacity == cap && stats().stack_shrinks == s0.stack_shrinks);
    assert(resume(f, &out) == BENDER_SIGNAL_OK);
    bender_gcunroot(bender_wrap_fiber(f));
    bender_gcunroot(fn);
}

/* NEW fibers and fibers whose capacity is within 4x of their extent are
 * never moved. */
static void test_not_eligible(BenderFunction *fn) {
    BenderFiber *f = bender_fiber(fn, 4096, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    Bender *base = f->data;
    int32_t cap = f->capacity;
    BenderGcArenaStats s0 = stats();
    bender_collect();
    assert(f->data == base && f->capacity == cap);
    assert(stats().stack_shrinks == s0.stack_shrinks);
    bender_gcunroot(bender_wrap_fiber(f));
}

int main(void) {
    assert(!bender_init());
    tiers_on = !getenv("BENDER_LANE_PAGES") || strcmp(getenv("BENDER_LANE_PAGES"), "0");
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender fn = eval(env, "(fn [] nil)");
    bender_gcroot(fn);
    bender_collect();
    size_t windows0 = stats().stack_windows;
    test_growth(bender_unwrap_function(fn));
    test_shrink_regrow(env);
    test_shrink_in_window(env);
    test_not_eligible(bender_unwrap_function(fn));
    test_huge_not_shrunk(env);
    bender_collect();
    bender_collect();
    assert(stats().stack_windows <= windows0);
    bender_gcunroot(fn);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    printf("fiber stack tiers ok (tiers %s)\n", tiers_on ? "on" : "off");
    return 0;
}

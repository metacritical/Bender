/* Repeated full-page refill, resize/handle swaps, return/trim/cross reuse. */
#include <bender.h>
#include "arena.h"
#include "gc.h"
#include "fiber.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender fn;
    assert(!bender_dostring(env, "(fn [] nil)", "pool-fixture", &fn));
    bender_gcroot(fn);
    int enabled = !getenv("BENDER_LANE_PAGES") || strcmp(getenv("BENDER_LANE_PAGES"), "0");
    bender_collect(); bender_collect();
    BenderGcArenaStats baseline;
    bender_gc_arena_stats(&baseline);
    for (int round = 0; round < 5; round++) {
        BenderFiber *f[600];
        for (int i = 0; i < 600; i++) {
            f[i] = bender_fiber(bender_unwrap_function(fn), 32, 0, NULL);
            bender_gcroot(bender_wrap_fiber(f[i]));
            /* Live indexed prefix is empty; these sentinels test copy, not GC roots. */
            for (int j = 24; j < 32; j++) f[i]->data[j] = bender_wrap_integer(i + j);
            assert(!bender_gc_page_info(f[i]->data, NULL, NULL, NULL));
            if (enabled) assert(f[i]->value_stack_page);
            else assert(!f[i]->value_stack_page);
        }
        /* Start with full pages, grow to each class then malloc, preserving
         * a prefix. Others die before/after swaps; no collect mid-swap. */
        for (int i = 0; i < 600; i++) {
            for (int capacity = 64; capacity <= 512; capacity *= 2) {
                bender_fiber_setcapacity(f[i], capacity);
                for (int j = 24; j < 32; j++)
                    assert(bender_unwrap_integer(f[i]->data[j]) == i + j);
            }
            assert(!f[i]->value_stack_page); /* >2KiB remains malloc */
            bender_fiber_setcapacity(f[i], 32);
            if (enabled) assert(f[i]->value_stack_page);
            bender_gcunroot(bender_wrap_fiber(f[i]));
        }
        bender_collect(); bender_collect();
        BenderGcArenaStats after;
        bender_gc_arena_stats(&after);
        assert(after.stack_slots == baseline.stack_slots);
        assert(after.pool_pages == baseline.pool_pages);
        /* Slab traffic can reuse all returned stack pages after trim. */
        for (int i = 0; i < 5000; i++) bender_table(0);
        bender_collect();
    }
    bender_deinit();
    puts("stack pool full-page/grow/shrink/return/trim/cross-reuse ok");
    return 0;
}

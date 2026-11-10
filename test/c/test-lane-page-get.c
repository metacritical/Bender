/* Lane provider structural contract; run with GC_ARENA=0/1 and HEAP_VERIFY=1. */
#include <bender.h>
#include "arena.h"
#include "gc.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    assert(!bender_init());
    BenderLanePageStats before, held, after;
    bender_lane_page_stats(&before);
    unsigned char *p = bender_lane_page_get(4, BENDER_LPG_ZERO);
    unsigned char *q = bender_lane_page_get(3, 0);
    assert(p && q && !((uintptr_t) p % 4096) && !((uintptr_t) q % 4096));
    for (size_t i = 0; i < 4 * 4096; i++) assert(p[i] == 0);
    for (size_t i = 0; i < 4; i++) {
        /* Fake a valid-looking slab header: side ownership must win. */
        memset(p + i * 4096, 0, 4096);
        *(uint32_t *) (p + i * 4096) = 0x4A534C41u; /* BENDER_SLAB_MAGIC */
        assert(!bender_gc_page_info(p + i * 4096 + 256, NULL, NULL, NULL));
    }
    bender_lane_page_stats(&held);
    assert(held.pages == before.pages + 7);
    bender_lane_page_put(p, 4);
    bender_lane_page_put(q, 3);
    bender_collect();
    bender_lane_page_stats(&after);
    assert(after.pages == before.pages);
    unsigned char *r = bender_lane_page_get(4, BENDER_LPG_ZERO);
    assert(r);
    for (size_t i = 0; i < 4 * 4096; i++) assert(r[i] == 0);
    assert(!bender_gc_page_info(r + 256, NULL, NULL, NULL));
    bender_lane_page_put(r, 4);
    bender_collect();
    bender_deinit();
    puts("lane-page get/put/contiguous/zero/GC-lookup/reuse ok");
    return 0;
}

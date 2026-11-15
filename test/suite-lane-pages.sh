#!/bin/sh
# Run against an already-built normal archive. ASan: set CC to a wrapper
# adding -fsanitize=address -mllvm -asan-stack=0 and use an ASan archive.
# RIPWIRE_TEST_DEPS: src/core/arena.c src/core/gc.c src/core/gc_internal.h src/core/gc_mark.c src/core/gc_sweep.c src/core/gc_slab.c src/core/gc_stack.c src/core/gc_owner.c src/core/gc_alloc.c src/core/gc_trim.c src/core/gc_sweep_heaps.c src/core/gc_census.c src/core/gc_barrier.c src/core/gc_roots.c src/core/gc_verify.c src/core/gc_collect_scoped.c src/core/gc_collect.c src/core/gc_teardown.c src/core/gc_scratch.c src/core/fiber.c src/core/marsh.c src/include/bender.h
set -eu
out=${LANE_PAGE_TEST_OUT:-tmp/lane-page-fixtures}
mkdir -p "$out"
for fixture in lane-page-get lane-stack-pool; do
    ${CC:-cc} -O2 -g -Isrc/include -Isrc/conf -Isrc/core \
        "test/c/test-$fixture.c" build/libbender.a -lm -lpthread -ldl \
        -o "$out/$fixture"
    for arena in 0 1; do
        for mode in 0 1; do
            BENDER_LANE_PAGES=$mode BENDER_GC_ARENA=$arena \
                BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1 \
                BENDER_GC_ARENA_TRIM=always BENDER_NO_PROFILE=1 \
                "$out/$fixture"
        done
    done
done

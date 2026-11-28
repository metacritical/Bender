#!/bin/sh
# Build the runtime and test together with native executor counters enabled.
# RIPWIRE_TEST_DEPS: src/core/gc.c src/core/gc_internal.h src/core/gc_mark.c src/core/gc_sweep.c src/core/gc_slab.c src/core/gc_stack.c src/core/gc_owner.c src/core/gc_alloc.c src/core/gc_trim.c src/core/gc_sweep_heaps.c src/core/gc_census.c src/core/gc_barrier.c src/core/gc_roots.c src/core/gc_verify.c src/core/gc_collect_scoped.c src/core/gc_collect.c src/core/gc_teardown.c src/core/gc_scratch.c test/c/test-gc-proc-minor-no-candidates.c
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/proc-minor-no-candidates-XXXXXXXX")
trap 'rm -rf "$root"' EXIT HUP INT TERM
${CC:-cc} -O2 -g -DBENDER_NATIVE_EXECUTORS \
    -Isrc/include -Isrc/conf -Isrc/core -include build/c/bender.c \
    test/c/test-gc-proc-minor-no-candidates.c \
    -lm -lpthread -ldl -o "$root/test" > "$root/build.log" 2>&1 || { cat "$root/build.log"; exit 1; }
"$root/test"

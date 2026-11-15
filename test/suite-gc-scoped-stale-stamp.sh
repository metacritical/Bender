#!/bin/sh
# A scoped minor's stamps on blocks it did not sweep must not survive into a
# later collection at the same epoch (test/c/test-gc-scoped-stale-stamp.c).
# Run from the repository root after building build/libbender.a.
# RIPWIRE_TEST_DEPS: src/core/gc.c src/core/gc_internal.h src/core/gc_mark.c src/core/gc_sweep.c src/core/gc_slab.c src/core/gc_stack.c src/core/gc_owner.c src/core/gc_alloc.c src/core/gc_trim.c src/core/gc_sweep_heaps.c src/core/gc_census.c src/core/gc_barrier.c src/core/gc_roots.c src/core/gc_verify.c src/core/gc_collect_scoped.c src/core/gc_collect.c src/core/gc_teardown.c src/core/gc_scratch.c test/c/test-gc-scoped-stale-stamp.c
set -eu
root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-${TMPDIR:-/tmp}}/gc-stale-stamp-XXXXXXXX")
trap 'rm -rf "$root"' EXIT HUP INT TERM
${CC:-cc} -O1 -g -Isrc/include -Isrc/conf -Isrc/core \
    test/c/test-gc-scoped-stale-stamp.c build/libbender.a \
    -lm -lpthread -ldl -o "$root/test" > "$root/build.log" 2>&1 || { cat "$root/build.log"; exit 1; }
"$root/test"

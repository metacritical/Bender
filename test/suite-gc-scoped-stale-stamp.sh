#!/bin/sh
# A scoped minor's stamps on blocks it did not sweep must not survive into a
# later collection at the same epoch (test/c/test-gc-scoped-stale-stamp.c).
# Run from the repository root after building build/libbender.a.
# RIPWIRE_TEST_DEPS: src/core/gc.c test/c/test-gc-scoped-stale-stamp.c
set -eu
root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-${TMPDIR:-/tmp}}/gc-stale-stamp-XXXXXXXX")
trap 'rm -rf "$root"' EXIT HUP INT TERM
${CC:-cc} -O1 -g -Isrc/include -Isrc/conf -Isrc/core \
    test/c/test-gc-scoped-stale-stamp.c build/libbender.a \
    -lm -lpthread -ldl -o "$root/test" > "$root/build.log" 2>&1 || { cat "$root/build.log"; exit 1; }
"$root/test"

#!/bin/sh
# AI-authored POSIX stress; use sanitizer-enabled runtime and flags for TSAN.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-registry-concurrent-XXXXXXXX")
# shellcheck disable=SC2086
"${CC:-cc}" ${N_BUILD_CFLAGS:--O1 -g -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf} \
    -Isrc/core -UNDEBUG test/c/test-native-registry-concurrent.c build/libbender.a \
    ${N_LDFLAGS:-} ${N_CLIBS:--lm -lpthread -ldl} -o "$root/concurrent"
"$root/concurrent" boundary
"$root/concurrent"

#!/bin/sh
# AI-authored: registry overflow counter (needs a NATIVE_EXECUTORS=1 archive).
# Run from the repository root via `make NATIVE_EXECUTORS=1 test-native-registry-overflow`.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-registry-overflow-XXXXXXXX")
# Compile/link with the runtime's own flags (BUILD_CFLAGS already carries the
# native-executor define, -I paths and any sanitizer flags) so the harness links
# against a sanitizer-built archive; the plain fallbacks serve direct runs.
# shellcheck disable=SC2086
"${CC:-cc}" ${N_BUILD_CFLAGS:--O1 -g -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf} -UNDEBUG \
    test/c/test-native-registry-overflow.c build/libbender.a \
    ${N_LDFLAGS:-} ${N_CLIBS:--lm -lpthread -ldl} -o "$root/overflow" > "$root/build.log" 2>&1 || {
    cat "$root/build.log" >&2; exit 1; }
"$root/overflow" 2> "$root/stderr.log"
test "$(grep -c 'native descriptor registry full' "$root/stderr.log")" = 1
echo "native registry overflow evidence: $root"

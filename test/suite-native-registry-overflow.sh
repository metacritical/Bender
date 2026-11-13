#!/bin/sh
# AI-authored: registry overflow counter (needs a NATIVE_EXECUTORS=1 archive).
# Run from the repository root via `make NATIVE_EXECUTORS=1 test-native-registry-overflow`.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-registry-overflow-XXXXXXXX")
"${CC:-cc}" -O1 -g -DBENDER_NATIVE_EXECUTORS -Ibuild -Isrc/conf \
    test/c/test-native-registry-overflow.c build/libbender.a \
    -lm -lpthread -ldl -o "$root/overflow" > "$root/build.log" 2>&1 || {
    cat "$root/build.log" >&2; exit 1; }
"$root/overflow" 2> "$root/stderr.log"
test "$(grep -c 'native descriptor registry full' "$root/stderr.log")" = 1
echo "native registry overflow evidence: $root"

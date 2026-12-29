#!/bin/sh
# AI-authored isolated full-runtime build: never reuse non-instrumented objects.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/registry-matching-XXXXXXXX")
printf 'registry test build: %s\n' "$root"
tar -cf - Makefile src tools test lib/bender/clj | (cd "$root" && tar -xf -)
cd "$root"
flags="${REGISTRY_TEST_CFLAGS:--O1 -g} -DBENDER_NATIVE_REGISTRY_TESTING"
make -j "${REGISTRY_TEST_JOBS:-4}" NATIVE_EXECUTORS=1 CC="${CC:-cc}" HOSTCC="${CC:-cc}" CFLAGS="$flags" LDFLAGS="${REGISTRY_TEST_LDFLAGS:-}" build/libbender.a
# All runtime objects and the fixture use the same sanitizer flags when enabled.
# shellcheck disable=SC2086
"${CC:-cc}" $flags -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf -Isrc/core -UNDEBUG \
    test/c/test-native-registry-matching.c build/libbender.a ${REGISTRY_TEST_LDFLAGS:-} ${REGISTRY_TEST_CLIBS:--lm -lpthread} -o "$root/matching"
"$root/matching"
"$root/matching" wrap

# The focused hint test uses the same independently instrumented runtime.
# shellcheck disable=SC2086
"${CC:-cc}" $flags -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf -Isrc/core -UNDEBUG \
    test/c/test-native-registry-hint.c build/libbender.a ${REGISTRY_TEST_LDFLAGS:-} ${REGISTRY_TEST_CLIBS:--lm -lpthread} -o "$root/hint"
"$root/hint"

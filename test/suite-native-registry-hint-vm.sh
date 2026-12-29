#!/bin/sh
# AI-authored isolated native VM integration test; no shared build objects.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/registry-hint-vm-XXXXXXXX")
printf 'registry VM test build: %s\n' "$root"
tar -cf - Makefile src tools test lib/bender/clj | (cd "$root" && tar -xf -)
cd "$root"
flags="${REGISTRY_TEST_CFLAGS:--O1 -g} -DBENDER_NATIVE_REGISTRY_TESTING -DBENDER_NATIVE_REGISTRY_TEST"
make -j "${REGISTRY_TEST_JOBS:-4}" NATIVE_EXECUTORS=1 CC="${CC:-cc}" HOSTCC="${CC:-cc}" CFLAGS="$flags" LDFLAGS="${REGISTRY_TEST_LDFLAGS:-}" build/libbender.a
# shellcheck disable=SC2086
"${CC:-cc}" $flags -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf -Isrc/core -UNDEBUG test/c/test-native-registry-hint-vm.c build/libbender.a ${REGISTRY_TEST_LDFLAGS:-} ${REGISTRY_TEST_CLIBS:--lm -lpthread} -o "$root/hint-vm"
"$root/hint-vm"
"$root/hint-vm" duplicate
"$root/hint-vm" capacity
"$root/hint-vm" poison
# shellcheck disable=SC2086
"${CC:-cc}" $flags -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf -Isrc/core -UNDEBUG test/c/test-native-registry-hint-loop.c build/libbender.a ${REGISTRY_TEST_LDFLAGS:-} ${REGISTRY_TEST_CLIBS:--lm -lpthread} -o "$root/hint-loop"
"$root/hint-loop" frame
"$root/hint-loop" park
"$root/hint-loop" recheck
# AI-authored C1 attach points: frame installs, returns, resumes, back edges.
# shellcheck disable=SC2086
"${CC:-cc}" $flags -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf -Isrc/core -UNDEBUG test/c/test-native-attach-points.c build/libbender.a ${REGISTRY_TEST_LDFLAGS:-} ${REGISTRY_TEST_CLIBS:--lm -lpthread} -o "$root/attach-points"
for mode in call tail return recursion fiber trampoline backedge deferred; do
    "$root/attach-points" "$mode"
done

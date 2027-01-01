#!/bin/sh
# AI-authored correctness gate for the normal source/compiler pipeline.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-scalar-strip-XXXXXXXX")
src=test/fixtures/native-scalar-strip.ben
export BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1
# Count only the scalar strip's acquisitions, independent of PC0 poll visibility.
export BENDER_NATIVE_POLL_VISIBLE=0
BENDER_NATIVE_SCALAR_STRIPS=1 ./build/bender tools/callgraph.ben \
    "$src" --emit-native-lib "$root/on" > "$root/on.log" 2>&1
BENDER_NATIVE_SCALAR_STRIPS=0 ./build/bender tools/callgraph.ben \
    "$src" --emit-native-lib "$root/off" > "$root/off.log" 2>&1
grep -q 'Unboxed scalar strip' "$root/on/native.c"
grep -q 'Verified finite results' "$root/on/native.c"
test "$(grep -c 'if (nxss_exact_ &&' "$root/on/native.c")" = 1
if grep -q 'Unboxed scalar strip' "$root/off/native.c"; then
    echo 'scalar-strip opt-out unexpectedly emitted a strip' >&2
    exit 1
fi
id=$(awk '$1 == "native-executor" && $3 == "strip-sum" {print $2}' "$root/on.log")
cross_id=$(awk '$1 == "native-executor" && $3 == "strip-cross-limit" {print $2}' "$root/on.log")
seq_id=$(awk '$1 == "native-executor" && $3 == "strip-progression" {print $2}' "$root/on.log")
test -n "$id"
test -n "$cross_id"
test -n "$seq_id"
for test in native-scalar-strip native-scalar-strip-view; do
    "${CC:-cc}" -O2 -ffp-contract=off -DBENDER_NATIVE_EXECUTORS \
        -Isrc/include -Isrc/conf -Isrc/core "-DNATIVE_EXECUTOR_C=\"$root/on/native.c\"" \
        "-DSTRIP_CODE=nx_${id}_code" "-DCROSS_CODE=nx_${cross_id}_code" "-DSEQ_CODE=nx_${seq_id}_code" \
        -DBENDER_NATIVE_TELEMETRY=0 "test/$test.c" build/libbender.a \
        -lm -lpthread -ldl -o "$root/$test"
    "$root/$test" "$src"
done

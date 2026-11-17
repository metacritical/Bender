#!/bin/sh
# AI-authored standalone correctness matrix. Run from repository root after
# building bender and its amalgamation. No benchmarks or timing in this runner.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-weighted-loop-XXXXXXXX")
export BENDER_NO_PROFILE=1
bender=${BENDER_TEST_BIN:-./build/bender}
cc=${CC:-cc}
echo "weighted-loop correctness evidence: $root"
# Separate imports/processes are essential: emitter switches are read once.
BENDER_NATIVE_NUMERIC_LOOP=1 "$bender" test/native-weighted-loop-emit.ben "$root/resident.c" 200 > "$root/resident-emit.log" 2>&1
BENDER_NATIVE_NUMERIC_LOOP=0 "$bender" test/native-weighted-loop-emit.ben "$root/generic.c" 201 > "$root/generic-emit.log" 2>&1
grep -q 'BENDER_NATIVE_NUMERIC_LOOP_HOOK' "$root/resident.c"
if grep -q 'BENDER_NATIVE_NUMERIC_LOOP_HOOK' "$root/generic.c"; then
    echo 'generic control unexpectedly contains a resident region' >&2; exit 1
fi
# Exact words and shape equality are asserted again by the C harness. Keep the
# exported wrap helpers here (no nanbox-inline prelude) for runtime ABI coverage.
build_case() {
    name=$1
    shift
    "$cc" -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf "$@" \
        -c build/c/bender.c -o "$root/$name.o" > "$root/$name-build.log" 2>&1
    "$cc" -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core "$@" \
        "-DNATIVE_WEIGHTED_RESIDENT_C=\"$root/resident.c\"" \
        "-DNATIVE_WEIGHTED_GENERIC_C=\"$root/generic.c\"" \
        test/native-weighted-loop.c "$root/$name.o" -lm -lpthread -ldl \
        -o "$root/$name" >> "$root/$name-build.log" 2>&1
    "$root/$name" > "$root/$name.log" 2>&1
    cat "$root/$name.log"
}
build_case budget1 -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1
build_case budget2 -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2
build_case portable -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_COMPUTED_GOTOS
build_case nointerrupt -DBENDER_NATIVE_EXECUTORS -DBENDER_NO_INTERPRETER_INTERRUPT
build_case sanitized -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -fsanitize=address,undefined -fno-omit-frame-pointer
echo "weighted-loop correctness matrix passed: $root"

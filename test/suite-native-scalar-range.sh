#!/bin/sh
# AI-authored correctness-only matrix; parent builds bender/amalgamation first.
# No benchmark, timing run, profile collection, or production-source rewriting.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-scalar-range-XXXXXXXX")
export BENDER_NO_PROFILE=1 BENDER_NATIVE_NUMERIC_LOOP=0
bender=${BENDER_TEST_BIN:-./build/bender}
cc=${CC:-cc}
echo "scalar-range correctness evidence: $root"
"$bender" test/suite-bytecode-range.ben > "$root/proof-suite.log" 2>&1
cat "$root/proof-suite.log"
BENDER_NATIVE_SCALAR_LOOP=1 BENDER_NATIVE_SCALAR_RANGE=1 "$bender" \
    test/native-scalar-range-emit.ben "$root/range.c" 300 > "$root/range-emit.log" 2>&1
BENDER_NATIVE_SCALAR_LOOP=1 BENDER_NATIVE_SCALAR_RANGE=0 "$bender" \
    test/native-scalar-range-emit.ben "$root/checked.c" 320 > "$root/checked-emit.log" 2>&1
BENDER_NATIVE_SCALAR_LOOP=0 BENDER_NATIVE_SCALAR_RANGE=0 "$bender" \
    test/native-scalar-range-emit.ben "$root/generic.c" 310 > "$root/generic-emit.log" 2>&1
grep -q 'BENDER_NATIVE_SCALAR_RANGE_HOOK' "$root/range.c"
grep -q 'BENDER_NATIVE_SCALAR_LOOP_HOOK' "$root/checked.c"
if grep -q 'BENDER_NATIVE_SCALAR_RANGE_HOOK' "$root/checked.c" || \
   grep -q 'BENDER_NATIVE_SCALAR_LOOP_HOOK' "$root/generic.c"; then
    echo 'switch-off descriptor unexpectedly contains a disabled tier' >&2; exit 1
fi
for tier in on off; do
    flag=1; [ "$tier" = on ] || flag=0
    BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_SCALAR_LOOP=1 BENDER_NATIVE_SCALAR_RANGE=$flag \
        "$bender" tools/callgraph.ben test/fixtures/native-scalar-loop.ben \
        --emit-native-lib "$root/pipeline-$tier" > "$root/pipeline-$tier-emit.log" 2>&1
    for name in branch-weighted branch-extra branch-copy branch-root; do
        grep -q "$name" "$root/pipeline-$tier/native-executors.txt"
    done
    grep -q 'BENDER_NATIVE_SCALAR_LOOP_HOOK' "$root/pipeline-$tier/native.c"
done
grep -q 'BENDER_NATIVE_SCALAR_RANGE_HOOK' "$root/pipeline-on/native.c"
if grep -q 'BENDER_NATIVE_SCALAR_RANGE_HOOK' "$root/pipeline-off/native.c"; then
    echo 'range-off normal pipeline unexpectedly contains proof tier' >&2; exit 1
fi
build_case() {
    name=$1
    range_file=$2
    pipeline=$3
    shift 3
    "$cc" -O1 -g -ffp-contract=off -frounding-math -Isrc/include -Isrc/conf "$@" \
        -c build/c/bender.c -o "$root/$name.o" > "$root/$name-build.log" 2>&1
    "$cc" -O1 -g -ffp-contract=off -frounding-math -Isrc/include -Isrc/conf -Isrc/core "$@" \
        "-DNATIVE_SCALAR_RESIDENT_C=\"$range_file\"" \
        "-DNATIVE_SCALAR_CHECKED_C=\"$root/checked.c\"" \
        "-DNATIVE_SCALAR_GENERIC_C=\"$root/generic.c\"" \
        "-DNATIVE_SCALAR_PIPELINE_C=\"$pipeline/native.c\"" \
        test/native-scalar-range.c "$root/$name.o" -lm -lpthread -ldl \
        -o "$root/$name" >> "$root/$name-build.log" 2>&1
    "$root/$name" test/fixtures/native-scalar-loop.ben > "$root/$name.log" 2>&1
    cat "$root/$name.log"
}
range=$root/range.c
pipeline=$root/pipeline-on
build_case budget1 "$range" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1
build_case budget2 "$range" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2
build_case portable "$range" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_COMPUTED_GOTOS
build_case nonnanbox "$range" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_NANBOX
build_case nointerrupt "$range" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_NO_INTERPRETER_INTERRUPT
build_case c-kill "$range" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NATIVE_SCALAR_RANGE=0
build_case sanitized "$range" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -fsanitize=address,undefined -fno-omit-frame-pointer
# Resident nx300 IDs must remain distinct from current nx320 IDs even when the
# producer range flag is off, so regenerate checked code at the resident base.
BENDER_NATIVE_SCALAR_LOOP=1 BENDER_NATIVE_SCALAR_RANGE=0 "$bender" \
    test/native-scalar-range-emit.ben "$root/range-env-off.c" 300 > "$root/range-env-off-emit.log" 2>&1
build_case env-off "$root/range-env-off.c" "$root/pipeline-off" \
    -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DTEST_RANGE_EMITTED=0
echo "scalar-range correctness matrix passed: $root"

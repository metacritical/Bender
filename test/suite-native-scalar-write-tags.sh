#!/bin/sh
# AI-authored correctness-only matrix. Parent builds bender/amalgamation first.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-scalar-write-tags-XXXXXXXX")
export BENDER_NO_PROFILE=1 BENDER_NATIVE_NUMERIC_LOOP=0 BENDER_NATIVE_SCALAR_RANGE=0
bender=${BENDER_TEST_BIN:-./build/bender}
cc=${CC:-cc}
echo "scalar-write-tags correctness evidence: $root"
"$bender" test/suite-bytecode-write-tags.ben > "$root/proof-suite.log" 2>&1
cat "$root/proof-suite.log"
BENDER_NATIVE_SCALAR_LOOP=1 BENDER_NATIVE_SCALAR_WRITE_TAGS=1 "$bender" \
    test/native-scalar-write-tags-emit.ben "$root/tagged.c" 300 > "$root/tagged-emit.log" 2>&1
BENDER_NATIVE_SCALAR_LOOP=1 BENDER_NATIVE_SCALAR_WRITE_TAGS=0 "$bender" \
    test/native-scalar-write-tags-emit.ben "$root/checked.c" 320 > "$root/checked-emit.log" 2>&1
BENDER_NATIVE_SCALAR_LOOP=0 BENDER_NATIVE_SCALAR_WRITE_TAGS=0 "$bender" \
    test/native-scalar-write-tags-emit.ben "$root/generic.c" 310 > "$root/generic-emit.log" 2>&1
grep -q 'BENDER_NATIVE_SCALAR_WRITE_TAGS_HOOK' "$root/tagged.c"
grep -q 'BENDER_NATIVE_SCALAR_LOOP_HOOK' "$root/checked.c"
if grep -q 'BENDER_NATIVE_SCALAR_WRITE_TAGS_HOOK' "$root/checked.c" || \
   grep -q 'BENDER_NATIVE_SCALAR_LOOP_HOOK' "$root/generic.c"; then
    echo 'switch-off descriptor unexpectedly contains disabled tier' >&2; exit 1
fi
for tier in on off combo; do
    tags=1; range=0
    [ "$tier" != off ] || tags=0
    [ "$tier" != combo ] || range=1
    BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_SCALAR_LOOP=1 \
        BENDER_NATIVE_SCALAR_WRITE_TAGS=$tags BENDER_NATIVE_SCALAR_RANGE=$range \
        "$bender" tools/callgraph.ben test/fixtures/native-scalar-loop.ben \
        --emit-native-lib "$root/pipeline-$tier" > "$root/pipeline-$tier-emit.log" 2>&1
    for name in branch-weighted branch-extra branch-copy branch-root; do
        grep -q "$name" "$root/pipeline-$tier/native-executors.txt"
    done
    grep -q 'BENDER_NATIVE_SCALAR_LOOP_HOOK' "$root/pipeline-$tier/native.c"
done
grep -q 'BENDER_NATIVE_SCALAR_WRITE_TAGS_HOOK' "$root/pipeline-on/native.c"
grep -q 'BENDER_NATIVE_SCALAR_WRITE_TAGS_HOOK' "$root/pipeline-combo/native.c"
grep -q 'BENDER_NATIVE_SCALAR_RANGE_HOOK' "$root/pipeline-combo/native.c"
if grep -q 'BENDER_NATIVE_SCALAR_WRITE_TAGS_HOOK' "$root/pipeline-off/native.c"; then
    echo 'write-tags-off pipeline unexpectedly contains selected tier' >&2; exit 1
fi
build_case() {
    name=$1; tagged=$2; pipeline=$3; shift 3
    "$cc" -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf "$@" \
        -c build/c/bender.c -o "$root/$name.o" > "$root/$name-build.log" 2>&1
    "$cc" -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core "$@" \
        "-DNATIVE_SCALAR_RESIDENT_C=\"$tagged\"" \
        "-DNATIVE_SCALAR_CHECKED_C=\"$root/checked.c\"" \
        "-DNATIVE_SCALAR_GENERIC_C=\"$root/generic.c\"" \
        "-DNATIVE_SCALAR_PIPELINE_C=\"$pipeline/native.c\"" \
        test/native-scalar-write-tags.c "$root/$name.o" -lm -lpthread -ldl \
        -o "$root/$name" >> "$root/$name-build.log" 2>&1
    "$root/$name" test/fixtures/native-scalar-loop.ben > "$root/$name.log" 2>&1
    cat "$root/$name.log"
}
tagged=$root/tagged.c
pipeline=$root/pipeline-on
build_case budget1 "$tagged" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1
build_case budget2 "$tagged" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2
build_case portable "$tagged" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_COMPUTED_GOTOS
build_case nonnanbox "$tagged" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_NANBOX
build_case nointerrupt "$tagged" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_NO_INTERPRETER_INTERRUPT
build_case c-kill "$tagged" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NATIVE_SCALAR_WRITE_TAGS=0
build_case sanitized "$tagged" "$pipeline" -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -fsanitize=address,undefined -fno-omit-frame-pointer
# Same descriptor IDs are regenerated so source identity and all state oracles
# run unchanged when the producer's write-tag flag is disabled.
BENDER_NATIVE_SCALAR_LOOP=1 BENDER_NATIVE_SCALAR_WRITE_TAGS=0 "$bender" \
    test/native-scalar-write-tags-emit.ben "$root/tagged-env-off.c" 300 > "$root/env-off-emit.log" 2>&1
build_case env-off "$root/tagged-env-off.c" "$root/pipeline-off" \
    -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DTEST_TAGS_EMITTED=0
BENDER_NATIVE_SCALAR_LOOP=1 BENDER_NATIVE_SCALAR_WRITE_TAGS=1 BENDER_NATIVE_SCALAR_RANGE=1 "$bender" \
    test/native-scalar-write-tags-emit.ben "$root/combo.c" 300 > "$root/combo-emit.log" 2>&1
build_case combined "$root/combo.c" "$root/pipeline-combo" \
    -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DTEST_RANGE_EMITTED=1
echo "scalar-write-tags correctness matrix passed: $root"

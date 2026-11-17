#!/bin/sh
# AI-authored correctness-only matrix. Parent must build bender/amalgamation
# first. No benchmark, timing, profile collection, or source/runtime rewrites.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-scalar-loop-XXXXXXXX")
export BENDER_NO_PROFILE=1 BENDER_NATIVE_NUMERIC_LOOP=0
bender=${BENDER_TEST_BIN:-./build/bender}
cc=${CC:-cc}
echo "scalar-loop correctness evidence: $root"
"$bender" test/suite-native-scalar-loop.ben > "$root/source-suite.log" 2>&1
cat "$root/source-suite.log"
BENDER_NATIVE_SCALAR_LOOP=1 "$bender" test/native-scalar-loop-emit.ben "$root/resident.c" 300 > "$root/resident-emit.log" 2>&1
BENDER_NATIVE_SCALAR_LOOP=0 "$bender" test/native-scalar-loop-emit.ben "$root/generic.c" 310 > "$root/generic-emit.log" 2>&1
grep -q 'BENDER_NATIVE_SCALAR_LOOP_HOOK' "$root/resident.c"
if grep -q 'BENDER_NATIVE_SCALAR_LOOP_HOOK' "$root/generic.c"; then
    echo 'switch-off descriptor unexpectedly contains resident code' >&2; exit 1
fi
# The actual source file travels through ordinary callgraph discovery/emission.
# The C harness invokes its NORMAL native_init and ordinary source caller, then
# attributes successful raw hooks to each exact source FuncDef, not nx entries.
BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_SCALAR_LOOP=1 "$bender" tools/callgraph.ben \
    test/fixtures/native-scalar-loop.ben --emit-native-lib "$root/pipeline" > "$root/pipeline-emit.log" 2>&1
for name in branch-weighted branch-extra branch-copy branch-root; do
    grep -q "$name" "$root/pipeline/native-executors.txt"
done
grep -q 'BENDER_NATIVE_SCALAR_LOOP_HOOK' "$root/pipeline/native.c"
BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_SCALAR_LOOP=0 "$bender" tools/callgraph.ben \
    test/fixtures/native-scalar-loop.ben --emit-native-lib "$root/pipeline-off" > "$root/pipeline-off-emit.log" 2>&1
if grep -q 'BENDER_NATIVE_SCALAR_LOOP_HOOK' "$root/pipeline-off/native.c"; then
    echo 'switch-off normal pipeline unexpectedly contains resident code' >&2; exit 1
fi
build_case() {
    name=$1
    shift
    "$cc" -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf "$@" \
        -c build/c/bender.c -o "$root/$name.o" > "$root/$name-build.log" 2>&1
    "$cc" -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core "$@" \
        "-DNATIVE_SCALAR_RESIDENT_C=\"$root/resident.c\"" \
        "-DNATIVE_SCALAR_GENERIC_C=\"$root/generic.c\"" \
        "-DNATIVE_SCALAR_PIPELINE_C=\"$root/pipeline/native.c\"" \
        test/native-scalar-loop.c "$root/$name.o" -lm -lpthread -ldl \
        -o "$root/$name" >> "$root/$name-build.log" 2>&1
    "$root/$name" test/fixtures/native-scalar-loop.ben > "$root/$name.log" 2>&1
    cat "$root/$name.log"
}
build_case budget1 -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1
build_case budget2 -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2
build_case portable -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_COMPUTED_GOTOS
build_case nonnanbox -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_NANBOX
build_case nointerrupt -DBENDER_NATIVE_EXECUTORS -DBENDER_NO_INTERPRETER_INTERRUPT
build_case c-kill -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NATIVE_SCALAR_LOOP=0
build_case sanitized -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -fsanitize=address,undefined -fno-omit-frame-pointer
echo "scalar-loop correctness matrix passed: $root"

#!/bin/sh
# AI-authored correctness matrix, no timing. Build Bender/amalgamation first.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set private scratch root}"
: "${XDG_CACHE_HOME:?set private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-tuple-dot-XXXXXXXX")
bender=${BENDER_TEST_BIN:-./build/bender}
cc=${CC:-cc}
export BENDER_NO_PROFILE=1 BENDER_NATIVE_NUMERIC_LOOP=0 BENDER_NATIVE_SCALAR_LOOP=0
export BENDER_NATIVE_PRIVATE_CALLS=0 BENDER_NATIVE_SCALAR_RANGE=0 BENDER_NATIVE_SCALAR_WRITE_TAGS=0
"$bender" test/suite-native-tuple-dot.ben >"$root/source.log" 2>&1
BENDER_NATIVE_TUPLE_DOT=0 "$bender" test/native-tuple-dot-emit.ben "$root/generic.c" 930 >"$root/generic.log" 2>&1
BENDER_NATIVE_TUPLE_DOT=1 "$bender" test/native-tuple-dot-emit.ben "$root/resident.c" 920 >"$root/resident.log" 2>&1
(unset BENDER_NATIVE_TUPLE_DOT; "$bender" test/native-tuple-dot-emit.ben "$root/default.c" 920) >"$root/default.log" 2>&1
cmp "$root/resident.c" "$root/default.c"
BENDER_NATIVE_TUPLE_DOT=0 "$bender" test/native-tuple-dot-emit.ben "$root/off-cmp.c" 920 >"$root/off-cmp.log" 2>&1
for i in 0 1; do
    BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_TUPLE_DOT=$i "$bender" tools/callgraph.ben \
        test/fixtures/native-tuple-dot.ben --emit-native-lib "$root/pipeline-$i" >"$root/pipeline-$i.log" 2>&1
done
grep -q '^1 residency-tuple-dot$' "$root/pipeline-1/native-executors.txt"
if grep -q BENDER_NATIVE_TUPLE_DOT_HOOK "$root/generic.c"; then echo "$root/generic.c: unexpected match" >&2; exit 1; fi
grep -q BENDER_NATIVE_TUPLE_DOT_HOOK "$root/pipeline-1/native.c"
"$cc" -E -P -x c -DBENDER_NATIVE_TUPLE_DOT=0 "$root/resident.c" >"$root/kill.i"
"$cc" -E -P -x c -DBENDER_NATIVE_TUPLE_DOT=0 "$root/off-cmp.c" >"$root/off.i"
cmp "$root/kill.i" "$root/off.i"
cp test/native-tuple-dot.c "$root/harness.c"
cp build/c/bender.c "$root/runtime.c"
shasum -a 256 "$root/harness.c" "$root/runtime.c" "$root/resident.c" "$root/generic.c" "$root/pipeline-1/native.c" >"$root/inputs.sha256"
build() {
    name=$1; shift
    "$cc" -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf "$@" \
        -c "$root/runtime.c" -o "$root/$name.o" >"$root/$name-build.log" 2>&1
    "$cc" -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_RETIRE_CENSUS=1 -Isrc/include -Isrc/conf -Isrc/core "$@" \
        "-DRESIDENT_C=\"$root/resident.c\"" "-DGENERIC_C=\"$root/generic.c\"" \
        "-DPIPELINE_C=\"$root/pipeline-1/native.c\"" "$root/harness.c" "$root/$name.o" \
        -lm -lpthread -ldl -o "$root/$name" >>"$root/$name-build.log" 2>&1
    "$root/$name" test/fixtures/native-tuple-dot.ben >"$root/$name.log" 2>&1
    cat "$root/$name.log"
}
build budget1 -DBENDER_QUANTUM_BUDGET=1
build budget2 -DBENDER_QUANTUM_BUDGET=2
build portable -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_COMPUTED_GOTOS
build nonnanbox -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_NANBOX
build nointerrupt -DBENDER_NO_INTERPRETER_INTERRUPT
build kill -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NATIVE_TUPLE_DOT=0
build sanitized -DBENDER_QUANTUM_BUDGET=2 -fsanitize=address,undefined -fno-omit-frame-pointer
echo "native tuple dot correctness passed: $root"

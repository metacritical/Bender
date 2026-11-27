#!/bin/sh
# AI-authored correctness only. Build the runtime/amalgamation first.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set private scratch root}"
: "${XDG_CACHE_HOME:?set private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-scalar-tail-XXXXXXXX")
bender=${BENDER_TEST_BIN:-./build/bender}
cc=${CC:-/usr/bin/clang}
export BENDER_NO_PROFILE=1 BENDER_NATIVE_NUMERIC_LOOP=0 BENDER_NATIVE_SCALAR_LOOP=1
export BENDER_NATIVE_SCALAR_RANGE=0 BENDER_NATIVE_SCALAR_WRITE_TAGS=0 BENDER_NATIVE_PRIVATE_CALLS=0
for mode in 0 1; do
    BENDER_NATIVE_SCALAR_LOOP_TAIL=$mode "$bender" test/suite-native-scalar-tail.ben >"$root/source-$mode.log" 2>&1
    BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_SCALAR_LOOP_TAIL=$mode "$bender" tools/callgraph.ben \
        test/fixtures/native-scalar-tail.ben --emit-native-lib "$root/pipeline-$mode" >"$root/pipeline-$mode.log" 2>&1
done
BENDER_NATIVE_SCALAR_LOOP_TAIL=0 "$bender" test/native-scalar-tail-emit.ben "$root/loop.c" 810 >"$root/loop.log" 2>&1
BENDER_NATIVE_SCALAR_LOOP_TAIL=1 "$bender" test/native-scalar-tail-emit.ben "$root/tail.c" 800 >"$root/tail.log" 2>&1
BENDER_NATIVE_SCALAR_LOOP_TAIL=0 "$bender" test/native-scalar-tail-emit.ben "$root/off-cmp.c" 800 >"$root/off-cmp.log" 2>&1
if grep -q BENDER_NATIVE_SCALAR_TAIL_HOOK "$root/loop.c"; then echo "$root/loop.c: unexpected match" >&2; exit 1; fi
grep -q BENDER_NATIVE_SCALAR_TAIL_HOOK "$root/tail.c"
for name in residency-tail-linear residency-tail-branch; do
    grep -q "$name" "$root/pipeline-1/native-executors.txt"
done
# The C kill switch must give byte-identical active tokens to legacy emission.
"$cc" -E -P -x c -DBENDER_NATIVE_SCALAR_LOOP_TAIL=0 "$root/tail.c" >"$root/killed.i"
"$cc" -E -P -x c -DBENDER_NATIVE_SCALAR_LOOP_TAIL=0 "$root/off-cmp.c" >"$root/off.i"
cmp "$root/off.i" "$root/killed.i"
cp test/native-scalar-tail.c "$root/harness.c"
cp build/c/bender.c "$root/runtime.c"
shasum -a 256 "$root/harness.c" "$root/runtime.c" "$root/tail.c" "$root/loop.c" "$root/pipeline-1/native.c" > "$root/inputs.sha256"
build_case() {
    name=$1
    shift
    "$cc" -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf "$@" \
        -c "$root/runtime.c" -o "$root/$name.o" >"$root/$name-build.log" 2>&1
    "$cc" -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf -Isrc/core "$@" \
        "-DTAIL_C=\"$root/tail.c\"" "-DLOOP_C=\"$root/loop.c\"" \
        "-DPIPELINE_C=\"$root/pipeline-1/native.c\"" "$root/harness.c" "$root/$name.o" \
        -lm -lpthread -ldl -o "$root/$name" >>"$root/$name-build.log" 2>&1
    "$root/$name" test/fixtures/native-scalar-tail.ben >"$root/$name.log" 2>&1
    cat "$root/$name.log"
}
build_case budget1 -DBENDER_QUANTUM_BUDGET=1
build_case budget2 -DBENDER_QUANTUM_BUDGET=2
build_case portable -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_COMPUTED_GOTOS
build_case nonnanbox -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_NANBOX
build_case nointerrupt -DBENDER_NO_INTERPRETER_INTERRUPT
build_case kill -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NATIVE_SCALAR_LOOP_TAIL=0
build_case sanitized -DBENDER_QUANTUM_BUDGET=2 -fsanitize=address,undefined -fno-omit-frame-pointer
echo "scalar-tail correctness matrix passed: $root"

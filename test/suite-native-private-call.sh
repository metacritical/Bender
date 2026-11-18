#!/bin/sh
# AI-authored correctness-only private-call matrix; parent builds runtime first.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-private-call-XXXXXXXX")
bender=${BENDER_TEST_BIN:-./build/bender}
cc=${CC:-cc}
export BENDER_NO_PROFILE=1 BENDER_NATIVE_NUMERIC_LOOP=0 BENDER_NATIVE_SCALAR_LOOP=0
export BENDER_NATIVE_SCALAR_RANGE=0 BENDER_NATIVE_SCALAR_WRITE_TAGS=0 BENDER_NATIVE_PRIVATE_CALLS=1
"$bender" test/native-private-call-emit.ben "$root/explicit.c" "$root/source.ben" "$root/hook.h" \
    > "$root/emit.log" 2>&1
BENDER_NATIVE_EXECUTORS=1 "$bender" tools/callgraph.ben "$root/source.ben" \
    --emit-native-lib "$root/pipeline" > "$root/pipeline-emit.log" 2>&1
for name in private-add private-sub private-mul private-caller; do
    grep -q "$name" "$root/pipeline/native-executors.txt"
done
# Freeze one harness/amalgamation snapshot for every configuration in this run.
cp test/native-private-call.c "$root/harness.c"
cp test/native-private-call-adversaries.c "$root/native-private-call-adversaries.c"
cp test/native-private-call-boundaries.c "$root/native-private-call-boundaries.c"
cp build/c/bender.c "$root/runtime.c"
cp src/include/bender-native-private.h "$root/bender-native-private.h"
shasum -a 256 "$root/harness.c" "$root/runtime.c" "$root/bender-native-private.h" "$root/native-private-call-adversaries.c" "$root/native-private-call-boundaries.c" \
    "$root/hook.h" "$root/source.ben" "$root/explicit.c" "$root/pipeline/native.c" \
    src/core/native_private.c tools/native-private-call.ben tools/bytecode-private-call-verify.ben \
    test/native-private-call-emit.ben test/suite-native-private-call.sh > "$root/source-inputs.sha256"
build_case() {
    name=$1; shift
    "$cc" -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS \
        -I"$root" -Isrc/include -Isrc/conf -include "$root/hook.h" "$@" -c "$root/runtime.c" -o "$root/$name.o" > "$root/$name-build.log" 2>&1
    "$cc" -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS \
        -I"$root" -Isrc/include -Isrc/conf -Isrc/core -include "$root/hook.h" "$@" \
        "-DNATIVE_PRIVATE_EXPLICIT_C=\"$root/explicit.c\"" \
        "-DNATIVE_PRIVATE_PIPELINE_C=\"$root/pipeline/native.c\"" \
        "$root/harness.c" "$root/$name.o" -lm -lpthread -ldl \
        -o "$root/$name" >> "$root/$name-build.log" 2>&1
    "$root/$name" "$root/source.ben" > "$root/$name.log" 2>&1
    cat "$root/$name.log"
}
build_case default
build_case chain1 -DBENDER_NATIVE_CHAIN_BUDGET=1 -DTEST_CHAIN_ONE
build_case portable -DBENDER_NO_COMPUTED_GOTOS
build_case nonnanbox -DBENDER_NO_NANBOX
build_case nointerrupt -DBENDER_NO_INTERPRETER_INTERRUPT
build_case c-kill -DBENDER_NATIVE_PRIVATE_CALLS=0
build_case sanitized -fsanitize=address,undefined -fno-omit-frame-pointer
echo "native-private-call correctness matrix passed: $root"

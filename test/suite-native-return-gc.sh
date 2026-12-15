#!/bin/sh
# AI-authored correctness-only return/GC regression; no timing or profiling.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-return-gc-XXXXXXXX")
bender=${BENDER_TEST_BIN:-./build/bender}
cc=${CC:-cc}
export BENDER_NO_PROFILE=1 BENDER_NATIVE_NUMERIC_LOOP=0 BENDER_NATIVE_SCALAR_LOOP=0
export BENDER_NATIVE_SCALAR_RANGE=0 BENDER_NATIVE_SCALAR_WRITE_TAGS=0
unset BENDER_NATIVE_NO_DIRECT_EDGE
"$bender" test/native-return-gc-emit.ben "$root/explicit.c" "$root/source.ben" \
    "$root/hook.h" > "$root/emit.log" 2>&1
BENDER_NATIVE_EXECUTORS=1 "$bender" tools/callgraph.ben "$root/source.ben" \
    --emit-native-lib "$root/pipeline" > "$root/pipeline-emit.log" 2>&1
for name in return-gc-add return-gc-nil return-gc-value return-gc-wrapper return-gc-chain; do
    grep -q "$name" "$root/pipeline/native-executors.txt"
done
build_case() {
    name=$1; shift
    "$cc" -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS \
        -Isrc/include -Isrc/conf -include "$root/hook.h" "$@" \
        -c build/c/bender.c -o "$root/$name.o" > "$root/$name-build.log" 2>&1
    "$cc" -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS \
        -Isrc/include -Isrc/conf -iquote src/core -include "$root/hook.h" "$@" \
        "-DNATIVE_RETURN_EXPLICIT_C=\"$root/explicit.c\"" \
        "-DNATIVE_RETURN_PIPELINE_C=\"$root/pipeline/native.c\"" \
        test/native-return-gc.c "$root/$name.o" -lm -lpthread -ldl \
        -o "$root/$name" >> "$root/$name-build.log" 2>&1
    "$root/$name" "$root/source.ben" > "$root/$name.log" 2>&1
    cat "$root/$name.log"
    BENDER_NATIVE_NO_DIRECT_EDGE=1 "$root/$name" "$root/source.ben" > "$root/$name-trampoline.log" 2>&1
    cat "$root/$name-trampoline.log"
}
build_case default
build_case budget1 -DBENDER_NATIVE_CHAIN_BUDGET=1
build_case portable -DBENDER_NO_COMPUTED_GOTOS
build_case nonnanbox -DBENDER_NO_NANBOX
build_case nointerrupt -DBENDER_NO_INTERPRETER_INTERRUPT
build_case sanitized -fsanitize=address,undefined -fno-omit-frame-pointer
echo "native-return-GC correctness matrix passed: $root"

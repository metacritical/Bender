#!/bin/sh
# AI-authored bounded PC0 source/differential correctness gate. No timing.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a unique test root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-pc0-XXXXXXXX")
export BENDER_NO_PROFILE=1 BENDER_NATIVE_NUMERIC_LOOP=0 BENDER_NATIVE_SCALAR_LOOP=0
bender=${BENDER_TEST_BIN:-./build/bender}
echo "PC0 evidence: $root"
BENDER_NATIVE_PC0_ENTRY=0 "$bender" test/native-pc0-emit.ben "$root/generic.c" 800
BENDER_NATIVE_PC0_ENTRY=1 "$bender" test/native-pc0-emit.ben "$root/split.c" 810
build_case() {
  name=$1; shift
  ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf "$@" \
    -c build/c/bender.c -o "$root/$name.o" >"$root/$name-build.log" 2>&1
  ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf "$@" \
    "-DPC0_GENERIC_C=\"$root/generic.c\"" "-DPC0_SPLIT_C=\"$root/split.c\"" \
    test/native-pc0-entry.c "$root/$name.o" -lm -lpthread -ldl \
    -o "$root/$name" >>"$root/$name-build.log" 2>&1
  "$root/$name" >"$root/$name.log" 2>&1
  cat "$root/$name.log"
}
build_case native -DBENDER_NATIVE_EXECUTORS
build_case nonnanbox -DBENDER_NATIVE_EXECUTORS -DBENDER_NO_NANBOX
build_case nointerrupt -DBENDER_NATIVE_EXECUTORS -DBENDER_NO_INTERPRETER_INTERRUPT
build_case sanitized -DBENDER_NATIVE_EXECUTORS -fsanitize=address,undefined -fno-omit-frame-pointer
echo "PC0 differential matrix passed: $root"

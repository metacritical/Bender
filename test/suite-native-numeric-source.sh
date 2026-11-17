#!/bin/sh
# AI-authored source-to-native correctness gates, not a benchmark. The caller
# builds the CLI/archive/amalgamation first and serializes this build matrix.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-numeric-source-XXXXXXXX")
export BENDER_NO_PROFILE=1
# Prefer these checkout tools even when BENDER_TEST_BIN is outside build/.
BENDER_TOOLS=${BENDER_TOOLS:-"$PWD/tools"}
export BENDER_TOOLS
bender=${BENDER_TEST_BIN:-./build/bender}
cc=${CC:-cc}
fixture=test/fixtures/native-numeric-source.ben
echo "source numeric correctness evidence: $root"
BENDER_NATIVE_NUMERIC_LOOP=1 "$bender" test/suite-native-numeric-source.ben > "$root/eligibility.log" 2>&1
cat "$root/eligibility.log"
BENDER_NATIVE_NUMERIC_LOOP=1 "$bender" test/native-numeric-source-emit.ben "$root/resident.c" 9000 > "$root/resident-emit.log" 2>&1
BENDER_NATIVE_NUMERIC_LOOP=0 "$bender" test/native-numeric-source-emit.ben "$root/generic.c" 9001 > "$root/generic-emit.log" 2>&1
(unset BENDER_NATIVE_NUMERIC_LOOP; "$bender" test/native-numeric-source-emit.ben "$root/unset.c" 9001) > "$root/unset-emit.log" 2>&1
cmp "$root/generic.c" "$root/unset.c"
cmp "$root/resident.c.identity.jdn" "$root/generic.c.identity.jdn"
cmp "$root/generic.c.identity.jdn" "$root/unset.c.identity.jdn"
grep -q 'BENDER_NATIVE_NUMERIC_LOOP_HOOK' "$root/resident.c"
if grep -q 'BENDER_NATIVE_NUMERIC_LOOP_HOOK' "$root/generic.c"; then
    echo 'gated-off source emission unexpectedly contains resident code' >&2; exit 1
fi
# The real callgraph drops uncalled defs. Retain the exact source function with
# an ordinary call, rather than hints, descriptor edits or an assembler copy.
cat "$fixture" > "$root/entry.ben"
printf '\n(print (source-weighted 10 0.25))\n' >> "$root/entry.ben"
BENDER_NATIVE_NUMERIC_LOOP=1 BENDER_NATIVE_EXECUTORS=1 "$bender" tools/callgraph.ben \
    "$root/entry.ben" --emit-native-lib "$root/generated" > "$root/pipeline-emit.log" 2>&1
grep -q 'source-weighted' "$root/generated/native-executors.txt"
grep -q 'BENDER_NATIVE_NUMERIC_LOOP_HOOK' "$root/generated/native.c"
# A wrapper substitution would evade the exact source-frame resident witness.
if grep -q 'source-weighted' "$root/generated/native-names.txt"; then
    echo 'source weighted loop unexpectedly replaced by a Tier-A wrapper' >&2; exit 1
fi
build_case() {
    name=$1
    shift
    "$cc" -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf "$@" \
        -c build/c/bender.c -o "$root/$name.o" > "$root/$name-build.log" 2>&1
    "$cc" -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core "$@" \
        "-DNATIVE_NUMERIC_SOURCE_RESIDENT_C=\"$root/resident.c\"" \
        "-DNATIVE_NUMERIC_SOURCE_GENERIC_C=\"$root/generic.c\"" \
        "-DNATIVE_NUMERIC_SOURCE_PIPELINE_C=\"$root/generated/native.c\"" \
        test/native-numeric-source.c "$root/$name.o" -lm -lpthread -ldl \
        -o "$root/$name" >> "$root/$name-build.log" 2>&1
    "$root/$name" "$fixture" > "$root/$name.log" 2>&1
    cat "$root/$name.log"
}
build_case budget1 -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1
build_case budget2 -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2
build_case portable -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_COMPUTED_GOTOS
build_case nointerrupt -DBENDER_NATIVE_EXECUTORS -DBENDER_NO_INTERPRETER_INTERRUPT
build_case compileoff -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_NUMERIC_LOOP=0
build_case sanitized -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -fsanitize=address,undefined -fno-omit-frame-pointer
# Exercise the actual deployment driver too: no auto-PGO, real source call,
# generated region present. Targeted EXECUTION is independently established by
# the normal native_init/lazy-attachment hook in the C matrix, not entry counts.
BENDER_NATIVE_NUMERIC_LOOP=1 BENDER_NATIVE_EXECUTORS=1 "$bender" --aot \
    "$root/entry.ben" --native --no-auto-pgo -o "$root/image" > "$root/image-build.log" 2>&1
grep -q 'source-weighted' "$root/image-native/native-executors.txt"
grep -q 'BENDER_NATIVE_NUMERIC_LOOP_HOOK' "$root/image-native/native.c"
"$bender" "$root/entry.ben" > "$root/interpreted.out" 2> "$root/interpreted.err"
"$root/image" > "$root/image.out" 2> "$root/image.err"
cmp "$root/interpreted.out" "$root/image.out"
grep -q '^11.25$' "$root/image.out"
echo "source numeric correctness matrix and ordinary AOT image passed: $root"

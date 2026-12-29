#!/bin/sh
# AI-authored. Run from the repository root with a native-executor runtime:
# BENDER_RUNTIME_BUILD=/path/to/build BENDER_AOT_TEST_ROOT=/path/to/scratch \
#   sh test/suite-native-index-tail.sh
set -eu

: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
scratch=$(cd "$BENDER_AOT_TEST_ROOT" && pwd)
root=$(mktemp -d "$scratch/native-index-tail.XXXXXXXX")
trap 'rm -rf "$root"' EXIT
runtime=${BENDER_RUNTIME_BUILD:-build}
bender=$runtime/bender
fixture=test/fixtures/native-index-tail.ben
export BENDER_JIT=off BENDER_NATIVE_EXECUTORS=1 BENDER_QUANTUM_REFILL=0
export BENDER_NO_PROFILE=1

(
    unset BENDER_NO_PROFILE
    BENDER_PROFILE=1 BENDER_PROFILE_OUT="$root/profile.jdn" \
        "$bender" --no-jit "$fixture" </dev/null
)
test -s "$root/profile.jdn"

set --
if test "$(uname -s)" = Darwin; then
    set -- -framework Metal -framework Foundation -framework MetalPerformanceShaders -framework MetalPerformanceShadersGraph
fi

for emit in 1 0; do
    image=$root/$emit
    BENDER_NATIVE_INDEX_TAIL=$emit "$bender" --no-jit tools/callgraph.ben "$fixture" \
        --profile "$root/profile.jdn" --emit-native-lib "$image" </dev/null >"$root/emitter.log" 2>&1 ||
        { cat "$root/emitter.log" >&2; exit 1; }
done
grep -q 'nx_index_tail_read(s\[' "$root/1/native.c"
if grep -q 'nx_index_tail_read' "$root/0/native.c"; then
    echo "disabled emitter still generated an indexed tail site" >&2
    exit 1
fi

for lane in enabled emit-off compile-off; do
    case "$lane" in
        enabled)     emit=1 enabled=1 ;;
        emit-off)    emit=0 enabled=0 ;;
        compile-off) emit=1 enabled=0 ;;
    esac
    image=$root/$emit
    id=$(awk '$2 == "index-tail-step" { print $1 }' "$image/native-executors.txt")
    test -n "$id"
    "${CC:-cc}" -std=c99 -O2 -ffp-contract=off -DBENDER_NATIVE_EXECUTORS \
        -DBENDER_NATIVE_RETIRE_CENSUS=1 "-DINDEX_TAIL_ENABLED=$enabled" \
        "-DBENDER_NATIVE_INDEX_TAIL=$enabled" \
        "-DINDEX_TAIL_CODE=nx_${id}_code" "-DINDEX_TAIL_RETIRED=nx_${id}_retired" \
        -I"$runtime" -Isrc/include -Isrc/conf -iquote src/core \
        "-DNATIVE_EXECUTOR_C=\"$image/native.c\"" \
        test/native-index-tail.c "$runtime/libbender.a" -lm -lpthread -ldl "$@" -o "$root/check-$lane"
    "$root/check-$lane" "$fixture" </dev/null
done

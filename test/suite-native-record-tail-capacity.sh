#!/bin/sh
# AI-authored. Run from the repository root with a NATIVE_EXECUTORS=1 runtime.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-record-tail-capacity-XXXXXXXX")
trap 'rm -rf "$root"' EXIT
runtime=${BENDER_RUNTIME_BUILD:-build}
bender=$runtime/bender
fixture=test/fixtures/native-record-tail-capacity.ben
export BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_EXECUTORS=1
export BENDER_NATIVE_S1A=1 BENDER_NATIVE_S1B=3

"$bender" --no-jit test/native-record-tail-capacity-train.ben "$root/profile" </dev/null
"$bender" --no-jit tools/callgraph.ben "$fixture" --profile "$root/profile" \
    --emit-native-lib "$root/image" </dev/null >"$root/emitter.log" 2>&1 ||
    { cat "$root/emitter.log" >&2; exit 1; }
for label in LEAF NESTED; do
    target=capacity-$(printf '%s' "$label" | tr '[:upper:]' '[:lower:]')
    awk -v label="$label" -v target="$target" '
        $1 == "native-inline-tail" && $4 == target {
            sub(/^callee=/, "", $5)
            print "#define " label "_CODE nx_" $5 "_code"
            print "#define TAIL_" label "_CODE nx_" $2 "_code"
            print "#define TAIL_" label "_PC " $3
            ++sites
        }
        END { if (sites != 1) exit 1 }
    ' "$root/emitter.log" >>"$root/ids.h" || { cat "$root/emitter.log" >&2; exit 1; }
done

set --
if test "$(uname -s)" = Darwin; then
    set -- -framework Metal -framework Foundation -framework MetalPerformanceShaders -framework MetalPerformanceShadersGraph
fi
"${CC:-cc}" -std=c99 -O0 -ffp-contract=off -DBENDER_NATIVE_EXECUTORS \
    -I"$runtime" -Isrc/include -Isrc/conf -iquote src/core \
    "-DNATIVE_EXECUTOR_C=\"$root/image/native.c\"" "-DNATIVE_TAIL_IDS_H=\"$root/ids.h\"" \
    test/native-record-tail-capacity.c "$runtime/libbender.a" -lm -lpthread -ldl "$@" -o "$root/check"
"$root/check" "$fixture" </dev/null

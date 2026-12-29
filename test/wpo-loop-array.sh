#!/bin/sh
# AI-authored native differential. From a built checkout with native executors,
# a C compiler and Python 3, run sh test/wpo-loop-array.sh.
set -eu

bender=${BENDER_BIN:-./build/bender}
fixture=test/fixtures/wpo-loop-array.ben
root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-loop-array.XXXXXXXX")
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO loop-array artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

unset BENDER_WPO_LOOP_ARRAY BENDER_NATIVE_FORCE_DEOPT BENDER_NATIVE_NO_CONTINUATION
unset BENDER_HEAP_VERIFY BENDER_GC_VERIFY
export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_SCHED_FAIRTICK=0
export BENDER_QUANTUM_REFILL=0 BENDER_WPO_SCALAR=0 BENDER_WPO_PGO=0
export BENDER_NATIVE_EXECUTORS=1 XDG_CACHE_HOME="$root/cache"
export BENDER_TOOLS="${BENDER_TOOLS:-$PWD/tools}"

for mode in unset off on; do
    mkdir -p "$root/$mode"
    case "$mode" in
        unset) unset BENDER_WPO_LOOP_ARRAY ;;
        off) export BENDER_WPO_LOOP_ARRAY=0 ;;
        on) export BENDER_WPO_LOOP_ARRAY=1 ;;
    esac
    "$bender" --aot "$fixture" --native --native-telemetry --no-auto-pgo --no-jit \
        -o "$root/$mode/image" >"$root/$mode/build.log" 2>&1 </dev/null || {
        cat "$root/$mode/build.log" >&2
        exit 1
    }
done
diff -r "$root/unset/image-native" "$root/off/image-native"
grep -E '^native-executor [0-9]+ wpo-loop-array-.* loop-array$' "$root/on/build.log" \
    | awk '{print $3}' | sort >"$root/selected"
printf '%s\n' wpo-loop-array-carry wpo-loop-array-double \
    wpo-loop-array-index-flow wpo-loop-array-variable >"$root/expected"
diff -u "$root/expected" "$root/selected"

for workload in fast index recover; do
    env BENDER_NATIVE_EXECUTORS=0 "$bender" --no-jit "$fixture" "$workload" \
        >"$root/vm.$workload.out" 2>"$root/vm.$workload.err" </dev/null
    for lane in off on nochain forced verified; do
        mode=$lane
        case "$lane" in
            nochain) mode=on; set -- BENDER_NATIVE_NO_CONTINUATION=1 ;;
            forced) mode=on; set -- BENDER_NATIVE_FORCE_DEOPT=1 ;;
            verified) mode=on; set -- BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 ;;
            *) set -- ;;
        esac
        env "$@" "$root/$mode/image" --work-profile "$root/$lane.$workload.json" "$workload" \
            >"$root/$lane.$workload.out" 2>"$root/$lane.$workload.raw.err" </dev/null
        sed '/^native_init: available [0-9][0-9]* frame executors$/d; /^work-profile: /d' \
            "$root/$lane.$workload.raw.err" >"$root/$lane.$workload.err"
        diff -u "$root/vm.$workload.out" "$root/$lane.$workload.out"
        diff -u "$root/vm.$workload.err" "$root/$lane.$workload.err"
    done
done

id=$(awk '$2 == "wpo-loop-array-carry" {print $1}' "$root/on/image-native/native-executors.txt")
double_id=$(awk '$2 == "wpo-loop-array-double" {print $1}' "$root/on/image-native/native-executors.txt")
index_id=$(awk '$2 == "wpo-loop-array-index-flow" {print $1}' "$root/on/image-native/native-executors.txt")
variable_id=$(awk '$2 == "wpo-loop-array-variable" {print $1}' "$root/on/image-native/native-executors.txt")
test -n "$id" && test -n "$double_id" && test -n "$index_id" && test -n "$variable_id"
# Use the same generated file with telemetry on and with the release C flag.
# The runtime library keeps its own counters on to verify recovery allocations.
for telemetry in 1 0; do
    "${CC:-cc}" -std=c99 -O2 -ffp-contract=off -fno-fast-math -UNDEBUG \
        -Ibuild -Isrc/include -Isrc/conf -iquote src/core -I"$root/on/image-native" \
        -DBENDER_NATIVE_TELEMETRY="$telemetry" -DLOOP_ARRAY_ID="$id" -DLOOP_ARRAY_DOUBLE_ID="$double_id" \
        -DLOOP_ARRAY_CODE="nx_${id}_code" -DLOOP_ARRAY_OPS="nx_${id}_ops" -DLOOP_ARRAY_EDGES="nx_${id}_edges" \
        -DLOOP_ARRAY_DOUBLE_CODE="nx_${double_id}_code" \
        -DLOOP_ARRAY_INDEX_ID="$index_id" -DLOOP_ARRAY_INDEX_CODE="nx_${index_id}_code" \
        -DLOOP_ARRAY_VARIABLE_CODE="nx_${variable_id}_code" \
        -DLOOP_ARRAY_INDEX_OPS="nx_${index_id}_ops" -DLOOP_ARRAY_INDEX_EDGES="nx_${index_id}_edges" \
        test/wpo-loop-array-guards.c build/libbender.a ${WPO_LOOP_ARRAY_CLIBS:--lm -ldl -lpthread} -o "$root/guards-$telemetry"
    "$root/guards-$telemetry"
done

python3 - "$root" <<'PY'
import json
from pathlib import Path
import sys

root = Path(sys.argv[1])

def profile(lane, workload="fast"):
    return json.loads((root / f"{lane}.{workload}.json").read_text())

def ops(lane, workload="fast"):
    return {r["name"]: r["ops"] for r in profile(lane, workload)["top_native_ops"]}

for name, steps in (("wpo-loop-array-carry", 13462), ("wpo-loop-array-double", 4171)):
    # Exact retired words from both arms, zero trips, and full recurrence.
    assert ops("on")[name] == ops("nochain")[name] == ops("verified")[name] == steps
    assert steps != ops("forced").get(name, 0)

def allocations(lane, workload="fast"):
    return profile(lane, workload)["advisory_gc"]["allocations"]

assert allocations("off") - allocations("on") == 291
assert allocations("off") == allocations("forced")
assert allocations("on", "index") < allocations("off", "index")
assert 0 < ops("on", "recover")["wpo-loop-array-double"] < ops("on")["wpo-loop-array-double"]
assert profile("verified", "recover")["advisory_gc"]["major_cycles"] > 0
print("loop array: 291 allocations avoided; fallback and GC-verified parity passed")
PY

#!/bin/sh
# AI-authored native differential. From a built checkout with native executors,
# a C compiler and Python 3, run sh test/wpo-loop-array.sh.
# Set BENDER_LOOP_ARRAY_BASELINE to a checkout of 6a1f230e2 to also check
# that loading the loop-array modules leaves the disabled-mode gensym unchanged.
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

unset BENDER_WPO_LOOP_ARRAY BENDER_WPO_LOOP_INDEX_REUSE BENDER_WPO_LOOP_LOCAL_FRAME
unset BENDER_WPO_LOOP_POLL_VIEW BENDER_WPO_LOOP_MULTI_HEADER BENDER_WPO_LOOP_FINITE_INDEX
unset BENDER_NATIVE_FORCE_DEOPT BENDER_NATIVE_NO_CONTINUATION
unset BENDER_HEAP_VERIFY BENDER_GC_VERIFY
export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_SCHED_FAIRTICK=0
export BENDER_QUANTUM_REFILL=0 BENDER_WPO_SCALAR=0 BENDER_WPO_PGO=0
export BENDER_NATIVE_EXECUTORS=1 XDG_CACHE_HOME="$root/cache"
export BENDER_TOOLS="${BENDER_TOOLS:-$PWD/tools}"

if [ -n "${BENDER_LOOP_ARRAY_BASELINE:-}" ]; then
    probe_bender=$(command -v "$bender")
    case "$probe_bender" in
        /*) ;;
        *) probe_bender="$PWD/$probe_bender" ;;
    esac
    # The emitter imports the proof. Use the same CLI to load both trees.
    gensym_probe() (
        CDPATH= cd "$1"
        BENDER_TOOLS="$PWD/tools" BENDER_WPO_LOOP_ARRAY=1 BENDER_WPO_LOOP_INDEX_REUSE=0 \
            "$probe_bender" --no-jit -e '(do (require "./tools/wpo/loop-array") (print (gensym)))' </dev/null
    )
    gensym_probe "$PWD" >"$root/current.gensym"
    gensym_probe "$BENDER_LOOP_ARRAY_BASELINE" >"$root/baseline.gensym"
    test -s "$root/current.gensym"
    diff -u "$root/baseline.gensym" "$root/current.gensym"
fi

for mode in unset off on reuse local-off local finite; do
    mkdir -p "$root/$mode"
    unset BENDER_WPO_LOOP_INDEX_REUSE BENDER_WPO_LOOP_LOCAL_FRAME BENDER_WPO_LOOP_FINITE_INDEX
    case "$mode" in
        unset) unset BENDER_WPO_LOOP_ARRAY ;;
        off) export BENDER_WPO_LOOP_ARRAY=0 BENDER_WPO_LOOP_INDEX_REUSE=1 BENDER_WPO_LOOP_LOCAL_FRAME=1 ;;
        on) export BENDER_WPO_LOOP_ARRAY=1 ;;
        reuse) export BENDER_WPO_LOOP_ARRAY=1 BENDER_WPO_LOOP_INDEX_REUSE=1 ;;
        local-off) export BENDER_WPO_LOOP_ARRAY=1 BENDER_WPO_LOOP_INDEX_REUSE=1 BENDER_WPO_LOOP_LOCAL_FRAME=0 ;;
        local) export BENDER_WPO_LOOP_ARRAY=1 BENDER_WPO_LOOP_INDEX_REUSE=1 BENDER_WPO_LOOP_LOCAL_FRAME=1 ;;
        finite) export BENDER_WPO_LOOP_ARRAY=1 BENDER_WPO_LOOP_INDEX_REUSE=1 BENDER_WPO_LOOP_LOCAL_FRAME=1 BENDER_WPO_LOOP_FINITE_INDEX=1 ;;
    esac
    "$bender" --aot "$fixture" --native --native-telemetry --no-auto-pgo --no-jit \
        -o "$root/$mode/image" >"$root/$mode/build.log" 2>&1 </dev/null || {
        cat "$root/$mode/build.log" >&2
        exit 1
    }
done
unset BENDER_WPO_LOOP_INDEX_REUSE BENDER_WPO_LOOP_LOCAL_FRAME BENDER_WPO_LOOP_FINITE_INDEX
diff -r "$root/unset/image-native" "$root/off/image-native"
diff -r "$root/reuse/image-native" "$root/local-off/image-native"
# Every dynamic key here depends on a live argument or a stride that can
# become fractional, out of bounds or nil. No index guard can disappear.
diff -r "$root/local/image-native" "$root/finite/image-native"
diff -u "$root/on/image-native/native-executors.txt" "$root/reuse/image-native/native-executors.txt"
diff -u "$root/reuse/image-native/native-executors.txt" "$root/local/image-native/native-executors.txt"
grep -E '^native-executor [0-9]+ wpo-loop-array-.* loop-array$' "$root/on/build.log" \
    | awk '{print $3}' | sort >"$root/selected"
printf '%s\n' wpo-loop-array-carry wpo-loop-array-double \
    wpo-loop-array-index-flow wpo-loop-array-repeat wpo-loop-array-variable >"$root/expected"
diff -u "$root/expected" "$root/selected"

for workload in fast index repeat recover; do
    env BENDER_NATIVE_EXECUTORS=0 "$bender" --no-jit "$fixture" "$workload" \
        >"$root/vm.$workload.out" 2>"$root/vm.$workload.err" </dev/null
    for lane in off on reuse local nochain forced verified local-verified; do
        mode=$lane
        case "$lane" in
            nochain) mode=on; set -- BENDER_NATIVE_NO_CONTINUATION=1 ;;
            forced) mode=on; set -- BENDER_NATIVE_FORCE_DEOPT=1 ;;
            verified) mode=reuse; set -- BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 ;;
            local-verified) mode=local; set -- BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 ;;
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

manifest="$root/reuse/image-native/native-executors.txt"
id=$(awk '$2 == "wpo-loop-array-carry" {print $1}' "$manifest")
double_id=$(awk '$2 == "wpo-loop-array-double" {print $1}' "$manifest")
index_id=$(awk '$2 == "wpo-loop-array-index-flow" {print $1}' "$manifest")
variable_id=$(awk '$2 == "wpo-loop-array-variable" {print $1}' "$manifest")
test -n "$id" && test -n "$double_id" && test -n "$index_id" && test -n "$variable_id"
# Use both generated slot modes with telemetry on and with the release C flag.
# The runtime library keeps its own counters on to verify recovery allocations.
for mode in reuse local; do
    for telemetry in 1 0; do
        "${CC:-cc}" -std=c99 -O2 -ffp-contract=off -fno-fast-math -UNDEBUG \
            -Ibuild -Isrc/include -Isrc/conf -iquote src/core -I"$root/$mode/image-native" \
            -DBENDER_NATIVE_TELEMETRY="$telemetry" -DLOOP_ARRAY_ID="$id" -DLOOP_ARRAY_DOUBLE_ID="$double_id" \
            -DLOOP_ARRAY_CODE="nx_${id}_code" -DLOOP_ARRAY_OPS="nx_${id}_ops" -DLOOP_ARRAY_EDGES="nx_${id}_edges" \
            -DLOOP_ARRAY_DOUBLE_CODE="nx_${double_id}_code" \
            -DLOOP_ARRAY_INDEX_ID="$index_id" -DLOOP_ARRAY_INDEX_CODE="nx_${index_id}_code" \
            -DLOOP_ARRAY_VARIABLE_CODE="nx_${variable_id}_code" \
            -DLOOP_ARRAY_INDEX_OPS="nx_${index_id}_ops" -DLOOP_ARRAY_INDEX_EDGES="nx_${index_id}_edges" \
            test/wpo-loop-array-guards.c build/libbender.a ${WPO_LOOP_ARRAY_CLIBS:--lm -ldl -lpthread} \
            -o "$root/$mode/guards-$telemetry"
        "$root/$mode/guards-$telemetry"
    done
done

python3 - "$root" <<'PY'
import json
from pathlib import Path
import re
import sys

root = Path(sys.argv[1])

def profile(lane, workload="fast"):
    return json.loads((root / f"{lane}.{workload}.json").read_text())

def ops(lane, workload="fast"):
    return {r["name"]: r["ops"] for r in profile(lane, workload)["top_native_ops"]}

repeat_name = "wpo-loop-array-repeat"
repeat_id = next(
    row.split()[0] for row in (root / "reuse/image-native/native-executors.txt").read_text().splitlines()
    if row.endswith(f" {repeat_name}")
)

def repeat_source(lane):
    source = (root / lane / "image-native/native.c").read_text()
    return source.split(f"static BenderNativeStep nx_{repeat_id}(", 1)[1].split(
        f"static const BenderNativeCode nx_{repeat_id}_code", 1
    )[0]

guard = r"int index\d+ = nx_loop_array_index\("
marker = "WPO loop array reused index guard at PC "
baseline, reused = repeat_source("on"), repeat_source("reuse")
assert marker not in baseline and reused.count(marker) > 1
assert len(re.findall(guard, baseline)) == len(re.findall(guard, reused)) + reused.count(marker)
assert ">= 1u" in reused  # Narrower writes still need a guard.

local_marker = "/* WPO loop array local frame */"
source = (root / "local/image-native/native.c").read_text()
assert source.count(local_marker) == len((root / "expected").read_text().splitlines())
localized = repeat_source("local")
assert local_marker not in reused and localized.count(local_marker) == 1
assert localized.count(marker) == reused.count(marker)
assert len(re.findall(guard + "local", localized)) == len(re.findall(guard, reused))
assert localized.count("bender_native_poll(1)") == reused.count("bender_native_poll(1)")
# Recovery must publish before the PC commit and the materializations that follow it.
observations = list(re.finditer(r"(?m)^ +(?:if \(commit\) )?bender_native_set_pc\(", localized))
assert observations
for observation in observations:
    assert re.search(r"memcpy\(&s\[\d+\], &local\d+, sizeof\(Bender\)\);\s*$",
                     localized[:observation.start()])

def repeat_row(lane):
    return next(row for row in profile(lane, "repeat")["top_native_ops"] if row["name"] == repeat_name)

repeat = repeat_row("reuse")
assert repeat == repeat_row("on")
assert repeat["entries"] > repeat["vm_exits"] > 0 and repeat["ops"] > 64 * 32

for name, steps in (("wpo-loop-array-carry", 13462), ("wpo-loop-array-double", 4171)):
    # Exact retired words from both arms, zero trips, and full recurrence.
    assert ops("on")[name] == ops("nochain")[name] == ops("verified")[name] == steps
    assert steps != ops("forced").get(name, 0)

def allocations(lane, workload="fast"):
    return profile(lane, workload)["advisory_gc"]["allocations"]

assert allocations("off") - allocations("on") == 291
assert allocations("off") == allocations("forced")
assert allocations("on", "index") < allocations("off", "index")
assert allocations("on", "repeat") == allocations("reuse", "repeat")
for workload in ("fast", "index", "repeat", "recover"):
    for before, after in (("reuse", "local"), ("verified", "local-verified")):
        baseline, localized = profile(before, workload), profile(after, workload)
        for field in ("deterministic", "top_native_ops", "top_vm_exits", "advisory_gc"):
            assert baseline[field] == localized[field], (workload, field)
assert 0 < ops("on", "recover")["wpo-loop-array-double"] < ops("on")["wpo-loop-array-double"]
assert profile("verified", "recover")["advisory_gc"]["major_cycles"] > 0
print("loop array: 291 allocations avoided; fallback and GC-verified parity passed")
PY

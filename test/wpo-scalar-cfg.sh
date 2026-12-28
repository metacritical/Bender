#!/bin/sh
# AI-authored differential gate. Requires host native executors, a C compiler
# and Python 3. Run make test-wpo-scalar-cfg or sh test/wpo-scalar-cfg.sh after a build.
# Run BENDER_CODEGEN_SUPEROPS=0 sh test/wpo-scalar-cfg.sh to test unfused CALLs.
set -eu

bender=${BENDER_BIN:-./build/bender}
fixture=test/fixtures/wpo-scalar-cfg.ben
root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-scalar-cfg.XXXXXXXX")
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO scalar CFG artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

unset BENDER_NATIVE_FORCE_DEOPT BENDER_NATIVE_NO_CONTINUATION
export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_QUANTUM_REFILL=0
export BENDER_TOOLS="$PWD/tools" BENDER_NATIVE_EXECUTORS=1 BENDER_WPO_PGO=0
export BENDER_NATIVE_S1A=0 BENDER_NATIVE_S4=0 BENDER_NATIVE_CONT_STATIC=0
export BENDER_NATIVE_MAIN_REGION=0 BENDER_NATIVE_PRIVATE_CALLS=0

for mode in off on; do
    value=0
    [ "$mode" != on ] || value=1
    mkdir -p "$root/$mode"
    image="$root/$mode/image"
    BENDER_WPO_SCALAR="$value" "$bender" --aot "$fixture" --native --native-telemetry \
        --no-auto-pgo --no-jit -o "$image" >"$image.build.log" 2>&1 </dev/null || {
        cat "$image.build.log" >&2
        exit 1
    }
done

native="$root/on/image-native"
log="$root/on/image.build.log"
for name in join pick polls one; do
    id=$(awk -v name="wpo-cfg-$name" \
        '$1 == "native-executor" && $3 == name && $4 == "scalar" {print $2}' "$log")
    [ -n "$id" ]
    sed -n "/^static BenderNativeStep nx_$id(/,/^}/p" "$native/native.c" >"$root/$name.c"
    grep -q 'WPO scalar eliminated allocation at PC' "$root/$name.c"
    if grep -Eq 'bender_(array|tuple|fiber_push|native_young|put|gc_barrier)|nf_gate' "$root/$name.c"; then
        echo "WPO scalar CFG: an allocator, push, write barrier or GC gate remains in $name" >&2
        exit 1
    fi
done
if grep -Eq '^native-executor [0-9]+ wpo-cfg-(escape|opaque) scalar$' "$log"; then
    echo "WPO scalar CFG: an escaping aggregate was virtualized" >&2
    exit 1
fi
polls=$(awk '$2 == "wpo-cfg-polls" {print $1}' "$native/native-executors.txt")
"${CC:-cc}" -std=c99 -O2 -ffp-contract=off -fno-fast-math -UNDEBUG \
    -Ibuild -Isrc/include -Isrc/conf -iquote src/core -I"$native" \
    -DCFG_POLLS_CODE="nx_${polls}_code" \
    test/wpo-scalar-cfg-guards.c build/libbender.a ${WPO_SCALAR_CLIBS:--lm -ldl -lpthread} -o "$root/guards"
"$root/guards"

run() {
    mode=$1 label=$2 workload=$3
    shift 3
    env "$@" "$root/$mode/image" --work-profile "$root/$label.$workload.json" "$workload" \
        >"$root/$label.$workload.out" 2>"$root/$label.$workload.raw.err" </dev/null
    sed '/^work-profile: /d; /^native_init: available [0-9][0-9]* frame executors$/d' \
        "$root/$label.$workload.raw.err" >"$root/$label.$workload.err"
    diff -u "$root/vm.$workload.out" "$root/$label.$workload.out"
    diff -u "$root/vm.$workload.err" "$root/$label.$workload.err"
}

for workload in fast refuse gc; do
    "$bender" --no-jit "$fixture" "$workload" \
        >"$root/vm.$workload.out" 2>"$root/vm.$workload.err" </dev/null
    run off off "$workload"
    run on on "$workload"
    run on forced "$workload" BENDER_NATIVE_FORCE_DEOPT=1
done
run on verified fast BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
run on verified gc BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1

python3 - "$root" <<'PY'
import json
import os
from pathlib import Path
import sys

root = Path(sys.argv[1])

def profile(mode, workload):
    return json.loads((root / f"{mode}.{workload}.json").read_text())

def ops(mode, workload):
    return {r["name"]: r["ops"] for r in profile(mode, workload)["top_native_ops"]
            if r["ops"] and r["name"].startswith("wpo-cfg-")}

poll_ops = 2048 if os.environ.get("BENDER_CODEGEN_SUPEROPS") == "0" else 1664
expected = {"wpo-cfg-join": 2056, "wpo-cfg-pick": 1536,
            "wpo-cfg-polls": poll_ops, "wpo-cfg-one": 640}
assert ops("on", "fast") == expected
assert ops("verified", "fast") == expected
assert not ops("on", "refuse")
assert ops("verified", "gc") == {"wpo-cfg-pick": 768}
for mode in ("off", "forced"):
    assert not ops(mode, "fast")
    fast = profile("on", "fast")["advisory_gc"]
    baseline = profile(mode, "fast")["advisory_gc"]
    # 256 of each of the first three shapes, 128 one-arm births and
    # one additional boxed identity read across an array write.
    assert baseline["allocations"] - fast["allocations"] == 897, (mode, baseline, fast)
    assert baseline["requested_bytes"] > fast["requested_bytes"]
    assert (profile(mode, "refuse")["advisory_gc"]["allocations"] ==
            profile("on", "refuse")["advisory_gc"]["allocations"])
for mode in ("off", "on", "forced", "verified"):
    assert profile(mode, "gc")["advisory_gc"]["major_cycles"] > 0
print("WPO scalar CFG: 897 allocations eliminated against disabled and forced VM fallback")
PY

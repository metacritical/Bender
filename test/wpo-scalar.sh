#!/bin/sh
# AI-authored Phase 7B gate. Run from a built checkout with a native C
# compiler and Python 3: make -j4 all && sh test/wpo-scalar.sh
set -eu

root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-scalar.XXXXXXXX")
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO scalar artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

fixture=test/suite-wpo-scalar.ben
unset BENDER_WPO_SCALAR BENDER_NATIVE_FORCE_DEOPT BENDER_NATIVE_NO_CONTINUATION
export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_QUANTUM_REFILL=0
export BENDER_TOOLS="$PWD/tools" BENDER_NATIVE_EXECUTORS=1
export BENDER_NATIVE_S1A=0 BENDER_NATIVE_S4=0 BENDER_NATIVE_CONT_STATIC=0
export BENDER_NATIVE_MAIN_REGION=0 BENDER_NATIVE_PRIVATE_CALLS=0

# Freshly decode real words, then try mismatched words, unknown bits, a
# malformed return operand, and a shape with a non-numeric aggregate field.
./build/bender -e '
  (import ./tools/native-aggregate-proof :as p)
  (def d (disasm (fn [x y] (def a [x y]) (+ (a 0) (get a 1)))))
  (def plan (p/verify d))
  (assert (deep= [(first (plan :allocations)) (plan :polls)] [[1 (quote mktup)] 1]))
  (def original (get-in d [:bytecode-words 1]))
  (put-in d [:bytecode-words 1] (+ original 128))
  (assert (nil? (p/verify d)))
  (put-in d [:bytecode-words 1] (+ original 256))
  (assert (nil? (p/verify d)))
  (put-in d [:bytecode-words 1] original)
  (def end (- (length (d :bytecode-words)) 1))
  (put-in d [:bytecode end] [(quote ret) 64])
  (put-in d [:bytecode-words end] (+ 3 (* 64 256)))
  (assert (nil? (p/verify d)))
  (assert (nil? (p/verify (disasm (fn [x] (def a @[x :bad]) (get a 0))))))
  (assert (nil? (p/verify (disasm (fn [x] (def a @[x]) (def b @[a]) (get b 0))))))
  (def aliases (asm (quote {:arity 2 :slotcount 5 :bytecode
      [(push2 0 1) (ldi 0 42) (mkbtp 2) (movf 2 3) (ldi 2 9)
       (geti 0 3 0) (push 0) (mkarr 3) (inim 4 3 0) (ret 4)]})))
  (def aliases-plan (p/verify (disasm aliases)))
  (assert (deep= (aliases-plan :allocations) @[[2 (quote mkbtp)] [7 (quote mkarr)]]))
  (assert (= -1 (aliases-plan :result)))
  (assert (= 17 (aliases 17 29)))'

compile() (
    mode=$1
    shift
    case "$mode" in
        off) export BENDER_WPO_SCALAR=0 ;;
        on) export BENDER_WPO_SCALAR=1 ;;
    esac
    mkdir -p "$root/$mode"
    image="$root/$mode/image"
    ./build/bender --aot "$fixture" --native --native-telemetry --no-auto-pgo --no-jit \
        -o "$image" "$@" >"$image.build.log" 2>&1 </dev/null || {
        cat "$image.build.log" >&2
        exit 1
    }
)

compile unset -c
compile off
compile on

diff -r "$root/unset/image-native" "$root/off/image-native"
# Only the process-dependent ordering of registry names is canonicalized.
for mode in unset off; do
    source="$root/$mode/image.c"
    awk -v registry="$source.registry" '
        $0 == "static const char *bender_aot_names[] = {" { table = 1; print; next }
        $0 == "};" { table = 0 }
        table { print > registry; next }
        { print }
    ' "$source" >"$source.body"
    sort "$source.registry" >"$source.registry.sorted"
done
cmp "$root/unset/image.c.body" "$root/off/image.c.body"
cmp "$root/unset/image.c.registry.sorted" "$root/off/image.c.registry.sorted"

native="$root/on/image-native/native.c"
# Check each complete emitted body, including entry and return contracts.
for name in tuple array copy size; do
    id=$(awk -v name="wpo-scalar-$name" '$2 == name {print $1}' "$root/on/image-native/native-executors.txt")
    [ -n "$id" ]
    sed -n "/^static BenderNativeStep nx_$id(/,/^}/p" "$native" >"$root/$name.c"
    grep -q 'WPO scalar eliminated allocation at PC 1:' "$root/$name.c"
    grep -q 'if (\*pc != d->bytecode ||' "$root/$name.c"
    grep -q "nx_${id}_ops +=" "$root/$name.c"
    if grep -Eq 'bender_(array|tuple|fiber_push|native_young)|nf_gate' "$root/$name.c"; then
        echo "WPO scalar: an allocator, push, or GC gate remains in the $name executor" >&2
        exit 1
    fi
done
grep -q 'bender_native_poll_consume(2)' "$root/tuple.c"
grep -q 'bender_native_poll_consume(1)' "$root/array.c"
grep -q 'bender_wrap_integer(2)' "$root/size.c"
[ "$(grep -c 'WPO scalar eliminated allocation' "$native")" -eq 4 ]

run() {
    mode=$1 label=$2 case_name=$3
    shift 3
    if [ "$mode" = vm ]; then
        ./build/bender --no-jit "$fixture" "$case_name"
    else
        env "$@" "$root/$mode/image" --work-profile "$root/$label.$case_name.json" "$case_name"
    fi >"$root/$label.$case_name.out" 2>"$root/$label.$case_name.raw.err" </dev/null
    sed '/^work-profile: /d; /^native_init: available [0-9][0-9]* frame executors$/d' \
        "$root/$label.$case_name.raw.err" >"$root/$label.$case_name.err"
    diff -u "$root/vm.$case_name.out" "$root/$label.$case_name.out"
    diff -u "$root/vm.$case_name.err" "$root/$label.$case_name.err"
}

for case_name in local escaping refuse gc polls; do
    run vm vm "$case_name"
    run off off "$case_name"
    run on on "$case_name"
    run on forced "$case_name" BENDER_NATIVE_FORCE_DEOPT=1
done
run on verified gc BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1

python3 - "$root" <<'PY'
import json
import pathlib
import sys

root = pathlib.Path(sys.argv[1])

def report(mode, case):
    return json.loads((root / f"{mode}.{case}.json").read_text())

def scalar_ops(data):
    return {row["name"]: row["ops"] for row in data["top_native_ops"]
            if row["name"] in {"wpo-scalar-tuple", "wpo-scalar-array", "wpo-scalar-copy", "wpo-scalar-size"}}

on = report("on", "local")
off = report("off", "local")
forced = report("forced", "local")
ops = scalar_ops(on)
assert ops == {"wpo-scalar-tuple": 1200, "wpo-scalar-array": 1446, "wpo-scalar-copy": 16,
               "wpo-scalar-size": 96}, ops
for mode in ("off", "forced"):
    for case in ("local", "escaping", "refuse", "gc", "polls"):
        assert not scalar_ops(report(mode, case)), (mode, case)
assert not scalar_ops(report("on", "escaping"))
assert not scalar_ops(report("on", "refuse"))
assert scalar_ops(report("on", "polls")).get("wpo-scalar-tuple", 0)
assert forced["deterministic"]["native_boundary_exits"] >= 517
for baseline in (off, forced):
    eliminated = baseline["advisory_gc"]["allocations"] - on["advisory_gc"]["allocations"]
    assert eliminated == 517, eliminated
    assert baseline["advisory_gc"]["requested_bytes"] > on["advisory_gc"]["requested_bytes"]
assert report("off", "escaping")["advisory_gc"]["allocations"] == report("on", "escaping")["advisory_gc"]["allocations"]
print(f"WPO scalar: {on['advisory_gc']['allocations']} allocations vs "
      f"{off['advisory_gc']['allocations']} disabled and {forced['advisory_gc']['allocations']} forced")
PY

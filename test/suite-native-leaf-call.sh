#!/bin/sh
# AI-authored gate for Phase 3e (leaf core C function calls made in place by
# native executors, src/core/native_leaf_call.c; the default-on
# string/format + buffer/push-string fusion, src/core/native_format_fusion.c;
# `err` inside executor loops):
#  1. the fixture's leaf and fusion sites are emitted and every executor
#     registers (no "registration refused");
#  2. the --native image prints exactly the interpreter's output: formatted
#     bytes, scan results, RNG draws, error messages and error frames raised
#     inside leaf calls and the fusion, a failing assert inside a loop, and
#     an ev quantum interleaving that depends on every poll;
#  3. leaf calls and fused formats do not leave to the VM;
#  4. the same output with every executor guard failing
#     (BENDER_NATIVE_FORCE_DEOPT=1).
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-leaf-XXXXXXXX")
echo "native leaf call evidence: $root"
cp test/native-leaf-calls.ben "$root/l.ben"
BENDER_NO_PROFILE=1 ./build/bender --aot "$root/l.ben" --native \
    --no-auto-pgo --no-jit -o "$root/l" >"$root/build.log" 2>&1
for fn in fused-lines fused-values hex-round-trip formats buffer-formats scans \
          bad-format bad-leaf bad-scan assert-loop leaf-quantum fused-quantum \
          fused-quantum2; do
    grep -q "^[0-9]* $fn\$" "$root/l-native/native-executors.txt" ||
        { echo "no executor emitted for $fn" >&2; exit 1; }
done
grep -q 'bender_native_leaf_call(f, ' "$root/l-native/native.c" ||
    { echo "no leaf call site emitted" >&2; exit 1; }
grep -q 'bender_native_format_push(f, ' "$root/l-native/native.c" ||
    { echo "no format fusion site emitted" >&2; exit 1; }
# fused-quantum has one fused site and fused-quantum2 two.
fused_sites() {
    id=$(sed -n "s/^\([0-9]*\) $1\$/\1/p" "$root/l-native/native-executors.txt")
    awk "/^static BenderNativeStep nx_$id\(/,/^#undef NX_BOUNDARY/" "$root/l-native/native.c" |
        grep -c 'bender_native_format_push(f, '
}
test "$(fused_sites fused-quantum)" -eq 1 ||
    { echo "fused-quantum lacks its fused site" >&2; exit 1; }
test "$(fused_sites fused-quantum2)" -eq 2 ||
    { echo "fused-quantum2 lacks two fused sites" >&2; exit 1; }
BENDER_NO_PROFILE=1 ./build/bender test/native-leaf-calls.ben >"$root/interp.out"
BENDER_NO_PROFILE=1 BENDER_JIT=off "$root/l" >"$root/native.out" 2>"$root/native.err"
if grep -q 'registration refused' "$root/native.err"; then
    echo "an executor descriptor did not register:" >&2
    cat "$root/native.err" >&2; exit 1
fi
cmp "$root/native.out" "$root/interp.out"
exits=$(sed -n 's/^leaf-vm-exits //p' "$root/native.err")
test -n "$exits" || { echo "no VM exit count" >&2; exit 1; }
# 2000 hex round trips and 2000 fused lines: only fused-lines' periodic
# buffer/clear (a non-leaf call, about 100 times) may reach the VM.
test "$exits" -le 200 || { echo "leaf calls reached the VM: $exits" >&2; exit 1; }
BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_FORCE_DEOPT=1 "$root/l" >"$root/deopt.out" 2>/dev/null
cmp "$root/deopt.out" "$root/interp.out"
# AI-authored: compare scalar FFI bytes, buffer growth, and error frames.
if ./build/bender -e '(os/exit (if (dyn (quote ffi/write)) 0 1))'; then
    fixture=test/fixtures/native-scalar-ffi-leaf.ben
    BENDER_NO_PROFILE=1 ./build/bender "$fixture" >"$root/scalar-vm.out"
    BENDER_NO_PROFILE=1 BENDER_NATIVE_FFI_WRITE_LEAF=1 ./build/bender --aot \
        "$fixture" --native --no-auto-pgo --no-jit --native-telemetry \
        -o "$root/scalar" >"$root/scalar-build.log" 2>&1
    BENDER_NO_PROFILE=1 "$root/scalar" --work-profile "$root/scalar.json" >"$root/scalar.out"
    cmp "$root/scalar-vm.out" "$root/scalar.out"
    python3 - "$root/scalar.json" <<'PY'
import json
import sys

with open(sys.argv[1]) as report:
    counters = json.load(report)["deterministic"]
assert counters["native_ops"] > 0, counters
# The thousands of writes stay in native regions; verification reads use the VM.
assert counters["interpreted_calls"] < 100, counters
PY
fi
echo "PASS native leaf calls, format fusion and err in loops, interpreter parity"

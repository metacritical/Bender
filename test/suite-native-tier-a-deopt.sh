#!/bin/sh
# AI-authored gate: a Tier-A kernel never terminates the process on an input
# the VM handles. Out-of-domain inputs (int32 bit-op domain, shifts, bit
# immediates, array/tuple bounds and index integrality for get/in/inim/put/
# puti and call-shaped reads, a callee's deopt) make the kernel undo its own
# stores and deopt; its wrapper hands the call to the boxed original, in place
# of the wrapper when the VM called it (bender_native_redirect), so results,
# error messages, every debug/stack frame and the array state after an error
# are exactly the interpreter's (test/native-tier-a-deopt.ben).
#  1. the kernels are really native and really deopt-capable: every k-*
#     definition is registered, no generated kernel calls abort(), and the
#     undo/propagation/redirect shapes are present in native.c;
#  2. the image prints exactly what `bender --no-jit` prints, also under
#     BENDER_QUANTUM_REFILL=0 and the GC verifiers.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-tier-a-deopt-XXXXXXXX")
echo "native tier-a deopt evidence: $root"
fx=native-tier-a-deopt
cp "test/$fx.ben" "$root/$fx.ben"
BENDER_NO_PROFILE=1 ./build/bender --no-jit "test/$fx.ben" >"$root/$fx.interp" 2>/dev/null </dev/null
BENDER_NO_PROFILE=1 ./build/bender --aot "$root/$fx.ben" --native \
    --no-auto-pgo --no-jit -o "$root/$fx" >"$root/$fx.build.log" 2>&1 </dev/null ||
    { echo "$fx: --aot --native failed:" >&2; tail -20 "$root/$fx.build.log" >&2; exit 1; }
c="$root/$fx-native/native.c"
for k in k_band k_bor k_bxor k_shl k_shr k_imm k_get k_in k_inim k_call k_put k_puti k_put2 k_outer k_tail; do
    grep -q "^[A-Za-z].* $k(.*int \*nxta_dp) {" "$c" ||
        { echo "$fx: $k is not a deopt-capable Tier-A kernel" >&2; exit 1; }
done
if grep 'abort()' "$c" | grep -v 'scalar materialization audit' | grep -q .; then
    echo "$fx: generated native code still calls abort()" >&2; exit 1
fi
grep -q 'if (nxu_p1) \*nxu_p1 = nxu_v1;' "$c" || { echo "$fx: no store undo emitted" >&2; exit 1; }
grep -q 'k_band(p1, nxta_dp);' "$c" || { echo "$fx: no callee deopt propagation" >&2; exit 1; }
grep -q 'bender_native_redirect(k_band_wrapper)' "$c" || { echo "$fx: no in-place redirect" >&2; exit 1; }
run() {
    label=$1; shift
    env BENDER_NO_PROFILE=1 BENDER_JIT=off "$@" "$root/$fx" >"$root/$fx.$label.out" 2>"$root/$fx.$label.err" </dev/null ||
        { echo "$fx: image failed ($label)" >&2; cat "$root/$fx.$label.err" >&2; exit 1; }
    cmp "$root/$fx.$label.out" "$root/$fx.interp" ||
        { echo "$fx: native output differs from the interpreter ($label)" >&2;
          diff "$root/$fx.interp" "$root/$fx.$label.out" >&2 || true; exit 1; }
}
run native
run norefill BENDER_QUANTUM_REFILL=0
run verify BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
grep -q 'registered 15 wrappers' "$root/$fx.native.err" ||
    { echo "$fx: expected 15 registered kernels" >&2; cat "$root/$fx.native.err" >&2; exit 1; }
echo "PASS native Tier-A deopt: out-of-domain inputs raise the VM's errors and frames"

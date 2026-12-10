#!/bin/sh
# AI-authored gate for Phase 3h step 8: integer range facts in unboxed loop
# strips (tools/native-loop-strip-range.ben, test/native-int-ranges.ben):
# exact integer arithmetic on int64 shadows, mod / divf / rem by constants,
# loop-carried header facts (speculative strip variant guarded at entry,
# generic variant otherwise) and speculative integer division.
#  1. every g-* loop is admitted as a strip; g-rounds, g-div and g-carry get
#     a speculative variant (and its generic twin), and the generated code
#     has integer mod / division on shadows;
#  2. the image prints exactly the interpreter's output: values at the int32,
#     uint32 and 2^53 edges, -0.0, NaN, infinities and fractions (which must
#     fall back), errors and their frames, an ev interleaving;
#  3. the same under BENDER_QUANTUM_REFILL=0, the GC verifiers and the
#     forced-deoptimization differential;
#  4. a strip-probe build shows the speculative strips ran.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
: "${CC:=cc}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-int-ranges-XXXXXXXX")
echo "native int ranges evidence: $root"
fx=native-int-ranges
cp "test/$fx.ben" "$root/$fx.ben"
BENDER_NO_PROFILE=1 ./build/bender "test/$fx.ben" >"$root/$fx.interp" </dev/null
grep -q '^quantum ' "$root/$fx.interp" || { echo "fixture printed no quantum line" >&2; exit 1; }
BENDER_NO_PROFILE=1 BENDER_NATIVE_LOOP_STRIP_LOG=1 ./build/bender --aot "$root/$fx.ben" --native \
    --no-auto-pgo --no-jit -c -o "$root/$fx" >"$root/$fx.build.log" 2>&1
for name in g-rounds g-div g-zero g-carry g-overflow g-step; do
    grep -q "loop-strip $name [0-9]*\.\.[0-9]* admitted" "$root/$fx.build.log" ||
        { echo "$name: the loop was not admitted as a strip" >&2; exit 1; }
done
nc="$root/$fx-native/native.c"
ex="$root/$fx-native/native-executors.txt"
for name in g-rounds g-div g-carry; do
    id=$(sed -n "s/^\([0-9]*\) $name\$/\1/p" "$ex")
    [ -n "$id" ] || { echo "no executor for $name" >&2; exit 1; }
    grep -q "^static int nxls_nx_${id}_[0-9]*_spec_ = 1;" "$nc" ||
        { echo "$name: no speculative strip variant" >&2; exit 1; }
    grep -q "nxls_nx_${id}_[0-9]*_g(Bender" "$nc" ||
        { echo "$name: no generic strip variant" >&2; exit 1; }
done
grep -qF '% INT64_C(4294967296)' "$nc" || { echo "no integer mod by 2^32" >&2; exit 1; }
grep -qF 'nxls_i53ok_(' "$nc" || { echo "no speculative integer division" >&2; exit 1; }
grep -qF 'nxls_inrange_(' "$nc" || { echo "no header fact guard" >&2; exit 1; }
BENDER_NO_PROFILE=1 ./build/bender --aot "$root/$fx.ben" --native \
    --no-auto-pgo --no-jit -o "$root/$fx" >"$root/$fx.link.log" 2>&1
run() {
    label=$1; shift
    env BENDER_NO_PROFILE=1 BENDER_JIT=off "$@" "$root/$fx" >"$root/$fx.$label.out" 2>"$root/$fx.$label.err" </dev/null
    if grep -q 'registration refused' "$root/$fx.$label.err"; then
        echo "an executor descriptor did not register" >&2; cat "$root/$fx.$label.err" >&2; exit 1
    fi
    cmp "$root/$fx.$label.out" "$root/$fx.interp" ||
        { echo "native output differs from the interpreter ($label)" >&2; exit 1; }
}
run native
run norefill BENDER_QUANTUM_REFILL=0
run verify BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
run deopt BENDER_NATIVE_FORCE_DEOPT=1
$CC -std=c99 -O2 -fno-fast-math -ffp-contract=off -DBENDER_AOT_NATIVE_INIT \
    -DBENDER_NATIVE_LOOP_STRIP_PROBE -Ibuild -Isrc/include -iquote src/core -Isrc/conf \
    "$root/$fx.c" "$nc" build/libbender.a -lm -ldl -lpthread \
    -o "$root/$fx.probe" 2>"$root/$fx.probe.cc"
env BENDER_NO_PROFILE=1 BENDER_JIT=off "$root/$fx.probe" >"$root/$fx.probe.out" 2>"$root/$fx.probe.err" </dev/null
cmp "$root/$fx.probe.out" "$root/$fx.interp" ||
    { echo "probe build output differs from the interpreter" >&2; exit 1; }
for name in g-rounds g-div g-carry g-zero; do
    id=$(sed -n "s/^\([0-9]*\) $name\$/\1/p" "$ex")
    line=$(grep "^loop-strip-probe nxls_nx_${id}_" "$root/$fx.probe.err" | head -1)
    echo "$line" | grep -q ' exits=[1-9]' ||
        { echo "strip of $name never ran: $line" >&2; exit 1; }
done
echo "PASS native int ranges: range-lowered strips match the interpreter"

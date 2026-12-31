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
#  4. the vector strip publishes the current double before consuming the
#     full chunk; probes witness the full batch and a partial batch handing
#     off to the scalar header, as well as the speculative scalar strips.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
: "${CC:=cc}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-int-ranges-XXXXXXXX")
echo "native int ranges evidence: $root"
# Probe only compiler/header capability, not executor admission or fixture
# results: on supported targets a missing or broken strip must still fail.
$CC -Ibuild -Isrc/include -Isrc/conf ${BENDER_INT_RANGES_CFLAGS:-} -dM -E -x c \
    test/native-int-ranges-support.h >"$root/support.macros" 2>"$root/support.cc" ||
    { cat "$root/support.cc" >&2; exit 1; }
if ! grep -qx '#define BENDER_TEST_INT_RANGES_SUPPORTED 1' "$root/support.macros"; then
    echo 'SKIP native int ranges: general native loop strips are not supported'
    exit 0
fi
# Raw branches with coincident and distinct successors: check precise
# lowering plus both zero signs after real strip exits. Direct executors
# bypass the source compiler's empty-branch optimization.
BENDER_NO_PROFILE=1 ./build/bender test/native-int-coincident-emit.ben "$root/coincident.c"
$CC -std=c99 -O2 -fno-fast-math -ffp-contract=off -DBENDER_NATIVE_LOOP_STRIP_PROBE \
    -Ibuild -Isrc/include -iquote src/core -Isrc/conf "-DNATIVE_EXECUTOR_C=\"$root/coincident.c\"" \
    test/native-int-coincident.c build/libbender.a -lm -ldl -lpthread -o "$root/coincident" \
    2>"$root/coincident.cc"
env BENDER_NO_PROFILE=1 BENDER_JIT=off "$root/coincident"
fx=native-int-ranges
cp "test/$fx.ben" "$root/$fx.ben"
BENDER_NO_PROFILE=1 ./build/bender "test/$fx.ben" >"$root/$fx.interp" </dev/null
grep -q '^quantum ' "$root/$fx.interp" || { echo "fixture printed no quantum line" >&2; exit 1; }
grep -qxF 'vector-publish 17 5 17' "$root/$fx.interp" ||
    { echo "fixture did not produce the expected full-batch values" >&2; exit 1; }
grep -qxF 'vector-handoff 17 6 17' "$root/$fx.interp" ||
    { echo "fixture did not produce the expected scalar-handoff values" >&2; exit 1; }
grep -qxF 'range-entry-int 8 @[6 7 8]' "$root/$fx.interp" &&
    grep -qxF 'range-entry-frac 3.5 @[1.5 2.5 3.5]' "$root/$fx.interp" ||
    { echo "fixture did not produce the expected specialization and fallback values" >&2; exit 1; }
BENDER_NO_PROFILE=1 BENDER_NATIVE_LOOP_STRIP_LOG=1 ./build/bender --aot "$root/$fx.ben" --native \
    --no-auto-pgo --no-jit -c -o "$root/$fx" >"$root/$fx.build.log" 2>&1
for name in g-rounds g-div g-zero g-carry g-overflow g-range-entry g-step g-residue g-signed-residue; do
    grep -q "loop-strip $name [0-9]*\.\.[0-9]* admitted" "$root/$fx.build.log" ||
        { echo "$name: the loop was not admitted as a strip" >&2; exit 1; }
done
nc="$root/$fx-native/native.c"
ex="$root/$fx-native/native-executors.txt"
vector_h=$(sed -n 's/^loop-vector g-vector-publish \([0-9]*\)\.\.[0-9]* admitted$/\1/p' "$root/$fx.build.log")
vector_id=$(sed -n 's/^\([0-9]*\) g-vector-publish$/\1/p' "$ex")
[ -n "$vector_h" ] && [ -n "$vector_id" ] ||
    { echo "g-vector-publish: no vector kernel" >&2; exit 1; }
# `last-value` is slot 3 in this fixture (the three parameters are 0..2).
# A false header can republish it after the chunk end and mask a bad write
# there. Check the actual chunk-end block, before its poll consumption.
awk -v strip="nxls_nx_${vector_id}_${vector_h}" -v label="nxls_chunk_end_${vector_h}_:;" '
    /^static / { in_strip = index($0, "int32_t " strip "(Bender ") != 0; in_chunk = 0 }
    /^#undef NXLS_TICK$/ { in_strip = in_chunk = 0 }
    in_strip && $0 == label { in_chunk = 1; next }
    in_chunk && /^bender_native_view_consume\(/ { saw_consume = 1; exit }
    in_chunk && /s\[3\] =/ { writes++ }
    in_chunk && $0 == "s[3] = bender_wrap_number(nxls_d3_);" { saw_double = 1 }
    END { exit !(saw_consume && writes == 1 && saw_double) }
' "$nc" || { echo "g-vector-publish: chunk-end slot 3 is not published from its double" >&2; exit 1; }
for name in g-rounds g-div g-carry; do
    id=$(sed -n "s/^\([0-9]*\) $name\$/\1/p" "$ex")
    [ -n "$id" ] || { echo "no executor for $name" >&2; exit 1; }
    grep -q "^static int nxls_nx_${id}_[0-9]*_spec_ = 1;" "$nc" ||
        { echo "$name: no speculative strip variant" >&2; exit 1; }
    grep -q "nxls_nx_${id}_[0-9]*_g(Bender" "$nc" ||
        { echo "$name: no generic strip variant" >&2; exit 1; }
done
grep -qF '% INT64_C(4294967296)' "$nc" || { echo "no integer mod by 2^32" >&2; exit 1; }
if [ "${BENDER_WPO_NONNEGATIVE_RANGES:-}" = 1 ] && [ "${BENDER_WPO_UNSIGNED_REM:-}" = 1 ]; then
    grep -Eq '= \(uint64_t\)nxls_d[0-9]+_l % INT64_C\(225\);' "$nc" ||
        { echo "no unsigned reduction for nonnegative product" >&2; exit 1; }
    if grep -Eq '= \(uint64_t\)nxls_d[0-9]+_l % INT64_C\(45\);' "$nc"; then
        echo "signed product emitted as unsigned"; exit 1
    fi
fi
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
for name in g-rounds g-div g-carry; do
    id=$(sed -n "s/^\([0-9]*\) $name\$/\1/p" "$ex")
    grep -q "^loop-strip-spec-probe nxls_nx_${id}_[0-9]* active=[1-9][0-9]* " "$root/$fx.probe.err" ||
        { echo "$name: speculative strip did not activate after its guards" >&2; exit 1; }
done
range_id=$(sed -n 's/^\([0-9]*\) g-range-entry$/\1/p' "$ex")
range_h=$(sed -n 's/^loop-strip g-range-entry \([0-9]*\)\.\.[0-9]* admitted$/\1/p' "$root/$fx.build.log")
test -n "$range_id" && test -n "$range_h" &&
    grep -qx "loop-strip-spec-probe nxls_nx_${range_id}_${range_h} active=1 range-refused=1 generic-active=1" "$root/$fx.probe.err" ||
    { echo "g-range-entry: expected one active specialization, one range refusal and one active generic fallback" >&2; exit 1; }
# Both calls completed inside the strip: one 4096-iteration batch went to
# the chunk end; the other 9 iterations fell through to the scalar header.
grep -qx "loop-vector-probe nxlv_nx_${vector_id}_${vector_h} calls=2 iterations=4105 chunk-ends=1" "$root/$fx.probe.err" &&
    grep -qx "loop-strip-probe nxls_nx_${vector_id}_${vector_h} refused=0 exits=2 interrupts=0" "$root/$fx.probe.err" ||
    { echo "g-vector-publish: did not observe the full chunk and scalar handoff" >&2; exit 1; }
echo "PASS native int ranges: range-lowered strips and vector publication/handoff match the interpreter"

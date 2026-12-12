#!/bin/sh
# AI-authored gate for whole-nest regions step 1: loop strips with body polls
# reserve them at their latch crossings (tools/native-loop-strip-nest.ben,
# reach-mode?) and check the read call condition once at entry
# (test/native-strip-reach.ben).
#  1. the pair nest, the innermost read loops and the deep nest are admitted
#     strips, and the generated code has no per-read poll or stack exit;
#  2. the image prints exactly the interpreter's output: IEEE bits (division
#     by zero, NaN payloads, -0.0, sqrt of negatives), error messages and
#     frames at every poisoned or missing element, aliasing of read and
#     written arrays, early exits, and an ev interleaving in which another
#     task mutates the arrays the strips read;
#  3. the same under BENDER_QUANTUM_REFILL=0, the GC verifiers and the
#     forced-deoptimization differential (every strip refuses);
#  4. a strip-probe build shows the strips ran, and that a poll tripped
#     inside a strip.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
: "${CC:=cc}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-strip-reach-XXXXXXXX")
echo "native strip reach evidence: $root"
fx=native-strip-reach
cp "test/$fx.ben" "$root/$fx.ben"
BENDER_NO_PROFILE=1 ./build/bender "test/$fx.ben" >"$root/$fx.interp" </dev/null
grep -q '^quantum ' "$root/$fx.interp" || { echo "fixture printed no quantum line" >&2; exit 1; }
BENDER_NO_PROFILE=1 BENDER_NATIVE_LOOP_STRIP_LOG=1 ./build/bender --aot "$root/$fx.ben" --native \
    --no-auto-pgo --no-jit -c -o "$root/$fx" >"$root/$fx.build.log" 2>&1
loops="p-advance i-dot i-scale i-axpy i-roots d-search c-rot b-lit b-pairs b-down b-grow"
for name in $loops; do
    grep -q "loop-strip $name [0-9]*\.\.[0-9]* admitted" "$root/$fx.build.log" ||
        { echo "$name: no admitted strip" >&2; exit 1; }
    grep -q "loop-strip $name .* refused" "$root/$fx.build.log" &&
        { echo "$name: a loop was refused" >&2; exit 1; }
done
nc="$root/$fx-native/native.c"
grep -q 'nxls_sk_' "$nc" && { echo "generated code still checks the call condition per read" >&2; exit 1; }
grep -q 'if (nxls_done_ >= nxls_cap_ - nxls_last_) goto' "$nc" &&
    { echo "generated code still checks the chunk per read" >&2; exit 1; }
# Step 3: literal-bound strips prove their index ranges at entry and fall
# back to a checked twin.
grep -q '_ <= 5) return nxls_nx_[0-9]*_[0-9]*_c(s, d, nxls_counts_' "$nc" ||
    { echo "generated code lacks an entry-proven index range" >&2; exit 1; }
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
for mode in "" "BENDER_QUANTUM_REFILL=0"; do
    # shellcheck disable=SC2086
    env BENDER_NO_PROFILE=1 BENDER_JIT=off $mode "$root/$fx.probe" >"$root/$fx.probe.out" 2>"$root/$fx.probe.err" </dev/null
    cmp "$root/$fx.probe.out" "$root/$fx.interp" ||
        { echo "probe build output differs from the interpreter ($mode)" >&2; exit 1; }
done
ex="$root/$fx-native/native-executors.txt"
tripped=0
for name in $loops; do
    id=$(sed -n "s/^\([0-9]*\) $name\$/\1/p" "$ex")
    [ -n "$id" ] || { echo "no executor for $name" >&2; exit 1; }
    hdr=$(sed -n "s/^loop-strip $name \([0-9]*\)\.\.[0-9]* admitted\$/\1/p" "$root/$fx.build.log" | sort -n | head -1)
    line=$(grep "^loop-strip-probe nxls_nx_${id}_${hdr} " "$root/$fx.probe.err" || true)
    [ -n "$line" ] || { echo "no strip probe for $name" >&2; exit 1; }
    echo "$line" | grep -q ' exits=[1-9]' ||
        { echo "strip of $name never ran: $line" >&2; exit 1; }
    echo "$line" | grep -q ' interrupts=0$' || tripped=1
done
[ "$tripped" = 1 ] || { echo "no poll tripped inside a strip" >&2; exit 1; }
echo "PASS native strip reach: reach-reserved strips match the interpreter"

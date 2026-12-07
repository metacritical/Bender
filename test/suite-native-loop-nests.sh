#!/bin/sh
# AI-authored gate for Phase 3h step 7: whole loop nests as unboxed loop
# strips (tools/native-loop-strip-nest.ben, test/native-loop-nests.ben):
# two- and three-level nests, an inner `while` with breaks, eq/neq and
# calli reads, a buffer receiver, lazily written slots, inlined callees and
# a core math cfunction inside a nest, swaps, rewritten receivers, length.
#  1. every n-* outer loop is admitted as a nest strip, and so is every r-*
#     loop, whose receiver slots are rewritten inside (an array of rows,
#     swaps; tools/native-loop-strip-recv.ben);
#  2. the image prints exactly the interpreter's output: results, error
#     messages and every frame (name@pc) of errors raised in inner and outer
#     loops at every position of a poisoned element, aliasing, and an ev
#     interleaving that depends on the polls of every loop level;
#  3. the same under BENDER_QUANTUM_REFILL=0, the GC verifiers and the
#     forced-deoptimization differential (every strip refuses);
#  4. a strip-probe build shows every nest strip ran, and that a poll
#     tripped inside a nest.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
: "${CC:=cc}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-loop-nests-XXXXXXXX")
echo "native loop nests evidence: $root"
fx=native-loop-nests
cp "test/$fx.ben" "$root/$fx.ben"
BENDER_NO_PROFILE=1 ./build/bender "test/$fx.ben" >"$root/$fx.interp" </dev/null
grep -q '^quantum ' "$root/$fx.interp" || { echo "fixture printed no quantum line" >&2; exit 1; }
BENDER_NO_PROFILE=1 BENDER_NATIVE_LOOP_STRIP_LOG=1 ./build/bender --aot "$root/$fx.ben" --native \
    --no-auto-pgo --no-jit -c -o "$root/$fx" >"$root/$fx.build.log" 2>&1
# name:header..latch of each nest (the outermost loop).
nests="n-mat n-three n-sieve n-lazy n-call n-flips r-rows r-sum-rows r-swap n-latches n-flag"
for name in $nests; do
    n=$(grep -c "loop-strip $name [0-9]*\.\.[0-9]* admitted" "$root/$fx.build.log" || true)
    case $name in r-swap|n-latches|n-flag) want=1 ;; *) want=2 ;; esac
    [ "$n" -ge "$want" ] || { echo "$name: the nest was not admitted as a strip" >&2; exit 1; }
    grep -q "loop-strip $name .* refused" "$root/$fx.build.log" &&
        { echo "$name: a loop of the nest was refused" >&2; exit 1; }
done
grep -qF 'NXLS_RECHUNK(' "$root/$fx-native/native.c" ||
    { echo "generated code lacks the nest crossing" >&2; exit 1; }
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
    "$root/$fx.c" "$root/$fx-native/native.c" build/libbender.a -lm -ldl -lpthread \
    -o "$root/$fx.probe" 2>"$root/$fx.probe.cc"
for mode in "" "BENDER_QUANTUM_REFILL=0"; do
    # shellcheck disable=SC2086
    env BENDER_NO_PROFILE=1 BENDER_JIT=off $mode "$root/$fx.probe" >"$root/$fx.probe.out" 2>"$root/$fx.probe.err" </dev/null
    cmp "$root/$fx.probe.out" "$root/$fx.interp" ||
        { echo "probe build output differs from the interpreter ($mode)" >&2; exit 1; }
done
ex="$root/$fx-native/native-executors.txt"
tripped=0
for name in $nests; do
    id=$(sed -n "s/^\([0-9]*\) $name\$/\1/p" "$ex")
    [ -n "$id" ] || { echo "no executor for $name" >&2; exit 1; }
    hdr=$(sed -n "s/^loop-strip $name \([0-9]*\)\.\.[0-9]* admitted\$/\1/p" "$root/$fx.build.log" | sort -n | head -1)
    line=$(grep "^loop-strip-probe nxls_nx_${id}_${hdr} " "$root/$fx.probe.err" || true)
    [ -n "$line" ] || { echo "no strip probe for the nest of $name" >&2; exit 1; }
    echo "$line" | grep -q ' exits=[1-9]' ||
        { echo "nest strip of $name never ran: $line" >&2; exit 1; }
    echo "$line" | grep -q ' interrupts=0$' || tripped=1
done
[ "$tripped" = 1 ] || { echo "no poll tripped inside a nest strip" >&2; exit 1; }
echo "PASS native loop nests: nest strips match the interpreter"

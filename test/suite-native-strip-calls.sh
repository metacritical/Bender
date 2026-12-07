#!/bin/sh
# AI-authored gate for Phase 3h step 5: calls inlined into unboxed loop
# strips (tools/native-loop-strip-call.ben, test/native-strip-calls.ben):
# Bender callees (bit ops, global array reads, nested calls, branches,
# boolean arguments, a tail call, a numeric var, a global array argument),
# core `not`, core math
# cfunctions and a clean Tier-A kernel; `not` in the executors' call ladder.
#  1. every inlining fixture loop is admitted as a strip with an inlined
#     call; unresolved callees stay out (the var-bound hook, a redefined name);
#  2. the image prints exactly the interpreter's output: results, error
#     messages and every frame (name@pc) of errors raised inside inlined
#     callees, values after rebinding a var the callee reads, and an ev
#     interleaving that depends on every poll the inlined calls charge;
#  3. the same under BENDER_QUANTUM_REFILL=0, the GC verifiers and the
#     forced-deoptimization differential (every inlining strip refuses);
#  4. a strip-probe build shows every inlining strip ran (and exited).
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
: "${CC:=cc}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-strip-calls-XXXXXXXX")
echo "native strip calls evidence: $root"
fx=native-strip-calls
cp "test/$fx.ben" "$root/$fx.ben"
BENDER_NO_PROFILE=1 ./build/bender "test/$fx.ben" >"$root/$fx.interp" </dev/null
grep -q '^quantum ' "$root/$fx.interp" || { echo "fixture printed no quantum line" >&2; exit 1; }
BENDER_NO_PROFILE=1 BENDER_NATIVE_LOOP_STRIP_LOG=1 ./build/bender --aot "$root/$fx.ben" --native \
    --no-auto-pgo --no-jit -c -o "$root/$fx" >"$root/$fx.build.log" 2>&1
strips="c-rot c-num c-bool c-math c-arg c-glob c-var"
for name in $strips; do
    grep -q "loop-strip $name [0-9]*\.\.[0-9]* admitted" "$root/$fx.build.log" ||
        { echo "no admitted strip for $name" >&2; exit 1; }
done
for name in c-hook c-redef-a c-redef-b; do
    grep -q "loop-strip $name [0-9]*\.\.[0-9]* refused" "$root/$fx.build.log" ||
        { echo "$name: an unresolved callee was inlined" >&2; exit 1; }
done
for needle in 'bender_native_strip_call_ok(f' 'bender_native_helper_nested_ok(' \
              'bender_native_is_not_cfun(' 'bender_native_pure_math_cfun(' '/* inlined lsr */' \
              ' = kern(' 'nxls_sp_++;' 'bender_native_is_not_cfun(bender_unwrap_cfunction(nxcallee_))'; do
    grep -qF "$needle" "$root/$fx-native/native.c" ||
        { echo "generated code lacks $needle" >&2; exit 1; }
done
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
BENDER_NO_PROFILE=1 BENDER_JIT=off "$root/$fx.probe" >"$root/$fx.probe.out" 2>"$root/$fx.probe.err" </dev/null
cmp "$root/$fx.probe.out" "$root/$fx.interp" ||
    { echo "probe build output differs from the interpreter" >&2; exit 1; }
ex="$root/$fx-native/native-executors.txt"
for name in $strips; do
    id=$(sed -n "s/^\([0-9]*\) $name\$/\1/p" "$ex")
    [ -n "$id" ] || { echo "no executor for $name" >&2; exit 1; }
    line=$(grep "^loop-strip-probe nxls_nx_${id}_[0-9]* " "$root/$fx.probe.err" || true)
    [ -n "$line" ] || { echo "no strip probe for $name" >&2; exit 1; }
    echo "$line" | grep -q ' exits=[1-9]' ||
        { echo "strip of $name never ran: $line" >&2; exit 1; }
done
echo "PASS native strip calls: inlined calls match the interpreter"

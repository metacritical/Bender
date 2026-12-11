#!/bin/sh
# AI-authored gate for native call resume: after a native executor's call to
# an interpreted Bender function returns, the executor is re-entered at the
# return PC when the following native work (here a helper call) repays the
# entry (tools/loop-executor-plan.ben native-run-lengths-s1a,
# test/native-call-resume.ben).
#  1. the image prints exactly the interpreter's output when the interpreted
#     callee returns, yields from a fiber, raises (message and every frame),
#     is swapped mid-loop, allocates enough to collect, stops at a
#     breakpoint and single-steps, and under an ev timeslice interleaving;
#  2. the same under BENDER_QUANTUM_REFILL=0, the GC verifiers and the
#     forced-deoptimization differential;
#  3. a telemetry build shows the caller loop re-entering native code once
#     per iteration (it was never entered before the change).
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
: "${CC:=cc}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-call-resume-XXXXXXXX")
echo "native call resume evidence: $root"
fx=native-call-resume
cp "test/$fx.ben" "$root/$fx.ben"
BENDER_NO_PROFILE=1 ./build/bender "test/$fx.ben" >"$root/$fx.interp" </dev/null
grep -q '^err error bad key 41 at record-err@' "$root/$fx.interp" ||
    { echo "fixture did not raise inside the callee" >&2; exit 1; }
grep -q '^break dead [0-9]* stops [1-9]' "$root/$fx.interp" ||
    { echo "fixture did not stop at the callee breakpoint" >&2; exit 1; }
BENDER_NO_PROFILE=1 ./build/bender --aot "$root/$fx.ben" --native \
    --no-auto-pgo --no-jit -o "$root/$fx" >"$root/$fx.build.log" 2>&1
gen="$root/$fx-native"
for name in drive drive-yield drive-err drive-alloc qdrive; do
    grep -q "^[0-9]* $name\$" "$gen/native-executors.txt" ||
        { echo "no executor for $name" >&2; exit 1; }
done
grep -q '^native-helper [0-9]* [0-9]* step ' "$root/$fx.build.log" ||
    { echo "step was not lowered to a native helper" >&2; exit 1; }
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
BENDER_NO_PROFILE=1 ./build/bender --aot "$root/$fx.ben" --native --native-telemetry \
    --no-auto-pgo --no-jit -o "$root/$fx.tel" >"$root/$fx.tel.log" 2>&1
BENDER_NO_PROFILE=1 BENDER_JIT=off "$root/$fx.tel" --work-profile "$root/$fx.work.json" \
    >"$root/$fx.tel.out" 2>"$root/$fx.tel.err" </dev/null
cmp "$root/$fx.tel.out" "$root/$fx.interp" ||
    { echo "telemetry build output differs from the interpreter" >&2; exit 1; }
# drive runs 200000 + 3 (breakpoint run) + 1000 iterations; each must enter
# the executor at the interpreted call's return PC.
entries=$(sed -n 's/.*"name":"drive","entries":\([0-9]*\).*/\1/p' "$root/$fx.work.json" | head -n 1)
echo "drive native entries: ${entries:-none}"
[ -n "$entries" ] && [ "$entries" -ge 200000 ] ||
    { echo "the caller loop did not resume natively after the interpreted call" >&2; exit 1; }
echo "PASS native call resume: re-entry after interpreted calls matches the interpreter"

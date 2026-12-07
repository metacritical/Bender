#!/bin/sh
# AI-authored gate for the Phase 3h inline executor helpers
# (src/include/bender-native-inline.h, test/native-inline-helpers.ben):
#  1. the fixture's loops become executors whose code uses the borrowed-view
#     poll, the inline array/buffer stores and the inline buffer read;
#  2. the --native image prints exactly the interpreter's output: stored
#     values of every kind (immediates skip the barrier call, heap values
#     keep it), growth/error/fallback stores, buffer reads, a closure env read,
#     collections after heap stores into an aged array, and an ev quantum
#     interleaving that depends on every poll the executors charge;
#  3. the same with every quantum expiry leaving the executor
#     (BENDER_QUANTUM_REFILL=0) and under the heap and GC verifiers.
# Barrier-call counts per store are pinned by test-native-diff (native-puti).
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-inline-helpers-XXXXXXXX")
echo "native inline helpers evidence: $root"
cp test/native-inline-helpers.ben "$root/h.ben"
BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot "$root/h.ben" --native \
    --no-auto-pgo --no-jit -c -o "$root/h" >"$root/build.log" 2>&1
for name in num-loop fill-loop mixed-loop buf-loop edge-store read-loop; do
    grep -q "^[0-9]* $name\$" "$root/h-native/native-executors.txt" ||
        { echo "no executor for $name" >&2; exit 1; }
done
for needle in 'bender_native_poll_cached(&nxpc_' 'bender_native_array_put_inline' \
              'bender_native_buffer_put_inline' 'bender_native_set_pc_inline' \
              'BENDER_BUFFER) && nxargc_ == 1'; do
    grep -qF "$needle" "$root/h-native/native.c" ||
        { echo "generated code lacks $needle" >&2; exit 1; }
done
BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot "$root/h.ben" --native \
    --no-auto-pgo --no-jit -o "$root/h" >"$root/link.log" 2>&1
BENDER_NO_PROFILE=1 ./build/bender test/native-inline-helpers.ben >"$root/interp.out" </dev/null
grep -q '^quantum ' "$root/interp.out" || { echo "fixture printed no quantum line" >&2; exit 1; }
run() {
    label=$1; shift
    env BENDER_NO_PROFILE=1 BENDER_JIT=off "$@" "$root/h" >"$root/$label.out" 2>"$root/$label.err" </dev/null
    cmp "$root/$label.out" "$root/interp.out" ||
        { echo "native output differs from the interpreter ($label)" >&2; exit 1; }
}
run native
run norefill BENDER_QUANTUM_REFILL=0
run verify BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
echo "PASS native inline helpers: polls, stores, reads and GC match the interpreter"

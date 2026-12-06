#!/bin/sh
# AI-authored gate for the --native regression fixes (native-regression fix):
#  1. the Tier-B region-entry cost model (tools/native-entry-admit.ben);
#  2. callgraph analysis of a unit whose top-level macro blocks (for/each)
#     precede the definitions later closures capture: the analysed thunk
#     must match mkimage's (unspliced) so descriptors register, and a reused
#     upvalue slot must resolve to its latest binding;
#  3. output parity of the native image with the interpreter.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-entry-cost-XXXXXXXX")
echo "native entry cost evidence: $root"
BENDER_NO_PROFILE=1 ./build/bender test/native-entry-admit-test.ben
cp test/native-unit-slots.ben "$root/slots.ben"
BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot "$root/slots.ben" --native \
    --no-auto-pgo --no-jit -o "$root/slots" >"$root/build.log" 2>&1
# The call of `helper` inside `mix` resolves to its definition, not to the
# each-loop variable that held the same thunk slot earlier.
grep -q '^calls 2 1$' "$root/build.log"
if grep -q '^extern 2 v$' "$root/build.log"; then
    echo "slot reuse resolved to a stale binding" >&2; exit 1
fi
grep -q '^native-executor 3 main' "$root/build.log"
BENDER_NO_PROFILE=1 BENDER_JIT=off "$root/slots" >"$root/native.out" 2>"$root/native.err"
BENDER_NO_PROFILE=1 ./build/bender test/native-unit-slots.ben >"$root/interp.out"
if grep -q 'registration refused' "$root/native.err"; then
    echo "executor descriptor did not match the image bytecode:" >&2
    cat "$root/native.err" >&2; exit 1
fi
cmp "$root/native.out" "$root/interp.out"
echo "PASS native entry cost model, unit slot analysis and output parity"

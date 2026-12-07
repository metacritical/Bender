#!/bin/sh
# AI-authored gate for Phase 3h step 6: direct native-to-native call edges
# (src/core/native_call_edge.c, tools/native-call-edge.ben,
# test/native-call-edges.ben).
#  1. every statically resolved executor->executor call site of the fixture
#     carries a direct-edge attempt, one per reported continuation edge;
#  2. the image prints exactly the interpreter's output: results, errors
#     raised inside callees with every frame (name@pc), a stack overflow
#     across recursive edges, breakpoint stops and single steps inside a
#     callee, redefinition and a mid-run callee swap, and an ev interleaving
#     that depends on every poll the edges charge;
#  3. the same under BENDER_QUANTUM_REFILL=0, the GC verifiers, the
#     forced-deoptimization differential, with direct edges off (trampoline
#     chaining) and with continuation off (every call through the VM);
#  4. a telemetry build shows edges were taken and returned natively.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
: "${CC:=cc}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-call-edges-XXXXXXXX")
echo "native call edges evidence: $root"
fx=native-call-edges
cp "test/$fx.ben" "$root/$fx.ben"
BENDER_NO_PROFILE=1 ./build/bender "test/$fx.ben" >"$root/$fx.interp" </dev/null
grep -q '^quantum ' "$root/$fx.interp" || { echo "fixture printed no quantum line" >&2; exit 1; }
grep -q '^overflow error stack overflow ' "$root/$fx.interp" ||
    { echo "fixture did not overflow the fiber stack" >&2; exit 1; }
grep -q '^limit [0-9]* error stack overflow c2@' "$root/$fx.interp" ||
    { echo "fixture did not overflow at an edge" >&2; exit 1; }
BENDER_NO_PROFILE=1 ./build/bender --aot "$root/$fx.ben" --native \
    --no-auto-pgo --no-jit -c -o "$root/$fx" >"$root/$fx.build.log" 2>&1
gen="$root/$fx-native"
edges=$(wc -l < "$gen/native-continuations.txt" | tr -d ' ')
sites=$(grep -c 'bender_native_edge_call(f' "$gen/native.c" || true)
echo "direct edges: continuations=$edges sites=$sites"
[ "$edges" -ge 6 ] || { echo "too few continuation edges selected" >&2; exit 1; }
[ "$edges" = "$sites" ] || { echo "edge sites differ from selected edges" >&2; exit 1; }
for pair in "rows fill-row" "c3 c2" "c2 c1" "div-rows div-row" "div-top div-rows" \
            "box-rows boxes"; do
    caller=${pair% *}
    id=$(sed -n "s/^\([0-9]*\) $caller\$/\1/p" "$gen/native-executors.txt")
    [ -n "$id" ] || { echo "no executor for $caller" >&2; exit 1; }
    grep -q "^native-continuation $id " "$gen/native-continuations.txt" ||
        { echo "no direct edge from $caller" >&2; exit 1; }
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
run nodirect BENDER_NATIVE_NO_DIRECT_EDGE=1
run nocont BENDER_NATIVE_NO_CONTINUATION=1
BENDER_NO_PROFILE=1 ./build/bender --aot "$root/$fx.ben" --native --native-telemetry \
    --no-auto-pgo --no-jit -o "$root/$fx.tel" >"$root/$fx.tel.log" 2>&1
BENDER_NO_PROFILE=1 BENDER_JIT=off "$root/$fx.tel" >"$root/$fx.tel.out" 2>"$root/$fx.tel.err" </dev/null
cmp "$root/$fx.tel.out" "$root/$fx.interp" ||
    { echo "telemetry build output differs from the interpreter" >&2; exit 1; }
stats=$(grep '^edge-stats ' "$root/$fx.tel.err" || true)
echo "$stats"
conts=$(echo "$stats" | sed -n 's/.*continuations=\([0-9]*\).*/\1/p')
rets=$(echo "$stats" | sed -n 's/.*native-returns=\([0-9]*\).*/\1/p')
[ -n "$conts" ] && [ "$conts" -gt 1000 ] || { echo "direct edges were not taken" >&2; exit 1; }
[ -n "$rets" ] && [ "$rets" -gt 1000 ] || { echo "callees did not return natively" >&2; exit 1; }
echo "PASS native call edges: direct executor calls match the interpreter"

#!/bin/sh
# AI-authored gate for Phase 3g (NaN exactness): two quiet NaNs with
# different signs and payloads through + - * / give the first operand's NaN
# in the interpreter and in --native code, and x / -1, x * -1, (- x) keep a
# NaN's sign (no folding into a negation). For each fixture:
#  1. the interpreter's result bits equal the checked-in .expected file
#     (the first-operand rule of AArch64 FADD/FMUL and x86 SSE/AVX; the
#     fixtures use quiet NaNs only). A NaN an invalid operation creates
#     (0 * inf, inf - inf) is the target's default NaN, 7ff8000000000000 on
#     AArch64 and fff8000000000000 on x86, so it is compared as "dnan";
#     no input NaN has an empty payload;
#  2. the --native image, built with the same C compiler ($CC), prints
#     exactly the interpreter's bits;
#  3. the image really contains the pinned native code (Tier-B executor
#     NXH_FADD/NXH_FMUL sites; Tier-A NXH_FADD/FSUB/FDIV, NXTA_K(-1), and
#     exact INFINITY / (-0.0) literals) and every executor registers.
# The typed fixture also feeds constants through slots, first operands,
# mixed long/double arithmetic and inlined constant arguments.
set -eu
dnan() { awk '{ for (i = 1; i <= NF; i++) if ($i == "7ff8000000000000" || $i == "fff8000000000000") $i = "dnan"; print }' "$1"; }
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-nan-order-XXXXXXXX")
echo "native NaN order evidence: $root"
for fx in native-nan-order native-nan-order-typed; do
    cp "test/$fx.ben" "$root/$fx.ben"
    BENDER_NO_PROFILE=1 ./build/bender "test/$fx.ben" >"$root/$fx.interp"
    dnan "$root/$fx.interp" >"$root/$fx.interp.dnan"
    cmp "$root/$fx.interp.dnan" "test/$fx.expected" ||
        { echo "$fx: interpreter NaN bits differ from test/$fx.expected" >&2; exit 1; }
    BENDER_NO_PROFILE=1 ./build/bender --aot "$root/$fx.ben" --native \
        --no-auto-pgo --no-jit -o "$root/$fx" >"$root/$fx.build.log" 2>&1
    BENDER_NO_PROFILE=1 BENDER_JIT=off "$root/$fx" >"$root/$fx.native" 2>"$root/$fx.err"
    if grep -q 'registration refused' "$root/$fx.err"; then
        echo "$fx: an executor descriptor did not register:" >&2
        cat "$root/$fx.err" >&2; exit 1
    fi
    cmp "$root/$fx.native" "$root/$fx.interp" ||
        { echo "$fx: --native NaN bits differ from the interpreter" >&2; exit 1; }
done
c="$root/native-nan-order-native/native.c"
grep -q '^[0-9]* pair-loop$' "$root/native-nan-order-native/native-executors.txt" ||
    { echo "no executor emitted for pair-loop" >&2; exit 1; }
grep -q 'bender_wrap_number(NXH_FADD(nxa1_, nxa2_))' "$c" ||
    { echo "no pinned Tier-B add emitted" >&2; exit 1; }
grep -q 'bender_wrap_number(NXH_FMUL(nxa1_, nxa2_))' "$c" ||
    { echo "no pinned Tier-B multiply emitted" >&2; exit 1; }
t="$root/native-nan-order-typed-native/native.c"
grep -q '= NXH_FADD(p0, p1);' "$t" || { echo "no pinned Tier-A add emitted" >&2; exit 1; }
grep -q '/ NXTA_K(-1);' "$t" || { echo "no opaque Tier-A divide by -1 emitted" >&2; exit 1; }
grep -q '\* NXTA_K(-1);' "$t" || { echo "no opaque Tier-A multiply by -1 emitted" >&2; exit 1; }
grep -q 'NXH_FDIV(' "$t" || { echo "no pinned Tier-A divide emitted" >&2; exit 1; }
grep -q 'NXH_FSUB(' "$t" || { echo "no pinned Tier-A subtract emitted" >&2; exit 1; }
grep -q '= INFINITY;' "$t" || { echo "no Tier-A infinity literal emitted" >&2; exit 1; }
grep -q '= (-0.0);' "$t" || { echo "no Tier-A -0.0 literal emitted" >&2; exit 1; }
echo "PASS native NaN operand order and sign, interpreter parity"

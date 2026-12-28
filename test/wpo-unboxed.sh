#!/bin/sh
# AI-authored Stage 1 gate. From the checkout root on a native-executor host
# with a C compiler: make test-wpo-unboxed
set -eu

root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-unboxed.XXXXXXXX")
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO unboxed artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

fixture=test/suite-wpo-unboxed.ben
unset BENDER_WPO_UNBOXED BENDER_NATIVE_FORCE_DEOPT BENDER_WPO_TEST_FTZ
export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_QUANTUM_REFILL=0
export BENDER_TOOLS="$PWD/tools"
export BENDER_NATIVE_S1A=0 BENDER_NATIVE_S4=0 BENDER_NATIVE_CONT_STATIC=0
export BENDER_NATIVE_MAIN_REGION=0 BENDER_NATIVE_PRIVATE_CALLS=0
export BENDER_NATIVE_SCALAR_STRIPS=1 BENDER_NATIVE_LOOP_STRIP=1

fail() {
    echo "$*" >&2
    exit 1
}

compile() (
    mode=$1
    shift
    mkdir -p "$root/$mode"
    image="$root/$mode/image"
    case "$mode" in
        unset) ;;
        off) export BENDER_WPO_UNBOXED=0 ;;
        *) export BENDER_WPO_UNBOXED=1 ;;
    esac
    BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot "$fixture" --native \
        --no-auto-pgo --no-jit -o "$image" "$@" >"$image.build.log" 2>&1 </dev/null || {
        cat "$image.build.log" >&2
        fail "AOT build failed: $mode"
    }
)

compile unset -c
compile off
compile on --ldflags '-DBENDER_WPO_UNBOXED_PROBE'
fp_object=
case "$(uname -sm)" in
    'Darwin arm64'|'Darwin x86_64'|'Linux aarch64'|'Linux x86_64')
        fp_object="$root/unboxed-fp.o"
        ${CC:-cc} -std=c99 -c test/wpo-unboxed-fp.c -o "$fp_object"
        ;;
esac
compile boxed --ldflags "-DBENDER_WPO_UNBOXED_PROBE -DBENDER_NATIVE_LOOP_STRIPS=0 $fp_object"

diff -r "$root/unset/image-native" "$root/off/image-native"
# Canonicalize only the process-dependent list of registry names.
for mode in unset off; do
    source="$root/$mode/image.c"
    awk -v registry="$source.registry" '
        $0 == "static const char *bender_aot_names[] = {" { listing = 1; print; next }
        $0 == "};" { listing = 0 }
        listing { print > registry; next }
        { print }
    ' "$source" >"$source.body"
    sort "$source.registry" >"$source.registry.sorted"
done
cmp "$root/unset/image.c.body" "$root/off/image.c.body"
cmp "$root/unset/image.c.registry.sorted" "$root/off/image.c.registry.sorted"
if grep -qF 'nx_wpo_unboxed_' "$root/off/image-native/native.c"; then
    fail "disabled mode emitted an unboxed helper"
fi

gen="$root/on/image-native"
leaf=$(awk '$2 == "wpo-unboxed-leaf" {print $1}' "$gen/native-executors.txt")
[ -n "$leaf" ] || fail "leaf descriptor missing"
name="nx_wpo_unboxed_$leaf"
c="$gen/native.c"
[ "$(grep -Fc "static double $name(double v0, double v1)" "$c")" -eq 1 ] ||
    fail "expected exactly one shared double-to-double implementation"
[ "$(grep -Fc "double nxur_ = $name(" "$c")" -eq 3 ] ||
    fail "expected three boxed caller sites sharing $name"
[ "$(grep -Fc "double nxls_ur_ = $name(nxls_d" "$c")" -ge 3 ] ||
    fail "expected three strip caller sites passing raw double locals to $name"
grep -qF "$name(nxls_d3_, nxls_d1_)" "$c" || fail "strip did not feed a result into the next call"
grep -qF 'bender_native_inline_ok(f, callee, code, argc) && !bender_native_gc_due()' "$c"
grep -qF 'bender_native_view_room(&nxls_view_, nxls_done_ + 1)' "$c"
grep -qF 'nx_wpo_finite(nxls_ur_)' "$c" || fail "strip result guard missing"
grep -qF 'nx_wpo_finite(nxur_)' "$c" || fail "boxed result guard missing"
grep -qF 'nx_wpo_finite(nxuc_r' "$c" || fail "chain result guard missing"

chain_name() {
    id=$(awk -v name="$1" '$2 == name {print $1}' "$gen/native-executors.txt")
    [ -n "$id" ] || fail "$1 descriptor missing"
    printf 'nx_wpo_unboxed_%s' "$id"
}
chain_source() {
    awk -v head="double nxur_ = $1(" '
        index($0, head) { body=1 }
        body { print }
        body && /^      goto L[0-9]+;$/ { exit }
    ' "$c"
}
chain_add=$(chain_name wpo-chain-add)
chain_mul=$(chain_name wpo-chain-mul)
chain_finish=$(chain_name wpo-chain-finish)
chain_c="$root/chain.c"
chain_source "$chain_add" >"$chain_c"
grep -qF "= $chain_mul(nxur_, " "$chain_c" || fail "plain call did not consume a raw result"
grep -Eq "= $chain_finish\\(nxuc_r[0-9]+_\\)" "$chain_c" || fail "fused call did not consume a raw result"
arith_head=$(chain_name wpo-arith-head)
arith_middle=$(chain_name wpo-arith-middle)
arith_finish=$(chain_name wpo-arith-finish)
arith_c="$root/arith.c"
chain_source "$arith_head" >"$arith_c"
grep -Eq '= NXUC_MUL\(nxur_, nxuc_in[0-9]+_1_\)' "$arith_c" || fail "arithmetic did not consume a raw call result"
grep -Eq '= NXUC_SUB\(nxuc_m[0-9]+_, nxuc_in[0-9]+_1_\)' "$arith_c" || fail "subtraction did not consume a raw product"
grep -Eq '= NXUC_DIV\(nxuc_m[0-9]+_, nxuc_in[0-9]+_1_\)' "$arith_c" || fail "division did not consume a raw difference"
grep -Eq "= $arith_middle\\(nxuc_m[0-9]+_, " "$arith_c" || fail "plain call did not consume raw arithmetic"
grep -Eq '= NXUC_MUL\(nxuc_r[0-9]+_, -2\.0\)' "$arith_c" || fail "immediate multiply did not consume a raw call result"
grep -Eq "= $arith_finish\\(nxuc_m[0-9]+_\\)" "$arith_c" || fail "fused call did not consume raw arithmetic"
grep -F 'nx_wpo_chain_fp_ok() && bender_native_poll_room(1)' "$c" >/dev/null || fail "chain FP guard missing"
wide_head=$(chain_name wpo-wide-head)
wide_side=$(chain_name wpo-wide-side)
wide_combine=$(chain_name wpo-wide-combine)
wide_c="$root/wide.c"
chain_source "$wide_head" >"$wide_c"
grep -Eq "= $wide_side\\(bender_unwrap_number\\(s\\[[0-9]+\\]\\)\\)" "$wide_c" ||
    fail "independent fused call did not use a guarded boxed source"
grep -Eq '= NXUC_ADD\(nxur_, nxuc_r[0-9]+_' "$wide_c" || fail "raw call results did not meet"
grep -Eq "= $wide_combine\\(nxuc_m[0-9]+_, nxuc_in[0-9]+_1_, nxur_\\)" "$wide_c" ||
    fail "call did not consume raw arithmetic, a checked input, and the original result"
grep -Eq '= NXUC_SUB\(nxuc_r[0-9]+_, nxuc_in[0-9]+_1_\)' "$wide_c" ||
    fail "trailing arithmetic did not consume a raw call result"
for source in "$chain_c" "$arith_c" "$wide_c"; do
    awk '
        /WPO raw numeric call chain/ { seen=1 }
        seen && /^      if .* \{$/ { recovery=1 }
        recovery && /^      }$/ { recovery=0 }
        !recovery && /f->data\[f->stacktop\+\+\]/ { exit 1 }
        !recovery && linked < 2 && /s\[[0-9]+\] = bender_wrap_number\(nx/ { exit 1 }
        /NX_WPO_UNBOXED_CHAIN_HIT\(0\)/ { linked++ }
        END { if (!seen || linked != 2) exit 1 }
    ' "$source" || fail "raw values were published on the success path: $source"
done
grep -qF 'goto leaf_' "$c" || fail "missing native predicate branch"
cases='mask mixed-truth predicate predicate-chain success refuse resume gc interrupt branch chain chain-recovery chain-interrupt arithmetic arithmetic-recovery arithmetic-interrupt wide-chain wide-recovery'
for case_name in $cases; do
    ./build/bender --no-jit "$fixture" "$case_name" >"$root/$case_name.vm.out" \
        2>"$root/$case_name.vm.err" </dev/null
done

run() {
    mode=$1 label=$2 case_name=$3
    shift 3
    env "$@" "$root/$mode/image" "$case_name" >"$root/$label.$case_name.out" \
        2>"$root/$label.$case_name.err" </dev/null
    if grep -q 'registration refused' "$root/$label.$case_name.err"; then
        fail "native executor registration failed: $label/$case_name"
    fi
    sed '/^wpo-unboxed /d' "$root/$label.$case_name.err" >"$root/program.err"
    diff -u "$root/$case_name.vm.out" "$root/$label.$case_name.out"
    diff -u "$root/$case_name.vm.err" "$root/program.err"
}

for case_name in $cases; do
    run off disabled "$case_name"
    run on native "$case_name"
    run boxed boxed "$case_name"
    run on forced "$case_name" BENDER_NATIVE_FORCE_DEOPT=1
    grep -qx 'wpo-unboxed boxed=0 strip=0' "$root/forced.$case_name.err"
    if grep -Eq '^wpo-unboxed (linked|arithmetic)=' "$root/forced.$case_name.err"; then
        fail "forced deopt executed a chain"
    fi
done
run on verified gc BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
run on verified branch BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
run on verified mixed-truth BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
run on verified predicate BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
grep -Eq '^wpo-unboxed boxed=(79|80) strip=0$' "$root/boxed.predicate.err"
grep -Eq '^wpo-unboxed boxed=[0-9]+ strip=[1-9][0-9]*$' "$root/native.predicate.err"
grep -qF 'int nxls_ur_ = nx_wpo_unboxed_' "$c"
grep -Eq '^wpo-unboxed linked=(29|30) recovered=15$' "$root/boxed.predicate-chain.err"
run boxed verified predicate-chain BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
grep -Eq '^wpo-unboxed boxed=(33|34) strip=0$' "$root/boxed.mixed-truth.err"
run boxed verified chain-recovery BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
run boxed verified arithmetic-recovery BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
run boxed verified wide-recovery BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
if [ -n "$fp_object" ]; then
    # All operands in the interrupt case are exact normals. The live flush
    # control alone must make the arithmetic chain decline.
    run boxed nondefault arithmetic-interrupt BENDER_WPO_TEST_FTZ=1
    grep -qx 'wpo-unboxed fp-test=flush-to-zero' "$root/nondefault.arithmetic-interrupt.err"
    if grep -q '^wpo-unboxed arithmetic=' "$root/nondefault.arithmetic-interrupt.err"; then
        fail "arithmetic chain ran with flush-to-zero enabled"
    fi
fi
# A cold entry can cross the GC threshold before its first numeric call.
# Keep the raw handoff counts exact below.
grep -Eq '^wpo-unboxed boxed=(29|30) strip=0$' "$root/boxed.branch.err"
grep -Eq '^wpo-unboxed boxed=(23|24) strip=0$' "$root/boxed.mask.err"
grep -Eq '^wpo-unboxed boxed=(125|126) strip=0$' "$root/boxed.success.err"
grep -Eq '^wpo-unboxed boxed=[12] strip=0$' "$root/boxed.resume.err"
grep -qx 'wpo-unboxed linked=40 recovered=0' "$root/boxed.success.err"
grep -Eq '^wpo-unboxed linked=0 recovered=[12]$' "$root/boxed.resume.err"
grep -qx 'wpo-unboxed linked=20 recovered=0' "$root/boxed.chain.err"
grep -Eq '^wpo-unboxed linked=[1-9][0-9]* recovered=[1-9][0-9]*$' "$root/boxed.chain-recovery.err"
grep -Eq '^wpo-unboxed linked=[1-9][0-9]* recovered=[1-9][0-9]*$' "$root/boxed.chain-interrupt.err"
case "$(uname -m)" in
    arm64|aarch64|x86_64)
        # A cold head call can refuse and retry in the boxed executor if
        # collection is due. Every hot iteration executes four arithmetic
        # opcodes and links both subsequent calls.
        grep -Eq '^wpo-unboxed linked=(24|26) recovered=0$' "$root/boxed.arithmetic.err"
        grep -Eq '^wpo-unboxed arithmetic=(48|52)$' "$root/boxed.arithmetic.err"
        # At least 19 hot normal iterations carry both later calls and all
        # three arithmetic instructions. Exceptional suffixes recover.
        grep -Eq '^wpo-unboxed linked=(3[8-9]|4[0-8]) recovered=[1-9][0-9]*$' "$root/boxed.wide-chain.err"
        grep -Eq '^wpo-unboxed arithmetic=(5[7-9]|6[0-9]|70)$' "$root/boxed.wide-chain.err"
        for name in arithmetic-recovery arithmetic-interrupt wide-recovery; do
            grep -Eq '^wpo-unboxed linked=[1-9][0-9]* recovered=[1-9][0-9]*$' "$root/boxed.$name.err"
            grep -Eq '^wpo-unboxed arithmetic=[1-9][0-9]*$' "$root/boxed.$name.err"
        done
        ;;
esac
grep -qx 'wpo-unboxed boxed=0 strip=0' "$root/native.refuse.err"
grep -qx 'wpo-unboxed boxed=0 strip=0' "$root/boxed.refuse.err"
case "$(uname -m)" in
    arm64|aarch64)
        grep -Eq '^wpo-unboxed boxed=0 strip=(125|126)$' "$root/native.success.err"
        grep -Eq '^wpo-unboxed boxed=0 strip=[12]$' "$root/native.resume.err"
        ;;
    *)
        grep -Eq '^wpo-unboxed boxed=(125|126) strip=0$' "$root/native.success.err"
        grep -Eq '^wpo-unboxed boxed=[12] strip=0$' "$root/native.resume.err"
        ;;
esac
grep -q '^interrupt [1-9][0-9]*$' "$root/native.interrupt.out"
cat "$root/native.success.err" "$root/boxed.success.err"
echo "WPO unboxed: shared helpers, raw arithmetic across calls, exact VM differential, and disabled artifacts identical"

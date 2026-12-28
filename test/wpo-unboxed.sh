#!/bin/sh
# AI-authored Phase 6A gate. From the checkout root on a native-executor host
# with a C compiler: make -j4 all && sh test/wpo-unboxed.sh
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
unset BENDER_WPO_UNBOXED BENDER_NATIVE_FORCE_DEOPT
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
compile boxed --ldflags '-DBENDER_WPO_UNBOXED_PROBE -DBENDER_NATIVE_LOOP_STRIPS=0'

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

grep -qF 'goto leaf_' "$c" || fail "missing native predicate branch"
for case_name in success refuse resume gc interrupt branch; do
    ./build/bender --no-jit "$fixture" "$case_name" >"$root/$case_name.vm.out" \
        2>"$root/$case_name.vm.err" </dev/null
done

run() {
    mode=$1 label=$2 case_name=$3
    shift 3
    env "$@" "$root/$mode/image" "$case_name" >"$root/$label.$case_name.out" \
        2>"$root/$label.$case_name.err" </dev/null
    sed '/^wpo-unboxed boxed=/d' "$root/$label.$case_name.err" >"$root/program.err"
    diff -u "$root/$case_name.vm.out" "$root/$label.$case_name.out"
    diff -u "$root/$case_name.vm.err" "$root/program.err"
}

for case_name in success refuse resume gc interrupt branch; do
    run off disabled "$case_name"
    run on native "$case_name"
    run boxed boxed "$case_name"
    run on forced "$case_name" BENDER_NATIVE_FORCE_DEOPT=1
    grep -qx 'wpo-unboxed boxed=0 strip=0' "$root/forced.$case_name.err"
done
run on verified gc BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
run on verified branch BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
grep -qx 'wpo-unboxed boxed=30 strip=0' "$root/boxed.branch.err"
grep -qx 'wpo-unboxed boxed=126 strip=0' "$root/boxed.success.err"
grep -qx 'wpo-unboxed boxed=1 strip=0' "$root/boxed.resume.err"
grep -qx 'wpo-unboxed boxed=0 strip=0' "$root/native.refuse.err"
grep -qx 'wpo-unboxed boxed=0 strip=0' "$root/boxed.refuse.err"
case "$(uname -m)" in
    arm64|aarch64)
        grep -qx 'wpo-unboxed boxed=0 strip=126' "$root/native.success.err"
        grep -qx 'wpo-unboxed boxed=0 strip=1' "$root/native.resume.err"
        ;;
    *)
        grep -qx 'wpo-unboxed boxed=126 strip=0' "$root/native.success.err"
        grep -qx 'wpo-unboxed boxed=1 strip=0' "$root/native.resume.err"
        ;;
esac
grep -q '^interrupt [1-9][0-9]*$' "$root/native.interrupt.out"
cat "$root/native.success.err" "$root/boxed.success.err"
echo "WPO unboxed: one shared helper, exact VM differential, and disabled artifacts identical"

#!/bin/sh
# AI-authored Phase 5A gate. From the checkout root on a native-executor host
# with a C compiler: make -j4 all && sh test/wpo-direct.sh
set -eu

root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-direct.XXXXXXXX")
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO direct closure artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

fixture=test/suite-wpo-direct.ben
unset BENDER_WPO_DIRECT BENDER_WPO_DIRECT_STATS BENDER_NATIVE_FORCE_DEOPT
unset BENDER_NATIVE_NO_CONTINUATION BENDER_NATIVE_NO_DIRECT_EDGE
unset BENDER_CODEGEN_LEGACY
export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_QUANTUM_REFILL=0
export BENDER_CODEGEN_SUPEROPS=1 BENDER_CODEGEN_COALESCE=1 BENDER_SCHED_FAIRTICK=0
export BENDER_TOOLS="$PWD/tools"

compile() (
    mode=$1
    shift
    image="$root/$mode/image"
    mkdir -p "$root/$mode"
    if [ "$mode" = production ]; then
        set -- build "$fixture" --production --no-pgo --no-incremental "$@"
    else
        export BENDER_NATIVE_KNOWN_CALL=0 BENDER_NATIVE_CONT_STATIC=0
        export BENDER_NATIVE_PRIVATE_CALLS=0 BENDER_NATIVE_MAIN_REGION=0
        export BENDER_NATIVE_S1A=0 BENDER_NATIVE_S4=0 BENDER_NATIVE_SCALAR_STRIPS=0
        case "$mode" in
            off|off-static) export BENDER_WPO_DIRECT=0 ;;
            on|on-static) export BENDER_WPO_DIRECT=1 ;;
        esac
        case "$mode" in
            *-static) export BENDER_NATIVE_CONT_STATIC=1 ;;
        esac
        set -- --aot "$fixture" --native --no-auto-pgo "$@"
    fi
    BENDER_NATIVE_EXECUTORS=1 \
        ./build/bender "$@" --no-jit -o "$image" >"$image.build.log" 2>&1 </dev/null || {
        cat "$image.build.log" >&2
        exit 1
    }
)

BENDER_NATIVE_EXECUTORS=0 ./build/bender --no-jit "$fixture" \
    >"$root/vm.out" 2>"$root/vm.err" </dev/null
grep -q '^interrupt-rebind [1-9][0-9]* [1-9][0-9]*$' "$root/vm.out"
grep -q '^unary-interrupt-rebind [1-9][0-9]*$' "$root/vm.out"

compile unset -c
compile off
compile on
diff -r "$root/unset/image-native" "$root/off/image-native"
# Normalize only the launcher's process-dependent registry name order.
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

gen="$root/on/image-native"
leaf=$(awk '$2 == "wpo-direct-leaf" && NF == 2 {print $1}' "$gen/native-executors.txt")
[ -n "$leaf" ]
test ! -s "$gen/native-continuations.txt"
grep -q "native-executor $leaf wpo-direct-leaf light" "$root/on/image.build.log"
grep -qF '/* WPO direct lexical closure */' "$gen/native.c"
grep -qF "nxlexdef_->native_code == &nx_${leaf}_code" "$gen/native.c"
grep -qF 'bender_native_try_attach(nxlexdef_)' "$gen/native.c"
grep -qF 'bender_native_edge_call(f, nxcallee_, nxargc_' "$gen/native.c"
if grep -qF '/* WPO direct lexical closure */' "$root/off/image-native/native.c"; then
    echo "disabled mode emitted a lexical closure guard" >&2
    exit 1
fi

check_fused_guards() (
    gen="$root/$1/image-native"
    leaf=$(awk '$2 == "wpo-direct-unary-leaf" && NF == 2 {print $1}' "$gen/native-executors.txt")
    [ -n "$leaf" ]
    # Require one edge for each fused argument shape, all guarded by this
    # descriptor. A plain CALL cannot pass by guarding the same closure.
    awk -v guard="nxlexdef_->native_code == &nx_${leaf}_code" '
        /int32_t nxargc_ = f->stacktop - f->stackstart/ { arg = "" }
        /Bender nxargv_\[1\]/ { arg = $0 }
        index($0, guard) {
            slot += arg ~ /nxargv_\[0\] = s\[/
            imm += arg ~ /nxargv_\[0\] = bender_wrap_integer\(7\)/
            constant += arg ~ /nxargv_\[0\] = d->constants\[/
            guards++
        }
        END { exit !(guards == 3 && slot == 1 && imm == 1 && constant == 1) }
    ' "$gen/native.c"
)
check_fused_guards on

run() {
    mode=$1 label=$2
    shift 2
    env BENDER_WPO_DIRECT_STATS=1 "$@" "$root/$mode/image" \
        >"$root/$label.out" 2>"$root/$label.err" </dev/null || {
        cat "$root/$label.err" >&2
        exit 1
    }
    sed '/^wpo-direct /d' "$root/$label.err" >"$root/$label.program.err"
    diff -u "$root/vm.out" "$root/$label.out"
    diff -u "$root/vm.err" "$root/$label.program.err"
}

run off disabled
run on native
run on refused BENDER_NATIVE_NO_CONTINUATION=1
run on trampoline BENDER_NATIVE_NO_DIRECT_EDGE=1
run on verify BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
compile production
check_fused_guards production
run production production

for mode in on production; do
    test "$(grep -c 'WPO guarded closure join' "$root/$mode/image-native/native.c")" -eq 3
done
for label in native verify trampoline production; do
    grep -qE '^wpo-direct join 20 [1-9][0-9]+$' "$root/$label.err"
    grep -qE '^wpo-direct join-miss 0 [0-9]+$' "$root/$label.err"
    grep -qE '^wpo-direct open-join 11 [1-9][0-9]+$' "$root/$label.err"
    grep -qE '^wpo-direct open-miss 0 [0-9]+$' "$root/$label.err"
done

for label in native verify trampoline; do
    grep -qE '^wpo-direct hit 46 [1-9][0-9]+$' "$root/$label.err"
    grep -qE '^wpo-direct same-definition 23 [1-9][0-9]+$' "$root/$label.err"
    grep -qE '^wpo-direct gc 34 [1-9][0-9]+$' "$root/$label.err"
    grep -qE '^wpo-direct unary 66 [1-9][0-9]+$' "$root/$label.err"
    for refusal in miss arity trace; do
        grep -qE "^wpo-direct $refusal 0 [0-9]+$" "$root/$label.err"
    done
done
for label in disabled refused; do
    for case_name in hit same-definition miss arity trace gc unary join join-miss open-join open-miss; do
        grep -qE "^wpo-direct $case_name 0 [0-9]+$" "$root/$label.err"
    done
done
grep -qE '^wpo-direct unary 66 [1-9][0-9]+$' "$root/production.err"
for label in native verify trampoline disabled refused production; do
    grep -qE '^wpo-direct unary-fallback 0 [0-9]+$' "$root/$label.err"
done

# With the normal static continuation ladder present, the new edge still
# handles the first cold call, which the older ladder can only interpret.
compile off-static
compile on-static
run off-static static
run on-static static-direct
grep -qE '^wpo-direct hit 45 [1-9][0-9]+$' "$root/static.err"
grep -qE '^wpo-direct hit 46 [1-9][0-9]+$' "$root/static-direct.err"

cat "$root/native.err"
echo 'WPO direct: native closure calls, guarded fallback, GC and interrupt parity; disabled AOT artifacts identical'

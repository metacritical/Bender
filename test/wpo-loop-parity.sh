#!/bin/sh
# AI-authored Phase 4 gate. From the checkout root on an AArch64 native-strip
# host with Clang or GCC: make -j4 all && sh test/wpo-loop-parity.sh
# Set BENDER_AOT_TEST_ROOT to an existing directory to keep passing artifacts.
set -eu

root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-loop-parity.XXXXXXXX")
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO loop parity artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

fixture=test/fixtures/wpo-loop-parity.ben
export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_TVEC_STRIP_EXTRA=1
unset BENDER_WPO_TVEC_BOUNDS BENDER_WPO_NEST BENDER_NATIVE_FORCE_DEOPT

fail() {
    echo "$*" >&2
    exit 1
}

compile() (
    mode=$1 image=$2
    shift 2
    case "$mode" in
        unset) ;;
        off) export BENDER_WPO_TVEC_BOUNDS=0 BENDER_WPO_NEST=0 ;;
        bounds) export BENDER_WPO_TVEC_BOUNDS=1 BENDER_WPO_NEST=0 ;;
        nest) export BENDER_WPO_TVEC_BOUNDS=0 BENDER_WPO_NEST=1 ;;
        both) export BENDER_WPO_TVEC_BOUNDS=1 BENDER_WPO_NEST=1 ;;
        *) fail "unknown compiler mode: $mode" ;;
    esac
    mkdir -p "$(dirname "$image")"
    BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_LOOP_STRIP_LOG=1 \
        ./build/bender --aot "$fixture" --native --no-auto-pgo --no-jit -o "$image" \
        "$@" >"$image.build.log" 2>&1 </dev/null || {
        cat "$image.build.log" >&2
        fail "AOT build failed: $mode ($image)"
    }
)

check_strips() {
    for kernel in wpo-read-nest wpo-numeric-nest wpo-fixed-transfer wpo-fixed-store; do
        id=$(awk -v name="$kernel" '$2 == name && NF == 2 {print $1}' \
            "$image-native/native-executors.txt")
        # In a nest prove that the outermost strip ran, even if an inner
        # strip could have run on its own. Only successful inputs count.
        header=$(sed -n "s/^loop-strip $kernel \([0-9][0-9]*\)\.\.[0-9][0-9]* admitted\$/\1/p" \
            "$image.build.log" | sort -n | sed -n '1p')
        [ -n "$id" ] && [ -n "$header" ] ||
            fail "$mode: no native loop strip emitted for $kernel"
        grep -E "^loop-strip-probe nxls_nx_${id}_${header} refused=[0-9]+ exits=[1-9][0-9]* " \
            "$image.success.err" || fail "$mode: native loop strip did not run for $kernel"
    done
}

for cases in success guards; do
    BENDER_NATIVE_EXECUTORS=0 ./build/bender --no-jit "$fixture" "$cases" \
        >"$root/$cases.vm" </dev/null
    test -s "$root/$cases.vm"
done

for mode in off bounds nest both; do
    image="$root/$mode/image"
    fallback="$root/$mode/fallback"
    compile "$mode" "$image" --ldflags '-DBENDER_NATIVE_LOOP_STRIP_PROBE'
    # The runtime deopt switch forces inline guards to fail, but does not
    # disable strips. Compile those out to force the boxed loop path.
    compile "$mode" "$fallback" \
        --ldflags '-DBENDER_NATIVE_LOOP_STRIP_PROBE -DBENDER_NATIVE_LOOP_STRIPS=0'
    for cases in success guards; do
        BENDER_NATIVE_EXECUTORS=1 "$image" "$cases" \
            >"$image.$cases.out" 2>"$image.$cases.err" </dev/null
        BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_FORCE_DEOPT=1 "$fallback" "$cases" \
            >"$fallback.$cases.out" 2>"$fallback.$cases.err" </dev/null
        diff -u "$root/$cases.vm" "$image.$cases.out"
        diff -u "$root/$cases.vm" "$fallback.$cases.out"
        if grep -q '^loop-strip-probe ' "$fallback.$cases.err"; then
            fail "$mode: forced fallback still contains native loop strips"
        fi
    done
    check_strips
    case "$mode" in
        nest|both)
            grep -rFq 'nxls_nest_ready' "$image-native" ||
                fail "$mode: missing nested scalar cache" ;;
        *)
            if grep -rFq 'nxls_nest_ready' "$image-native"; then
                fail "$mode: unexpected nested scalar cache"
            fi ;;
    esac
    case "$mode" in
        bounds|both)
            grep -rFq '/* tvec bounds */' "$image-native" ||
                fail "$mode: missing hoisted typed-vector guard" ;;
        *)
            if grep -rFq '/* tvec bounds */' "$image-native"; then
                fail "$mode: unexpected hoisted typed-vector guard"
            fi ;;
    esac
    echo "$mode: native loop strips and forced fallback match the VM"
done

compile unset "$root/unset/image" -c
diff -r "$root/unset/image-native" "$root/off/image-native"
# The AOT launcher's core registry lists names in process-dependent table
# order. Canonicalize only that list; compare the native artifacts verbatim.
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
echo "Unspecified and explicitly disabled WPO match in native C, metadata and AOT image"

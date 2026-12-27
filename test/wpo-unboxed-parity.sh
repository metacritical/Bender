#!/bin/sh
# AI-authored Phase 6 differential gate. From the checkout root on a host
# with native executors and a C compiler: make -j4 all && sh test/wpo-unboxed-parity.sh
# Set BENDER_AOT_TEST_ROOT to an existing directory to retain passing artifacts.
set -eu

root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-unboxed-parity.XXXXXXXX")
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO unboxed parity artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_SCHED_FAIRTICK=0
export BENDER_TOOLS="$PWD/tools" XDG_CACHE_HOME="$root/vm-cache"
unset BENDER_WPO_UNBOXED BENDER_WPO_RECURSIVE
unset BENDER_WPO_TVEC_BOUNDS BENDER_WPO_NEST BENDER_WPO_DIRECT BENDER_WPO_STATE
unset BENDER_NATIVE_PRIVATE_CALLS BENDER_NATIVE_PRIVATE_PROOF_REUSE
unset BENDER_NATIVE_RECURSIVE BENDER_NATIVE_FORCE_DEOPT BENDER_NATIVE_NO_CONTINUATION
unset BENDER_HEAP_VERIFY BENDER_GC_VERIFY BENDER_QUANTUM_REFILL
mkdir -p "$XDG_CACHE_HOME"

fail() {
    echo "$*" >&2
    exit 1
}

run() (
    output=$1
    shift
    "$@" >"$output.out" 2>"$output.err" </dev/null || {
        cat "$output.err" >&2
        fail "failed: $output"
    }
    if grep -q 'registration refused' "$output.err"; then
        cat "$output.err" >&2
        fail "native executor registration failed: $output"
    fi
)

check_fixture() (
    mode=$1 name=$2
    case "$mode" in
        unset) ;;
        off)       export BENDER_WPO_UNBOXED=0 BENDER_WPO_RECURSIVE=0 ;;
        unboxed)   export BENDER_WPO_UNBOXED=1 BENDER_WPO_RECURSIVE=0 ;;
        recursive) export BENDER_WPO_UNBOXED=0 BENDER_WPO_RECURSIVE=1 ;;
        both)      export BENDER_WPO_UNBOXED=1 BENDER_WPO_RECURSIVE=1 ;;
    esac
    image="$root/$mode/$name"
    fixture="test/fixtures/wpo-unboxed-$name.ben"
    export XDG_CACHE_HOME="$root/$mode/cache"
    mkdir -p "$XDG_CACHE_HOME"

    run "$image.build" env BENDER_NATIVE_EXECUTORS=1 \
        ./build/bender --aot "$fixture" --native --native-telemetry --no-auto-pgo \
        --no-jit -o "$image"
    run "$image.native" "$image" --work-profile "$image.work.json"
    run "$image.verified" env BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 \
        BENDER_QUANTUM_REFILL=0 "$image"
    # Disable identity-guarded paths and continuation-based private calls.
    # Other AOT code may still execute while those calls take their boxed path.
    run "$image.deopt" env BENDER_NATIVE_FORCE_DEOPT=1 \
        BENDER_NATIVE_NO_CONTINUATION=1 "$image" --work-profile "$image.deopt.work.json"
    for lane in native verified deopt; do
        diff -u "$root/$name.vm.out" "$image.$lane.out"
        # Keep program stderr separate from the image's own reporting.
        sed '/^native_init: available [0-9][0-9]* frame executors$/d; /^work-profile: interpreted=/d' \
            "$image.$lane.err" >"$image.$lane.program.err"
        diff -u "$root/$name.vm.err" "$image.$lane.program.err"
    done
    if [ "$name" = shared ]; then
        grep -Eq '"native_ops":[1-9][0-9]*' "$image.work.json" ||
            fail "no native operations: $image.work.json"
    fi
    echo "$mode/$name: VM, native, GC-verified/no-refill, and forced fallback agree"
)

# Only the core registry's iteration order varies between fresh compilations.
# Compare the remaining launcher source, native C and metadata verbatim.
split_launcher() {
    : >"$1.registry"
    awk -v registry="$1.registry" '
        $0 == "static const char *bender_aot_names[] = {" { listing = 1; print; next }
        $0 == "};" { listing = 0 }
        listing { print > registry; next }
        { print }
    ' "$1" >"$1.body"
    sort "$1.registry" >"$1.registry.sorted"
}

for name in shared recursive; do
    fixture="test/fixtures/wpo-unboxed-$name.ben"
    run "$root/$name.vm" env BENDER_NATIVE_EXECUTORS=0 \
        ./build/bender --no-jit "$fixture"
    grep -Fxq "WPO $name parity fixture passed" "$root/$name.vm.out" ||
        fail "VM fixture did not complete: $name"

    for mode in unset off unboxed recursive both; do
        check_fixture "$mode" "$name"
    done
    default="$root/unset/$name"
    disabled="$root/off/$name"
    diff -r "$default-native" "$disabled-native"
    split_launcher "$default.c"
    split_launcher "$disabled.c"
    cmp "$default.c.body" "$disabled.c.body"
    cmp "$default.c.registry.sorted" "$disabled.c.registry.sorted"
done

echo "Unset and explicitly disabled switches emit identical native artifacts and AOT launcher code"

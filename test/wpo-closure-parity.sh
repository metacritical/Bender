#!/bin/sh
# AI-authored Phase 5 differential gate. From the checkout root on a host
# with native executors and a C compiler: make -j4 all && sh test/wpo-closure-parity.sh
# Set BENDER_AOT_TEST_ROOT to an existing directory to retain passing artifacts.
set -eu

root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-closure-parity.XXXXXXXX")
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO closure parity artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_SCHED_FAIRTICK=0
export BENDER_TOOLS="$PWD/tools"
unset BENDER_WPO_TVEC_BOUNDS BENDER_WPO_NEST BENDER_NATIVE_CAPTURED_STATE_LEAF
unset BENDER_WPO_DIRECT BENDER_WPO_STATE BENDER_NATIVE_FORCE_DEOPT
unset BENDER_HEAP_VERIFY BENDER_GC_VERIFY BENDER_QUANTUM_REFILL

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

check_native_ops() (
    profile=$1
    shift
    # Prove this is a native differential even before the two WPO passes are
    # wired up. Phase-specific guard, commit and exit counters are separate.
    for name do
        grep -Eq "\"name\":\"$name\",\"entries\":[1-9][0-9]*,\"ops\":[1-9]" "$profile" ||
            fail "no native operations for $name: $profile"
    done
)

check_fixture() (
    mode=$1 name=$2 fixture=$3
    shift 3
    case "$mode" in
        unset) ;;
        off)    export BENDER_WPO_DIRECT=0 BENDER_WPO_STATE=0 ;;
        direct) export BENDER_WPO_DIRECT=1 BENDER_WPO_STATE=0 ;;
        state)  export BENDER_WPO_DIRECT=0 BENDER_WPO_STATE=1 ;;
        both)   export BENDER_WPO_DIRECT=1 BENDER_WPO_STATE=1 ;;
        *) fail "unknown WPO mode: $mode" ;;
    esac
    image="$root/$mode/$name"
    export XDG_CACHE_HOME="$root/$mode/cache"
    mkdir -p "$XDG_CACHE_HOME"

    run "$image.vm" env BENDER_NATIVE_EXECUTORS=0 \
        ./build/bender --no-jit "$fixture" "$@"
    case "$name" in
        fasta) cmp bench/benchmarksgame/expected/fasta.1000.out "$image.vm.out" ;;
        closure) grep -Fxq 'WPO closure parity fixture passed' "$image.vm.out" ;;
    esac
    if [ "$mode" != unset ]; then
        diff -u "$root/unset/$name.vm.out" "$image.vm.out"
    fi

    run "$image.build" env BENDER_NATIVE_EXECUTORS=1 \
        ./build/bender --aot "$fixture" --native --native-telemetry --no-auto-pgo \
        --no-jit -o "$image"
    run "$image.native" env BENDER_NATIVE_EXECUTORS=1 \
        "$image" --work-profile "$image.work.json" "$@"
    run "$image.verified" env BENDER_NATIVE_EXECUTORS=1 BENDER_HEAP_VERIFY=1 \
        BENDER_GC_VERIFY=1 BENDER_QUANTUM_REFILL=0 "$image" "$@"
    # This runtime hook forces guarded paths to decline; the fixture also
    # exercises natural fallback with rebound callees and arithmetic overloads.
    run "$image.deopt" env BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_FORCE_DEOPT=1 \
        "$image" "$@"
    for lane in native verified deopt; do
        diff -u "$image.vm.out" "$image.$lane.out"
    done
    case "$name" in
        fasta) check_native_ops "$image.work.json" select-char emit-random ;;
        closure) check_native_ops "$image.work.json" wpo-add-many wpo-draw-many ;;
    esac
    echo "$mode/$name: VM, native, GC-verified/no-refill, and forced deopt agree"
)

for mode in unset off direct state both; do
    check_fixture "$mode" fasta bench/benchmarksgame/fasta.ben 1000
    check_fixture "$mode" closure test/fixtures/wpo-closure-parity.ben
done

# The launcher's core registry lists names in process-dependent table order.
# Canonicalize only that list. Compare the native C and metadata verbatim.
split_launcher() {
    awk -v registry="$1.registry" '
        $0 == "static const char *bender_aot_names[] = {" { listing = 1; print; next }
        $0 == "};" { listing = 0 }
        listing { print > registry; next }
        { print }
    ' "$1" >"$1.body"
    sort "$1.registry" >"$1.registry.sorted"
}

for name in fasta closure; do
    default="$root/unset/$name"
    disabled="$root/off/$name"
    diff -r "$default-native" "$disabled-native"
    split_launcher "$default.c"
    split_launcher "$disabled.c"
    cmp "$default.c.body" "$disabled.c.body"
    cmp "$default.c.registry.sorted" "$disabled.c.registry.sorted"
done
echo "Unset and explicitly disabled WPO emit identical native artifacts and AOT launcher code"

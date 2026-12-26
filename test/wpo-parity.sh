#!/bin/sh
# AI-authored phase 0 gate. Run in the checkout providing the runtime.
set -eu
root=$(mktemp -d "${TMPDIR:-/tmp}/wpo-parity.XXXXXXXX")
trap 'rm -rf "$root"' EXIT
export BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_EXECUTORS=1
unset BENDER_NATIVE_FORCE_DEOPT
test "$#" -gt 0 || exit 2
for fixture do
    name=$(basename "$fixture" .ben)
    image="$root/$name"
    ./build/bender --no-jit "$fixture" > "$image.vm"
    test -s "$image.vm"
    ./build/bender --aot "$fixture" --native --native-telemetry --no-auto-pgo \
        --no-jit -o "$image"
    "$image" --work-profile "$image.json" > "$image.native"
    cmp "$image.vm" "$image.native"
    BENDER_NATIVE_FORCE_DEOPT=1 "$image" > "$image.deopt"
    cmp "$image.vm" "$image.deopt"
    case "$name" in
        wpo-vector) functions='wpo-captured-triangle wpo-slot-reuse wpo-shift-add! wpo-halve!' ;;
        wpo-mutation) functions='table-churn table-grow slice-loop push-bytes' ;;
        *) exit 2 ;;
    esac
    for fn in $functions; do
        grep -Em1 '"name":"'"$fn"'","entries":[1-9][0-9]*,"ops":[1-9]' "$image.json" ||
            { echo "no native operations for $fn" >&2; exit 1; }
    done
    echo "$name: VM, native and forced fallback agree"
done

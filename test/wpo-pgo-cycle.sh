#!/bin/sh
# AI-authored Phase 8C gate. From a host-native checkout with a C compiler and
# Python 3: make -j4 all && sh test/wpo-pgo-cycle.sh
set -eu

root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-pgo-cycle.XXXXXXXX")
root=$(cd "$root" && pwd)
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO PGO cycle artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

fail() { echo "WPO PGO cycle: $*" >&2; exit 1; }

unset BENDER_PROFILE BENDER_PROFILE_OUT BENDER_NO_PROFILE BENDER_AUTO_PGO
unset BENDER_AUTO_PGO_ACTIVE BENDER_PROFILE_STATS BENDER_NATIVE_FORCE_DEOPT
export LC_ALL=C BENDER_JIT=off BENDER_QUANTUM_REFILL=0
export BENDER_TOOLS="$PWD/tools" BENDER_NATIVE_EXECUTORS=1
export BENDER_NATIVE_S1A=0 BENDER_NATIVE_S4=0 BENDER_NATIVE_CONT_STATIC=0
export BENDER_NATIVE_MAIN_REGION=0 BENDER_NATIVE_PRIVATE_CALLS=0
export BENDER_WPO_RECURSIVE=0 BENDER_WPO_UNBOXED=0 BENDER_WPO_DIRECT=0 BENDER_WPO_STATE=0
export BENDER_WPO_PGO=1 BENDER_WPO_SCALAR=1 BENDER_WPO_BUDGET=1
# The fixture is intentionally quick. Qualify by call count, not wall time.
export BENDER_AUTO_PGO_MIN_CALLS=0
export XDG_CACHE_HOME="$root/cache"
mkdir "$XDG_CACHE_HOME"
unit="$root/wpo-pgo-cycle.ben"
cp test/fixtures/wpo-pgo-cycle.ben "$unit"

# Keep the canonical output path stable across fresh compiler processes.
# Archive each stage separately for generated-code and execution checks.
compile() (
    stage=$1 pgo=$2 scalar=$3
    shift 3
    mkdir "$root/$stage"
    BENDER_WPO_PGO="$pgo" BENDER_WPO_SCALAR="$scalar" \
        ./build/bender --aot "$unit" --native --native-telemetry --no-jit \
        -o "$root/cycle" "$@" >"$root/$stage/build.log" 2>&1 </dev/null || {
        cat "$root/$stage/build.log" >&2
        exit 1
    }
    mv "$root/cycle" "$root/cycle-native" "$root/$stage/"
)

# Resolve scalar bodies from generated C through that build's executor IDs.
# Require the actual body and registration; a ranking diagnostic cannot pass.
read_selection() (
    native="$root/$1/cycle-native"
    awk '
        FILENAME == ARGV[1] { names[$1] = $2; next }
        /^static BenderNativeStep nx_[0-9]+\(/ {
            id = $3
            sub(/^nx_/, "", id)
            sub(/\(.*/, "", id)
        }
        /^}/ { id = "" }
        /WPO scalar eliminated allocation at PC/ {
            if (!(id in names) || id in scalar) exit 1
            scalar[id] = 1
        }
        /: ok = bender_native_register\(f, &nx_[0-9]+_code\); break;/ {
            registered[$2 + 0] = 1
        }
        END {
            for (id in scalar) {
                if (!(id in registered)) exit 1
                print names[id], id
            }
        }
    ' "$native/native-executors.txt" "$native/native.c" >"$root/$1/scalar.ids" || exit 1
    sort -o "$root/$1/scalar.ids" "$root/$1/scalar.ids" || exit 1
    awk '{ print $1 }' "$root/$1/scalar.ids"
)

expect_selection() {
    actual=$(read_selection "$1") || fail "$1 has invalid scalar bodies or registrations"
    [ "$actual" = "$2" ] || fail "$1 selected [$actual], expected [$2]"
    printf '%s: scalar executors [%s]\n' "$1" "$(tr '\n' ';' <"$root/$1/scalar.ids")"
}

run_vm() (
    label=$1
    shift
    BENDER_NO_PROFILE=1 ./build/bender --no-jit "$unit" "$@" \
        >"$root/$label.vm.out" 2>"$root/$label.vm.err" </dev/null
)

run_native() (
    stage=$1 label=$2 mode=$3
    shift 3
    output="$root/$stage/$label"
    case "$mode" in
        collect) ;;
        quiet) export BENDER_NO_PROFILE=1 ;;
        forced)
            export BENDER_NO_PROFILE=1 BENDER_NATIVE_FORCE_DEOPT=1
            output="$output.forced" ;;
        *) fail "unknown run mode: $mode" ;;
    esac
    "$root/$stage/cycle" "$@" >"$output.out" 2>"$output.raw.err" </dev/null || {
        cat "$output.raw.err" >&2
        exit 1
    }
    sed '/^work-profile: /d; /^native_init: available [0-9][0-9]* frame executors$/d' \
        "$output.raw.err" >"$output.err"
    diff -u "$root/$label.vm.out" "$output.out"
    diff -u "$root/$label.vm.err" "$output.err"
)

check_paths() (
    stage=$1
    for order in forward reverse; do
        run_native "$stage" "$order" quiet \
            --work-profile "$root/$stage/$order.json" 73 79 "$order"
        run_native "$stage" "$order" forced \
            --work-profile "$root/$stage/$order.forced.json" 73 79 "$order"
    done
    python3 -I - "$root/$stage" <<'PY'
import json
import pathlib
import sys

stage = pathlib.Path(sys.argv[1])
names = [row.split()[0] for row in (stage / "scalar.ids").read_text().splitlines()]
for order in ("forward", "reverse"):
    native = json.loads((stage / f"{order}.json").read_text())
    forced = json.loads((stage / f"{order}.forced.json").read_text())
    native_ops = {row["name"]: row["ops"] for row in native["top_native_ops"]}
    forced_ops = {row["name"]: row["ops"] for row in forced["top_native_ops"]}
    for name in names:
        assert native_ops.get(name, 0) > 0, (stage, order, name, native_ops)
        assert forced_ops.get(name, 0) == 0, (stage, order, name, forced_ops)
    assert forced["deterministic"]["native_boundary_exits"] > 0, (stage, order)
PY
)

check_profile() {
    stage=$1
    shift
    grep -q 'WPO feedback accepted' "$root/$stage/build.log" || {
        cat "$root/$stage/build.log" >&2
        fail "$stage did not accept feedback"
    }
    epoch=$(awk '/WPO feedback accepted/{print $NF}' "$root/$stage/build.log" | tail -1)
    profile=$(find "$XDG_CACHE_HOME" -name "$epoch" -type f)
    BENDER_NO_PROFILE=1 ./build/bender --no-jit test/fixtures/wpo-pgo-counts.ben \
        "$profile" "$unit" "$@"
    grep -q 'reason=selected provenance=compatible calls=' "$root/$stage/build.log" ||
        fail "$stage did not rank the selected descriptor with compatible counts"
}

run_vm forward 73 79 forward
run_vm reverse 73 79 reverse
[ "$(cat "$root/forward.vm.out")" = '2409 5925' ] || fail "unexpected forward VM result"
[ "$(cat "$root/reverse.vm.out")" = '-2409 -2607' ] || fail "unexpected reverse VM result"

# PGO off retains both scalar descriptors. This also verifies that both
# candidates actually execute and that forced deopt reaches the boxed paths.
compile unbudgeted 0 1 --no-auto-pgo
expect_selection unbudgeted "$(printf '%s\n' wpo-pgo-array wpo-pgo-tuple)"
check_paths unbudgeted
compile scalar-off 1 0 --no-auto-pgo
expect_selection scalar-off ""
run_native scalar-off forward quiet 73 79 forward
run_native scalar-off reverse quiet 73 79 reverse

compile cold 1 1
[ ! -f "$root/cold/cycle-native/profile.jdn" ] || fail "cold build merged a profile"
cold=$(read_selection cold)
case "$cold" in
    wpo-pgo-tuple|wpo-pgo-array) ;;
    *) fail "expected exactly one cold descriptor: [$cold]" ;;
esac
# Call the candidate which did not win static ranking A so the first run
# must change the choice, independent of the compiler's static tie-breaker.
case "$cold" in
    wpo-pgo-tuple)
        first=wpo-pgo-array second=wpo-pgo-tuple
        a_tuple=7 a_array=1000 b_tuple=4000 b_array=11 ;;
    *)
        first=wpo-pgo-tuple second=wpo-pgo-array
        a_tuple=1000 a_array=7 b_tuple=11 b_array=4000 ;;
esac
run_vm train-a "$a_tuple" "$a_array" forward
run_vm train-b "$b_tuple" "$b_array" reverse

# One completed observation per WPO build epoch.
run_native cold train-a collect "$a_tuple" "$a_array" forward
compile after-a 1 1
check_profile after-a "$a_tuple" "$a_array"
expect_selection after-a "$first"
check_paths after-a

# With A's compatible profile present, --no-auto-pgo must still produce the
# cold choice and its executable must not collect another workload.
find "$XDG_CACHE_HOME" -type f -exec cksum {} + | sort >"$root/cache.before"
compile no-auto 1 1 --no-auto-pgo
expect_selection no-auto "$cold"
run_native no-auto train-b collect "$b_tuple" "$b_array" reverse
find "$XDG_CACHE_HOME" -type f -exec cksum {} + | sort >"$root/cache.after"
cmp "$root/cache.before" "$root/cache.after" || fail "disabled build or run changed the profile cache"
[ ! -f "$root/no-auto/cycle-native/profile.jdn" ] || fail "disabled build merged a profile"

# The latest compatible epoch replaces A's counts.
run_native after-a train-b collect "$b_tuple" "$b_array" reverse
compile after-b 1 1
check_profile after-b "$b_tuple" "$b_array"
expect_selection after-b "$second"
check_paths after-b

# Change executable source content at the same path without changing either
# candidate's bytecode, name, or line. The cache has real, now-stale counts.
sed 's/^(def bias 3)$/(def bias 4)/' "$unit" >"$root/changed.ben"
if cmp -s "$unit" "$root/changed.ben"; then
    fail "staleness fixture did not change"
fi
mv "$root/changed.ben" "$unit"
compile stale 1 1
grep -q 'WPO feedback rejected .*stale source' "$root/stale/build.log" || {
    cat "$root/stale/build.log" >&2
    fail "stale build did not report rejecting prior observations"
}
[ ! -f "$root/stale/cycle-native/profile.jdn" ] || fail "stale build merged a profile"
expect_selection stale "$cold"
if grep -q 'WPO feedback accepted' "$root/stale/build.log"; then
    fail "stale build accepted a previous epoch"
fi
for order in forward reverse; do
    run_vm "$order" 73 79 "$order"
    run_native stale "$order" quiet 73 79 "$order"
done
echo "WPO PGO cycle: both training stages redirected emitted scalar executors"

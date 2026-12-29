#!/bin/sh
# AI-authored linked AOT regression. Run at the repository root after building
# the native runtime: BENDER_TOOLS="$PWD/tools" sh test/wpo-inline-feedback.sh
set -eu
root=$(mktemp -d "$PWD/build/wpo-inline-feedback.XXXXXXXX")
bender=${BENDER:-$PWD/build/bender}
src=$PWD/test/fixtures/wpo-inline-feedback.ben
ownership=$PWD/test/fixtures/wpo-inline-ownership.ben
export BENDER_TOOLS="${BENDER_TOOLS:-$PWD/tools}"
export XDG_CACHE_HOME="$root/cache" BENDER_JIT=off BENDER_AUTO_PGO_MIN_CALLS=1
export BENDER_WPO_BUDGET=24 BENDER_WPO_INCREMENTAL=0 BENDER_NATIVE_S1A=1
export BENDER_WPO_SITES=1
unset BENDER_NO_PROFILE BENDER_AUTO_PGO BENDER_PROFILE BENDER_PROFILE_OUT
unset BENDER_NATIVE_FORCE_DEOPT BENDER_NATIVE_NO_CONTINUATION BENDER_WPO_TRAIN_VM BENDER_WPO_NOTES
cd "$root"
trap 'if [ "$?" -eq 0 ]; then rm -rf "$root"; else echo "inspect $root" >&2; fi' EXIT
build() {
    "$bender" build "$src" --production --no-jit -o app "$@" </dev/null
}
oracle() {
    BENDER_NO_PROFILE=1 "$bender" --no-jit "$src" "$@" </dev/null
}
build >cold.log 2>&1
cp app-native/native.c cold.c
cp app-native/native-continuations.txt cold-continuations.txt
for n in 128 384; do
    oracle "$n" train >expected
    if [ "$n" = 128 ]; then
        BENDER_WPO_TRAIN_VM=1 ./app "$n" train </dev/null >actual
    else
        ./app "$n" train </dev/null >actual
    fi
    cmp expected actual
    build >"$n.log" 2>&1
    grep -q 'WPO feedback accepted' "$n.log"
    case $n in
        128) winner=inline-second ;;
        384) winner=inline-first ;;
    esac
    # Both sites executed >= 64 times, and both fit alone (19 units).
    # One 24-unit budget picks the hotter site, even when it is later in
    # the bytecode. Verify its emitted reference passes the live guard.
    test "$(grep -c '^wpo-inline ' "$n.log")" -eq 1
    grep "^wpo-inline .* $winner calls=384 cost=19 remaining=5$" "$n.log"
    stem=$(awk '/^wpo-inline / { print "nx_inl_" $2 "_" $3 }' "$n.log")
    grep -q "if ($stem(bender_unwrap_function(nxcallee_)->def" app-native/native.c
    grep -q 'bender_native_inline_ok(f, nxcallee_, &nx_' app-native/native.c
    pc=$(awk '/^wpo-inline / { print $3 }' "$n.log")
    cp app-native/native.c plain.c
    (export BENDER_WPO_NOTES=1; build) >notes.log 2>&1
    cmp plain.c app-native/native.c
    grep -q "function=\"inline-driver\" .*pc=$pc .*kind=ranked-inline decision=selected: callee slot .*observed target \"$winner\"" notes.log
    grep -q 'function="inline-driver" .*kind=ranked-inline decision=budget: .*growth units' notes.log
    if grep -q 'kind=ranked-inline' "$n.log"; then exit 1; fi
    oracle 197 unseen >expected
    for enabled in 1 0; do
        BENDER_NO_PROFILE=1 BENDER_NATIVE_S1A=$enabled ./app --work-profile work.json 197 unseen >actual
        cmp expected actual
        python3 - "$pc" "$winner" "$enabled" <<'PY'
import json, sys
data = json.load(open("work.json.sites.json"))
assert not data["dropped"] and not data["truncated"]
rows = [r for r in data["sites"] if r["name"] == "inline-driver"]
expected = (197 if sys.argv[2] == "inline-first" else 512 - 197) * int(sys.argv[3])
assert rows and sum(r["inline_hits"] for r in rows) == expected, rows
assert sum(r["inline_hits"] for r in rows if r["pc"] == int(sys.argv[1])) == expected
PY
    done
    for held in 0 197 512; do
        oracle "$held" unseen >expected
        BENDER_NO_PROFILE=1 ./app "$held" unseen </dev/null >actual
        cmp expected actual
        BENDER_NO_PROFILE=1 BENDER_NATIVE_FORCE_DEOPT=1 ./app "$held" unseen </dev/null >actual
        cmp expected actual
        BENDER_NO_PROFILE=1 BENDER_NATIVE_S1A=0 ./app "$held" unseen </dev/null >actual
        cmp expected actual
    done
done
build --no-pgo >disabled.log 2>&1
cmp cold.c app-native/native.c
cmp cold-continuations.txt app-native/native-continuations.txt
for profile in "$XDG_CACHE_HOME"/bender/pgo/wpo-*.jdn; do
    printf ' ' >>"$profile"
done
build >rejected.log 2>&1
grep -q 'profile and workload checksum mismatch' rejected.log
cmp cold.c app-native/native.c
cmp cold-continuations.txt app-native/native-continuations.txt

src=$ownership
export BENDER_WPO_UNBOXED=1 BENDER_NATIVE_SCALAR_STRIPS=1 BENDER_NATIVE_LOOP_STRIP=1
for scenario in overlap strip; do
    # Separate output paths give each case an independent profile history.
    mkdir "$scenario"
    cd "$scenario"
    build >cold.log 2>&1
    oracle "$scenario" 384 3 train >expected
    BENDER_WPO_TRAIN_VM=1 ./app "$scenario" 384 3 train </dev/null >actual
    cmp expected actual
    cp app-native/native.c cold.c
    build >trained.log 2>&1
    grep -q 'WPO feedback accepted' trained.log
    test "$(grep -c '^wpo-inline ' trained.log)" -eq 1
    case $scenario in
    overlap)
        # The earlier, hotter numeric site has an unboxed call before and
        # after training. The cooler boxed site should get the whole budget.
        grep -q 'WPO shared unboxed numeric call' cold.c
        grep -q 'WPO shared unboxed numeric call' app-native/native.c
        grep '^wpo-inline .* ownership-text calls=384 ' trained.log
        ;;
    strip)
        # A hot boxed inline must leave the helper-backed loop strip intact.
        grep '^wpo-inline .* ownership-constant calls=384 ' trained.log
        id=$(awk '/^wpo-inline / { print $2 }' trained.log)
        grep -q "NXLS_STRICT_FP int32_t nxls_nx_${id}_" cold.c
        grep -q "NXLS_STRICT_FP int32_t nxls_nx_${id}_" app-native/native.c
        ;;
    esac
    oracle "$scenario" 197 5 unseen >expected
    for deopt in 0 1; do
        BENDER_NO_PROFILE=1 BENDER_NATIVE_FORCE_DEOPT=$deopt ./app "$scenario" 197 5 unseen </dev/null >actual
        cmp expected actual
    done
    cd "$root"
done
echo 'WPO inline feedback: unboxed ownership and helper-backed strip preservation passed'
echo 'WPO inline feedback: budget ranking, held-out calls and fallback emission passed'

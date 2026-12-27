#!/bin/sh
# AI-authored Phase 9C regression. Run from the checkout root on a native
# POSIX host with a C compiler: make -j4 all && sh test/wpo-incremental-cycle.sh
# BENDER_AOT_JOBS=1 or 2 selects the worker limit (default 2).
# --baseline runs the fixture and disabled checks on a pre-cache compiler.
# BENDER_AOT_TEST_ROOT retains passing artifacts in an existing directory.
set -eu

fail() { echo "WPO incremental cycle: $*" >&2; exit 1; }

case "$#:${1:-}" in
    0:) baseline=0 ;;
    1:--baseline) baseline=1 ;;
    *) fail "usage: $0 [--baseline]" ;;
esac

jobs=${BENDER_AOT_JOBS:-2}
case "$jobs" in
    1|2) ;;
    *) fail "BENDER_AOT_JOBS must be 1 or 2 for this test" ;;
esac

bender="$PWD/build/bender"
test -x "$bender" || fail "run make all first"
root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-incremental-cycle.XXXXXXXX")
root=$(cd "$root" && pwd)
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO incremental cycle artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

export LC_ALL=C BENDER_TOOLS="$PWD/tools" BENDER_HASHSEED=wpo-incremental
export BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_EXECUTORS=1
export BENDER_WPO_SCALAR=1 BENDER_WPO_PGO=0 BENDER_NATIVE_S1A=0 BENDER_NATIVE_S4=0
unset BENDER_WPO_INCREMENTAL BENDER_AUTO_PGO BENDER_AUTO_PGO_ACTIVE BENDER_PROFILE
unset BENDER_PROFILE_OUT BENDER_NATIVE_FORCE_DEOPT BENDER_NATIVE_NO_CONTINUATION
unset BENDER_WPO_TIMINGS BENDER_AOT_PARTITIONS
if [ "${WPO_CYCLE_TIMINGS:-0}" = 1 ]; then
    printf 'stage\tjobs\twall_s\tanalysis_emit_s\tcc_link_s\tcompiles\tlinks\n' > "$root/rebuild.tsv"
fi

cp -R test/fixtures/wpo-incremental-program "$root/program"
src="$root/program/main.ben"
cache="$root/cache"
mkdir "$cache"
export XDG_CACHE_HOME="$cache"
export WPO_CYCLE_IMAGE="$root/app"
export WPO_CYCLE_CC_LOG="$root/compiler.log"
out=$WPO_CYCLE_IMAGE
WPO_CYCLE_CC=$(command -v "${CC:-cc}") || fail "host compiler ${CC:-cc} not found"
export WPO_CYCLE_CC
cp test/fixtures/wpo-incremental-cc.sh "$root/cc"
chmod +x "$root/cc"
export CC="$root/cc"

build() (
    stage=$1
    reuse=$2
    export XDG_CACHE_HOME=$3
    shift 3
    if [ "$reuse" = default ]; then
        unset BENDER_WPO_INCREMENTAL
    else
        export BENDER_WPO_INCREMENTAL=$reuse
    fi
    mkdir -p "$XDG_CACHE_HOME" "$root/$stage"
    : > "$WPO_CYCLE_CC_LOG"
    # The persistent cache validates the actual Apple compiler executable.
    # Count successful scheduler launches for these builds; retain the
    # forwarding CC shim for the ordinary serial and disabled paths.
    if [ "$reuse" = 1 ]; then
        export CC="$WPO_CYCLE_CC" BENDER_AOT_TASK_TRACE=1
    fi
    status=0
    set -- "$bender" --aot "$src" --native --no-auto-pgo --no-jit -o "$out" "$@"
    if [ "${WPO_CYCLE_TIMINGS:-0}" = 1 ]; then
        export BENDER_WPO_TIMINGS="$root/$stage/stages.tsv"
        set -- python3 -I -c '
import subprocess, sys, time
start = time.monotonic()
result = subprocess.run(sys.argv[2:])
elapsed = time.monotonic() - start
with open(sys.argv[1], "w") as f:
    print(elapsed, file=f)
sys.exit(result.returncode)
' "$root/$stage/wall" "$@"
    fi
    BENDER_AOT_JOBS="$jobs" "$@" > "$root/$stage/build.log" 2>&1 </dev/null || status=$?
    if [ "$reuse" = 1 ]; then
        awk '/^aot-task-start / {
            if ($2 == "link") print "link"
            else print "compile " ($2 == "launcher" ? "app.c" : $2 ".c")
        }' "$root/$stage/build.log" > "$WPO_CYCLE_CC_LOG"
    fi
    cp "$WPO_CYCLE_CC_LOG" "$root/$stage/cc.log"
    if [ "$status" = 0 ] && [ "${WPO_CYCLE_TIMINGS:-0}" = 1 ]; then
        awk -v stage="$stage" -v jobs="$jobs" -v wall="$(cat "$root/$stage/wall")" '
            $1 == "callgraph.ben" { analysis += $2; a++ }
            $1 == "cc-link" { cc += $2; c++ }
            $1 == "compile" { compiles++ }
            $1 == "link" { links++ }
            END {
                if (!a || !c) exit 1
                printf "%s\t%d\t%.6f\t%.6f\t%.6f\t%d\t%d\n", stage, jobs, wall, analysis, cc, compiles, links
            }
        ' "$root/$stage/stages.tsv" "$root/$stage/cc.log" >> "$root/rebuild.tsv" ||
            fail "$stage missing build timings"
    fi
    return "$status"
)

build_ok() {
    build "$@" || { cat "$root/$1/build.log" >&2; fail "$1 build failed"; }
    test -x "$out" || fail "$1 did not install an executable"
}

work_count() {
    awk -v task="$2" '$1 == task { ++count } END { print count + 0 }' "$root/$1/cc.log"
}

assert_work() (
    stage=$1
    actual="$(work_count "$stage" compile) $(work_count "$stage" link)"
    [ "$actual" = "$2 $3" ] ||
        fail "$stage ran [$actual] compile/link tasks; expected [$2 $3]"
    printf '%s: %s compile, %s link\n' "$stage" "$2" "$3"
)

check_cache() (
    stage=$1 expected=$2 link=$3
    awk -v link="$link" -v expected="$expected" -v total="$cold_objects" '
        /^bender --aot: wpo-cache / { sub(/^bender --aot: /, "") }
        /wpo-cache object / {
            if (NF != 4 || $1 != "wpo-cache" || $2 != "object" ||
                ($3 != "hit" && $3 != "miss") || seen[$4]++) bad = 1
            ++objects
            if ($3 == "miss") ++misses
        }
        /wpo-cache link / {
            if (NF != 3 || $1 != "wpo-cache" || $2 != "link" || $3 != link) bad = 1
            ++links
        }
        END {
            if (bad || objects != total || links != 1) exit 1
            if (expected == "some") {
                if (misses < 1) exit 1
            } else if (misses + 0 != expected) exit 1
            print misses + 0
        }
    ' "$root/$stage/build.log" > "$root/$stage/object-misses" || {
        grep 'wpo-cache' "$root/$stage/build.log" >&2 || :
        fail "$stage cache report did not show $expected object misses and link $link"
    }
    misses=$(cat "$root/$stage/object-misses")
    awk '/^(bender --aot: )?wpo-cache object / { print $NF }' "$root/$stage/build.log" |
        sort > "$root/$stage/object-ids"
    cmp -s "$root/cold/object-ids" "$root/$stage/object-ids" ||
        fail "$stage changed the object task IDs"
    if [ "$link" = hit ]; then
        assert_work "$stage" "$misses" 0
    else
        assert_work "$stage" "$misses" 1
    fi
)

oracle() (
    name=$1
    "$bender" --no-jit "$src" 9 'cycle arg' > "$root/$name.vm" 2> "$root/$name.vm.err"
    printf 'cycle arg: %s\n' "$2" > "$root/$name.expected"
    diff -u "$root/$name.expected" "$root/$name.vm"
    test ! -s "$root/$name.vm.err" || fail "$name VM emitted unexpected diagnostics"
)

parity() (
    stage=$1 name=$2 telemetry=$3
    dir="$root/$stage"
    if [ "$telemetry" = on ]; then
        set -- --work-profile "$dir/native.json"
    else
        set --
    fi
    "$out" "$@" 9 'cycle arg' > "$dir/native.out" 2> "$dir/native.err"
    if [ "$telemetry" = on ]; then
        set -- --work-profile "$dir/forced.json"
    fi
    BENDER_NATIVE_FORCE_DEOPT=1 BENDER_NATIVE_NO_CONTINUATION=1 \
        "$out" "$@" 9 'cycle arg' > "$dir/forced.out" 2> "$dir/forced.err"
    for lane in native forced; do
        diff -u "$root/$name.vm" "$dir/$lane.out"
        sed '/^native_init: registered [0-9][0-9]* wrappers$/d
             /^native_init: available [0-9][0-9]* frame executors$/d
             /^work-profile: interpreted=/d' "$dir/$lane.err" > "$dir/$lane.program.err"
        diff -u "$root/$name.vm.err" "$dir/$lane.program.err"
    done
    if [ "$telemetry" = on ]; then
        for function in wpo-cycle-left wpo-cycle-right wpo-cycle-pair; do
            grep -Eq "\"name\":\"$function\",\"entries\":[1-9][0-9]*,\"ops\":[1-9]" \
                "$dir/native.json" || fail "$stage did not execute $function natively"
        done
        if grep -Eq '"name":"wpo-cycle-pair","entries":[1-9][0-9]*,"ops":[1-9]' \
            "$dir/forced.json"; then
            fail "$stage forced fallback ran the scalar descriptor"
        fi
        grep -Eq '"native_boundary_exits":[1-9][0-9]*' "$dir/forced.json" ||
            fail "$stage forced run did not return from native code to the VM"
    fi
)

snapshot() {
    cp "$out" "$root/$1/image"
    cp "$out.c" "$root/$1/launcher.c"
    cp -R "$out-native" "$root/$1/native"
}

same_artifacts() {
    cmp "$root/$1/image" "$out"
    cmp "$root/$1/launcher.c" "$out.c"
    diff -r "$root/$1/native" "$out-native"
}

clean_reference() {
    name=$1
    shift
    rm -f "$out" "$out.c"
    rm -rf "$out-native"
    build_ok "$name-clean" 1 "$root/cache-$name-clean" "$@"
    check_cache "$name-clean" "$cold_objects" miss
    same_artifacts "$name"
}

normalize_launcher() (
    # The pre-cache compiler can reorder registry names in each process.
    # The full cache gate demands byte identity with no normalization.
    : > "$2.names"
    awk -v names="$2.names" '
        /^static const char \*bender_aot_names\[\] = \{/ { listing = 1; print; next }
        /^};/ { listing = 0 }
        listing { print > names; next }
        { print }
    ' "$1" > "$2.body"
    sort "$2.names" > "$2.sorted"
)

disabled() (
    find "$cache" -type f -exec cksum {} + | sort > "$root/cache.before"
    build_ok disabled-default default "$cache" --native-telemetry
    parity disabled-default "$1" on
    snapshot disabled-default
    build_ok disabled-zero 0 "$cache" --native-telemetry
    parity disabled-zero "$1" on
    for stage in disabled-default disabled-zero; do
        if grep -q 'wpo-cache ' "$root/$stage/build.log"; then
            fail "$stage reported cache activity"
        fi
        assert_work "$stage" "$(work_count disabled-default compile)" 1
        [ "$(work_count "$stage" compile)" -ge 2 ] || fail "$stage skipped object compilation"
    done
    find "$cache" -type f -exec cksum {} + | sort > "$root/cache.after"
    diff -u "$root/cache.before" "$root/cache.after"
    diff -r "$root/disabled-default/native" "$out-native"
    normalize_launcher "$root/disabled-default/launcher.c" "$root/disabled-default/canonical"
    normalize_launcher "$out.c" "$root/disabled-zero/canonical"
    cmp "$root/disabled-default/canonical.body" "$root/disabled-zero/canonical.body"
    cmp "$root/disabled-default/canonical.sorted" "$root/disabled-zero/canonical.sorted"

    jobs=0
    cp "$out" "$root/valid-image"
    if build invalid-jobs 0 "$cache" --native-telemetry; then
        fail "invalid --aot job limit was accepted"
    fi
    grep -q 'BENDER_AOT_JOBS must be' "$root/invalid-jobs/build.log" ||
        fail "invalid --aot job limit was not diagnosed"
    assert_work invalid-jobs 0 0
    cmp "$root/valid-image" "$out"
)

edit_module() (
    module="$root/program/$1.ben"
    sed "$2" "$module" > "$module.edited"
    if cmp -s "$module" "$module.edited"; then fail "$1 edit did not change source"; fi
    # Retain source size and mtime so the cache has to validate its content.
    [ "$(wc -c < "$module")" = "$(wc -c < "$module.edited")" ] ||
        fail "$1 edit unexpectedly changed source size"
    touch -r "$module" "$module.edited"
    mv "$module.edited" "$module"
)

oracle initial '207 99 7'
if [ "$baseline" -eq 1 ]; then
    disabled initial
    edit_module leaf 's/(var factor 3)/(var factor 5)/'
    oracle leaf '279 99 7'
    build_ok baseline-leaf 0 "$cache" --native-telemetry
    parity baseline-leaf leaf on
    diff -r "$root/disabled-default/native" "$out-native"
    edit_module shared 's/(+ i 7)/(- i 2)/'
    oracle shared '198 18 7'
    build_ok baseline-shared 0 "$cache" --native-telemetry
    parity baseline-shared shared on
    if cmp -s "$root/disabled-default/native/native.c" "$out-native/native.c"; then
        fail "shared edit did not change native C"
    fi
    echo "WPO incremental cycle: baseline fixture, edits, parity and disabled builds passed"
    exit 0
fi

build_ok cold 1 "$cache" --native-telemetry
cold_objects=$(work_count cold compile)
[ "$cold_objects" -ge 2 ] || fail "cold build did not compile at least two objects"
check_cache cold "$cold_objects" miss
parity cold initial on
snapshot cold
build_ok warm 1 "$cache" --native-telemetry
check_cache warm 0 hit
parity warm initial on
same_artifacts cold

# Poison one cache entry without changing its size. Remove the installed
# binary so a valid previous link cannot bypass object validation.
object=$(find "$cache" -type f -name 'native-object-*.bin' -print | sort | sed -n '1p')
test -n "$object" || fail "cold build did not publish a cached object"
before=$(cksum < "$object")
python3 -I - "$object" <<'PY'
import sys
with open(sys.argv[1], "r+b") as entry:
    entry.seek(-33, 2)
    byte = entry.read(1)[0]
    entry.seek(-33, 2)
    entry.write(bytes([byte ^ 1]))
PY
[ "$(cksum < "$object")" != "$before" ] || fail "object corruption did not change its bytes"
rm -f "$out"
build_ok corrupt 1 "$cache" --native-telemetry
# The repaired object is byte-identical; a verified cached link remains valid.
check_cache corrupt 1 hit
same_artifacts cold
parity corrupt initial on
build_ok repaired 1 "$cache" --native-telemetry
check_cache repaired 0 hit
same_artifacts cold

edit_module leaf 's/(var factor 3)/(var factor 5)/'
oracle leaf '279 99 7'
build_ok leaf 1 "$cache" --native-telemetry
check_cache leaf 1 miss
grep -Fxq 'compile app.c' "$root/leaf/cc.log" ||
    fail "leaf edit did not recompile only the launcher"
parity leaf leaf on
snapshot leaf
build_ok leaf-warm 1 "$cache" --native-telemetry
check_cache leaf-warm 0 hit
same_artifacts leaf
clean_reference leaf --native-telemetry

edit_module shared 's/(+ i 7)/(- i 2)/'
oracle shared '198 18 7'
build_ok shared 1 "$cache" --native-telemetry
check_cache shared some miss
grep '^compile ' "$root/shared/cc.log" | grep -Fxvq 'compile app.c' ||
    fail "shared edit did not recompile a native body"
parity shared shared on
snapshot shared
build_ok shared-warm 1 "$cache" --native-telemetry
check_cache shared-warm 0 hit
same_artifacts shared
clean_reference shared --native-telemetry

# Dropping --native-telemetry changes the C flags at the same source and
# output paths. The old telemetry-enabled objects must not be reused.
build_ok flags 1 "$cache"
check_cache flags "$cold_objects" miss
parity flags shared off
if "$out" --work-profile "$root/flags/invalid.json" 9 'cycle arg' \
    > "$root/flags/invalid.out" 2> "$root/flags/invalid.err"; then
    fail "telemetry-disabled executable accepted --work-profile"
fi
grep -q -- '--work-profile requires a telemetry-enabled native build' "$root/flags/invalid.err" ||
    fail "telemetry-disabled executable did not explain its --work-profile refusal"
snapshot flags
build_ok flags-warm 1 "$cache"
check_cache flags-warm 0 hit
same_artifacts flags
clean_reference flags

disabled shared
if [ "${WPO_CYCLE_TIMINGS:-0}" = 1 ]; then cat "$root/rebuild.tsv"; fi
echo "WPO incremental cycle: cache validation, work avoidance, artifact identity and parity passed (jobs=$jobs)"

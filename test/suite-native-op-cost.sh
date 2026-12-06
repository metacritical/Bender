#!/bin/sh
# AI-authored runner for the native-vs-VM differential fixtures that cover the
# per-op cost work on executor code (inline NaN-box helpers, local-counter
# telemetry, specialised call ladder). The harness pattern is the one the
# agent/native-coverage-8a1d0d8c branch uses for test/suite-native-diff.sh; the
# files here carry different names so the two branches merge without conflicts.
#
# Requires a NATIVE_EXECUTORS=1 build. Run from the repository root through
# the Make target (a prerequisite of test-executors; suite-native-executor.sh
# does NOT call this script):
#   make NATIVE_EXECUTORS=1 test-native-op-cost
# or directly, after `make NATIVE_EXECUTORS=1`, with private scratch dirs:
#   BENDER_AOT_TEST_ROOT=$(mktemp -d) XDG_CACHE_HOME=$(mktemp -d) \
#     sh test/suite-native-op-cost.sh
#
# For each fixture the executor emitter generates native.c with
# BENDER_NATIVE_EXECUTORS=1, a header mapping function name -> manifest id is
# derived from native-executors.txt, and the C harness is built against the
# amalgamation under the matrix suite-native-executor.sh uses (quantum budgets
# 1 and 2, portable dispatch, no interpreter interrupt, default, default-off,
# ASan+UBSan). Every compile or run failure stops the sequence.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
if [ $# -ge 1 ]; then root=$1; mkdir -p "$root"; else root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-op-cost-XXXXXXXX"); fi
export BENDER_NO_PROFILE=1
echo "native op-cost evidence: $root"

# The sanitizer case matches the focused invocation used for the executor
# tests: clang needs -asan-stack=0 for Bender's fiber stacks.
san_flags="-fsanitize=address,undefined -fno-omit-frame-pointer"
if ${CC:-cc} --version 2>/dev/null | grep -qi clang; then
    san_flags="$san_flags -mllvm -asan-stack=0"
fi

run_fixture() {
    label=$1; fixture=$2; harness=$3
    gen="$root/$label-generated"
    BENDER_NATIVE_EXECUTORS=1 ./build/bender tools/callgraph.ben "$fixture" \
        --emit-native-lib "$gen" > "$root/$label-emitter.log" 2>&1
    # No per-op thread-local counter bump may remain in generated executor code
    # (it is a call through _tlv_get_addr on macOS); only NX_FLUSH touches the
    # thread-local totals, once per exit.
    if grep -E '\(nx_[0-9]+_(ops|edges|fallbacks|vmexits|conts)\+\+\)' "$gen/native.c" > /dev/null 2>&1; then
        echo "generated native.c still bumps a thread-local counter per op" >&2; exit 1
    fi
    grep -q 'define NX_FLUSH()' "$gen/native.c" || { echo "generated native.c has no NX_FLUSH" >&2; exit 1; }
    # The call ladder dispatches on the callee type tag once; the old shape
    # (every helper tried in sequence for every call) must be gone.
    if [ "$label" = ladder-off ] || [ "$label" = ladder-on ] || [ "$label" = ladder-gen1 ]; then
        switches=$(grep -c 'switch (bender_type(nxcallee_))' "$gen/native.c" || true)
        aliases=$(grep -c 'bender_native_alias_cfun(nxcallee_' "$gen/native.c" || true)
        test "$switches" -gt 0 || { echo "no specialised call dispatch emitted" >&2; exit 1; }
        test "$switches" = "$aliases" || { echo "call dispatch/alias count mismatch ($switches/$aliases)" >&2; exit 1; }
        if grep -q '{ Bender nxpred_;' "$gen/native.c"; then
            echo "legacy sequential call ladder still emitted" >&2; exit 1
        fi
        if [ "$label" != ladder-off ]; then
            grep -q 'BenderArray \*nxa_' "$gen/native.c" || {
                echo "guarded direct-array read was not emitted" >&2; exit 1
            }
        fi
    fi
    test -s "$gen/native-executors.txt" || {
        cat "$root/$label-emitter.log" >&2
        echo "no executor emitted for $fixture" >&2
        exit 1
    }
    # NXID_<name with - as _> <manifest id>
    awk '{ n = $2; gsub("-", "_", n); print "#define NXID_" n " " $1 }' \
        "$gen/native-executors.txt" > "$gen/ids.h"
    build_case() {
        name=$1; shift
        if ! {
            "${CC:-cc}" -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf "$@" -c build/c/bender.c \
                -o "$root/$label-$name.o" &&
            "${CC:-cc}" -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core -Itest "$@" \
                "-DNATIVE_EXECUTOR_C=\"$gen/native.c\"" "-DNATIVE_IDS_H=\"$gen/ids.h\"" \
                "$harness" "$root/$label-$name.o" -lm -lpthread -ldl \
                -o "$root/$label-$name"
        } > "$root/$label-$name-build.log" 2>&1; then
            cat "$root/$label-$name-build.log" >&2
            echo "native op-cost build failed: $label/$name" >&2
            exit 1
        fi
        ASAN_OPTIONS=detect_leaks=0:abort_on_error=1 \
        UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
            "$root/$label-$name" "$fixture" > "$root/$label-$name.log" 2>&1 || {
                cat "$root/$label-$name.log" >&2
                echo "native op-cost failed: $label/$name" >&2
                exit 1
            }
        cat "$root/$label-$name.log"
    }
    build_case budget1 -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1
    build_case budget2 -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2
    build_case portable -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_COMPUTED_GOTOS
    build_case nointerrupt -DBENDER_NATIVE_EXECUTORS -DBENDER_NO_INTERPRETER_INTERRUPT
    build_case default -DBENDER_NATIVE_EXECUTORS
    build_case notelemetry -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=0
    build_case disabled -DTEST_NATIVE_DISABLED -DBENDER_NO_NATIVE_EXECUTORS
    # shellcheck disable=SC2086
    build_case sanitized -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 $san_flags
}

run_fixture nanbox test/fixtures/native-op-cost.ben test/native-nanbox-inline.c
run_fixture telemetry test/fixtures/native-op-cost.ben test/native-telemetry-counters.c
# AI-authored: execute both generated shapes, regardless of the caller environment.
BENDER_NATIVE_ARRAY_READ=0 run_fixture ladder-off test/fixtures/native-call-ladder.ben test/native-call-ladder.c
BENDER_NATIVE_ARRAY_READ=1 run_fixture ladder-on test/fixtures/native-call-ladder.ben test/native-call-ladder.c
# AI-authored: emit in a fresh process with the variable genuinely absent.
# Unset now means default-on; explicit =0 remains the rollback shape.
# Reuse the same cache root: an emit-time switch must not return stale code.
env -u BENDER_NATIVE_ARRAY_READ BENDER_NATIVE_EXECUTORS=1 ./build/bender tools/callgraph.ben \
    test/fixtures/native-call-ladder.ben --emit-native-lib "$root/ladder-unset-generated" \
    > "$root/ladder-unset-emitter.log" 2>&1
cmp "$root/ladder-on-generated/native.c" "$root/ladder-unset-generated/native.c"
# AI-authored: inspect each direct read, including ordering and exact fallback.
python3 test/native-array-read-shape.py "$root/ladder-off-generated/native.c" "$root/ladder-on-generated/native.c"
# AI-authored: emitter and runtime compiler must both use generation 1.
BENDER_CODEGEN_SUPEROPS=0 BENDER_NATIVE_ARRAY_READ=1 run_fixture ladder-gen1 test/fixtures/native-call-ladder.ben test/native-call-ladder.c
echo "native op-cost matrix passed: $root"

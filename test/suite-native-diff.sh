#!/bin/sh
# AI-authored runner for the native-vs-VM differential fixtures that drive
# generated executor descriptors (identity-hashed table keys; puti;
# S3-lite keyword field reads and identity / mixed-type `=`; S1-a call-tree
# inline bodies; the call superinstructions callk/calli/call1; the interrupt
# polls of the core-predicate fast path; S4 whole-function specialized
# executors).
#
# Requires a NATIVE_EXECUTORS=1 build. Run from the repository root through
# the Make target (a prerequisite of test-executors; suite-native-executor.sh
# does NOT call this script):
#   make NATIVE_EXECUTORS=1 test-native-diff
# (or make NATIVE_EXECUTORS=1 test-executors)
# or directly, after `make NATIVE_EXECUTORS=1`, with private scratch dirs:
#   BENDER_AOT_TEST_ROOT=$(mktemp -d) XDG_CACHE_HOME=$(mktemp -d) \
#     sh test/suite-native-diff.sh
#
# For each fixture the executor emitter generates native.c with
# BENDER_NATIVE_EXECUTORS=1, a header mapping function name -> manifest id is
# derived from native-executors.txt, and the C harness is built against the
# amalgamation under the same matrix suite-native-executor.sh uses (quantum
# budgets 1 and 2, portable dispatch, no interpreter interrupt, default-off,
# ASan+UBSan). Every compile or run failure stops the sequence.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
if [ $# -ge 1 ]; then root=$1; mkdir -p "$root"; else root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-diff-XXXXXXXX"); fi
export BENDER_NO_PROFILE=1
echo "native differential evidence: $root"

# The sanitizer case matches the focused invocation used for the executor
# tests: clang needs -asan-stack=0 for Bender's fiber stacks.
san_flags="-fsanitize=address,undefined -fno-omit-frame-pointer"
if ${CC:-cc} --version 2>/dev/null | grep -qi clang; then
    san_flags="$san_flags -mllvm -asan-stack=0"
fi

run_fixture() {
    label=$1; fixture=$2; harness=$3; train=${4:-}
    gen="$root/$label-generated"
    # Optional 4th argument: a training script that writes a PGO profile
    # (its first argument) for fixtures whose emission is profile-driven.
    set --
    if [ -n "$train" ]; then
        ./build/bender "$train" "$root/$label-profile.jdn" > "$root/$label-train.log" 2>&1 || {
            cat "$root/$label-train.log" >&2
            echo "training failed for $fixture" >&2
            exit 1
        }
        set -- --profile "$root/$label-profile.jdn"
    fi
    BENDER_NATIVE_EXECUTORS=1 ./build/bender tools/callgraph.ben "$fixture" "$@" \
        --emit-native-lib "$gen" > "$root/$label-emitter.log" 2>&1
    test -s "$gen/native-executors.txt" || {
        cat "$root/$label-emitter.log" >&2
        echo "no executor emitted for $fixture" >&2
        exit 1
    }
    # NXID_<name with - as _> <manifest id>
    awk '{ n = $2; gsub("-", "_", n); print "#define NXID_" n " " $1 }' \
        "$gen/native-executors.txt" > "$gen/ids.h"
    # NXLINK_<name> <id> for every linked Tier-A kernel (emitter log).
    awk '/^native-linked /{ n = $3; gsub("-", "_", n); print "#define NXLINK_" n " " $2 }' \
        "$root/$label-emitter.log" >> "$gen/ids.h"
    # NXINL_<callee> = the generated S1-a/S1-b inline body of its first site.
    awk '/^native-inline /{ n = $4; gsub("[^A-Za-z0-9_]", "_", n); if (!(n in seen)) { seen[n] = 1; print "#define NXINL_" n " nx_inl_" $2 "_" $3 } }' \
        "$root/$label-emitter.log" >> "$gen/ids.h"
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
            echo "native differential build failed: $label/$name" >&2
            exit 1
        fi
        ASAN_OPTIONS=detect_leaks=0:abort_on_error=1 \
        UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
            "$root/$label-$name" "$fixture" > "$root/$label-$name.log" 2>&1 || {
                cat "$root/$label-$name.log" >&2
                echo "native differential failed: $label/$name" >&2
                exit 1
            }
        cat "$root/$label-$name.log"
    }
    # AI-authored puti policy matrix: test the explicit experimental opt-in and full-barrier
    # switch, in addition to the undefined default below, against the same generated code and actual barrier telemetry.
    if [ "$label" = puti ]; then
        build_case elide-zero -DBENDER_NATIVE_EXECUTORS -DBENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE=0
        build_case elide-off -DBENDER_NATIVE_EXECUTORS -DBENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE=1
    fi
    build_case budget1 -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1
    build_case budget2 -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2
    build_case portable -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_COMPUTED_GOTOS
    build_case nointerrupt -DBENDER_NATIVE_EXECUTORS -DBENDER_NO_INTERPRETER_INTERRUPT
    build_case default -DBENDER_NATIVE_EXECUTORS
    build_case disabled -DTEST_NATIVE_DISABLED -DBENDER_NO_NATIVE_EXECUTORS
    # shellcheck disable=SC2086
    build_case sanitized -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 $san_flags
}

run_fixture identity test/fixtures/native-identity-key.ben test/native-identity-key.c
run_fixture puti test/fixtures/native-puti.ben test/native-puti.c
run_fixture fieldhint test/fixtures/native-field-hint.ben test/native-field-hint.c
run_fixture inline test/fixtures/native-inline.ben test/native-inline.c test/native-inline-train.ben
run_fixture tail test/fixtures/native-tail.ben test/native-tail.c test/native-tail-train.ben
run_fixture superops test/fixtures/native-superops.ben test/native-superops.c
run_fixture predpolls test/fixtures/native-predicate-polls.ben test/native-predicate-polls.c
run_fixture spec test/fixtures/native-spec.ben test/native-spec.c test/native-spec-train.ben
# The same fixture with superinstructions off (generation-1 push + call
# sites): the unfused JOP_CALL path of the predicate ladder. The subshell
# keeps the switch out of later fixtures; a failure still stops the suite.
(export BENDER_CODEGEN_SUPEROPS=0
 run_fixture predpolls-gen1 test/fixtures/native-predicate-polls.ben test/native-predicate-polls.c)
echo "native differential matrix passed: $root"

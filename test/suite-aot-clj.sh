#!/bin/sh
# AI-authored AOT parity gate for the Clojure-style library
# (docs/clojure-style.md). For every fixture in test/fixtures/aot-clj the
# interpreter, a plain --aot image and a --native image must produce
# byte-identical stdout and the same exit status. The whole file compiles as
# one thunk in an image, so this is where top-level bindings are thunk
# locals (declare forward references must still be filled). The native leg
# is skipped when NATIVE_RUNTIME is empty (NATIVE_EXECUTORS=0 builds).
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/aot-clj-XXXXXXXX")
bender=$(pwd)/build/bender
fx=$(pwd)/test/fixtures/aot-clj
modes="plain"
if test -n "${NATIVE_RUNTIME-1}"; then modes="plain native"; fi
export BENDER_NO_PROFILE=1 BENDER_JIT=off
# Resolve public modules against this checkout, not an older installed tree.
export BENDER_PATH="$(pwd)/lib"
failed=0
pass=0

build() { # build MODE SRC OUT LOG
    if test "$1" = native; then
        "$bender" --aot "$2" --native --no-auto-pgo --no-jit -o "$3" >"$4" 2>&1
    else
        "$bender" --aot "$2" --no-auto-pgo --no-jit -o "$3" >"$4" 2>&1
    fi
}

bad() { echo "FAIL $1" >&2; failed=1; }

for src in "$fx"/*.ben; do
    n=$(basename "$src" .ben)
    work="$root/$n"
    mkdir "$work"
    cp "$src" "$work/$n.ben"
    if ! "$bender" --no-jit "$work/$n.ben" >"$work/interp.out" 2>"$work/interp.err"; then
        bad "$n: interpreter failed"; cat "$work/interp.err" >&2; continue
    fi
    for m in $modes; do
        if ! build "$m" "$work/$n.ben" "$work/$n-$m" "$work/$m.log"; then
            bad "$n ($m): build failed"; cat "$work/$m.log" >&2; continue
        fi
        set +e
        "$work/$n-$m" >"$work/$m.out" 2>"$work/$m.err"
        status=$?
        set -e
        if test "$status" != 0; then
            bad "$n ($m): exit $status, expected 0"; cat "$work/$m.err" >&2
        elif ! cmp -s "$work/interp.out" "$work/$m.out"; then
            bad "$n ($m): stdout differs from the interpreter"
            diff "$work/interp.out" "$work/$m.out" >&2 || true
        else
            pass=$((pass + 1))
        fi
    done
done

if test "$failed" != 0; then
    echo "suite-aot-clj: FAILED (scratch kept in $root)" >&2
    exit 1
fi
echo "suite-aot-clj: $pass parity checks passed (scratch in $root)"

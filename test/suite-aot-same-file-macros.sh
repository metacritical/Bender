#!/bin/sh
# AI-authored gate for same-file macros in AOT images
# (tools/aot-same-file-macros.ben). For every fixture in
# test/fixtures/aot-same-file-macros:
#   - ordinary fixtures: the interpreter, a plain --aot image and a --native
#     image must produce byte-identical stdout and the same exit status;
#   - use-before-def.ben: the interpreter rejects it, so both builds must
#     fail (no image may be emitted);
#   - fail-*.ben: both builds must refuse with an "aot same-file macros"
#     error (fail closed) instead of emitting an image.
# The native leg is skipped when NATIVE_RUNTIME is empty (NATIVE_EXECUTORS=0
# builds have no native runtime to link against).
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/aot-same-file-macros-XXXXXXXX")
bender=$(pwd)/build/bender
fx=$(pwd)/test/fixtures/aot-same-file-macros
modes="plain"
if test -n "${NATIVE_RUNTIME-1}"; then modes="plain native"; fi
export BENDER_NO_PROFILE=1 BENDER_JIT=off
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
    cp -R "$fx/lib" "$work/lib"
    case $n in
        fail-*)
            for m in $modes; do
                if build "$m" "$work/$n.ben" "$work/$n-$m" "$work/$m.log"; then
                    bad "$n ($m): build succeeded but must fail closed"
                elif ! grep -q "aot same-file macros" "$work/$m.log"; then
                    bad "$n ($m): build failed without the same-file macro refusal"
                    cat "$work/$m.log" >&2
                elif test -e "$work/$n-$m"; then
                    bad "$n ($m): an image was emitted"
                else
                    pass=$((pass + 1))
                fi
            done ;;
        use-before-def)
            if (cd "$work" && "$bender" "$n.ben" >"$work/interp.out" 2>&1); then
                bad "$n: interpreter accepted it"
            fi
            for m in $modes; do
                if build "$m" "$work/$n.ben" "$work/$n-$m" "$work/$m.log"; then
                    bad "$n ($m): build succeeded but the interpreter rejects the program"
                elif test -e "$work/$n-$m"; then
                    bad "$n ($m): an image was emitted"
                else
                    pass=$((pass + 1))
                fi
            done ;;
        *)
            set +e
            (cd "$work" && "$bender" "$n.ben" >"$work/interp.out" 2>"$work/interp.err")
            istatus=$?
            set -e
            for m in $modes; do
                if ! build "$m" "$work/$n.ben" "$work/$n-$m" "$work/$m.log"; then
                    bad "$n ($m): build failed"; cat "$work/$m.log" >&2; continue
                fi
                set +e
                (cd "$work" && "./$n-$m" >"$work/$m.out" 2>"$work/$m.err")
                status=$?
                set -e
                if test "$status" != "$istatus"; then
                    bad "$n ($m): exit $status, interpreter exit $istatus"
                elif ! cmp -s "$work/interp.out" "$work/$m.out"; then
                    bad "$n ($m): output differs from the interpreter"
                    diff "$work/interp.out" "$work/$m.out" >&2 || true
                else
                    pass=$((pass + 1))
                fi
            done ;;
    esac
done
if test "$failed" != 0; then
    echo "aot same-file macros: FAILED (evidence in $root)" >&2
    exit 1
fi
echo "PASS aot same-file macros: $pass checks ($modes)"
rm -rf "$root"

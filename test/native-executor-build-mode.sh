#!/bin/sh
# Run the real Makefile in a disposable source tree; never switch the caller's
# build artifacts while another test or agent might be using them.
set -eu
# A parent `make NATIVE_EXECUTORS=... test-executors` propagates command-line
# assignments through MAKEFLAGS. Clear them so each inner phase builds exactly
# the mode it names. AI-authored (2026-12-06): the native executor runtime is
# now the default; "plain" is the explicit NATIVE_EXECUTORS=0 opt-out and
# "native" is a plain `make` with no variables.
unset MAKEFLAGS MFLAGS NATIVE_EXECUTORS
root=$(mktemp -d "${TMPDIR:-/tmp}/bender-native-mode-XXXXXXXX")
trap 'rm -rf "$root"' EXIT HUP INT TERM
mkdir "$root/repo"
git archive HEAD | tar -x -C "$root/repo"
# Include the scoped build inputs being tested before they are committed.
cp Makefile "$root/repo/Makefile"
for path in src/core/native_activation_v2.c src/core/native_activation_v2.h src/core/native_recovery_v2.inc src/core/capi.c src/core/ev.c src/core/fiber.c src/core/vm_tvec.h src/core/tvec_fast.h src/core/tvec_marshal.h src/core/tvec.c src/core/tvec.h src/core/corelib.c src/core/state.c src/core/state.h src/core/vm.c src/core/vm_native_attach.h src/core/vm_op_labels.h src/core/vm_ushr.h src/core/fp_order.h src/core/native_poll_v2.c src/core/native_poll_v2.h src/boot/boot.ben src/core/native_strict_fp.c src/core/native_strict_fp.h src/core/gc_fast.h src/core/value.c src/core/native_captured_state.c src/core/native_captured_state.h src/core/native_registry.c src/core/native_registry_internal.h src/include/bender.h src/core/array_cells.c src/core/array_cells.h src/core/util.h src/core/array.c src/core/gc_alloc.c src/core/gc_sweep.c \
    src/core/native_fib_frame.c src/core/native_fib_frame.h src/core/native_array_scan.c src/core/native_array_scan.h src/core/vm_gc_gate_impl.h src/core/vm_poll_impl.h; do
    mkdir -p "$root/repo/$(dirname "$path")"
    cp "$path" "$root/repo/$path"
done
# The AOT emitter in tools/ decides what `--native` emits; test the working
# tree's, not HEAD's.
cp -R tools/. "$root/repo/tools/"
cd "$root/repo"

previous=
for mode in plain native plain; do
    case "$mode" in
        native) make -j2 > "$root/$mode-build.log" 2>&1 ;;
        *) make -j2 NATIVE_EXECUTORS=0 > "$root/$mode-build.log" 2>&1 ;;
    esac
    # The two compiled objects and all three linked products must refresh,
    # even if a future compiler happens to emit identical object bytes.
    current=$(python3 -c 'import os, sys; print(" ".join(str(os.stat(p).st_mtime_ns) for p in sys.argv[1:]))' \
        build/bender.o build/shell.o build/bender build/libbender.a build/libbender-vm.a "$(if test -e build/libbender.dylib; then echo build/libbender.dylib; else echo build/libbender.so; fi)")
    if test -n "$previous" && test "$current" = "$previous"; then
        echo "native build mode $mode reused previous runtime products" >&2
        exit 1
    fi
    if test -n "$previous"; then
        python3 -c 'import sys; old, new = (list(map(int, x.split())) for x in sys.argv[1:]); assert all(b > a for a, b in zip(old, new)), "mode switch did not rebuild every object/product"' "$previous" "$current"
    fi
    previous=$current
    case "$mode" in
        native) expected=runtime ;;
        *) expected=disabled ;;
    esac
    test "$(cat build/.native-executors-mode)" = "$expected"
    # AI-authored: the default mode's executor-free core object (CLI and
    # plain-image runtime) must be rebuilt by the switch too.
    if test "$mode" = native; then
        python3 -c 'import os, sys; assert os.stat(sys.argv[1]).st_mtime_ns > os.stat(sys.argv[2]).st_mtime_ns, "bender-vm.o not rebuilt"' \
            build/bender-vm.o build/.native-executors-mode
    fi
    # Repeating the same mode must not touch the stamp or rebuild any product.
    before=$(python3 -c 'import os, sys; print(" ".join(str(os.stat(p).st_mtime_ns) for p in sys.argv[1:]))' \
        build/.native-executors-mode build/bender.o build/shell.o build/bender build/libbender.a build/libbender-vm.a "$(if test -e build/libbender.dylib; then echo build/libbender.dylib; else echo build/libbender.so; fi)")
    case "$mode" in
        native) make -j2 > "$root/$mode-repeat.log" 2>&1 ;;
        *) make -j2 NATIVE_EXECUTORS=0 > "$root/$mode-repeat.log" 2>&1 ;;
    esac
    after=$(python3 -c 'import os, sys; print(" ".join(str(os.stat(p).st_mtime_ns) for p in sys.argv[1:]))' \
        build/.native-executors-mode build/bender.o build/shell.o build/bender build/libbender.a build/libbender-vm.a "$(if test -e build/libbender.dylib; then echo build/libbender.dylib; else echo build/libbender.so; fi)")
    test "$before" = "$after"
    ./build/bender --aot \
        test/fixtures/native-executor.ben --native --native-telemetry --no-auto-pgo \
        -o "$root/image-$mode" > "$root/$mode-aot.log" 2>&1
    if "$root/image-$mode" > "$root/$mode-image.log" 2>&1; then result=0; else result=$?; fi
    case "$mode" in
        native)
            test "$result" -eq 0
            grep -Eq 'native_init: available [1-9][0-9]* frame executors' "$root/$mode-image.log"
            grep -q 'image shared-stack resumes: passed' "$root/$mode-image.log" ;;
        *) test "$result" -eq 0
           # AI-authored: --native probes build/bender.h and emits no
           # executors against an executor-free runtime: a quiet image.
           if grep -q 'native_init' "$root/$mode-image.log"; then
               echo "plain-mode --native image still carries executors" >&2; exit 1
           fi
           # Forced emission (BENDER_NATIVE_EXECUTORS=1) is refused by the
           # runtime, loudly.
           BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot \
               test/fixtures/native-executor.ben --native --native-telemetry --no-auto-pgo \
               -o "$root/image-$mode-forced" > "$root/$mode-forced-aot.log" 2>&1
           if "$root/image-$mode-forced" > "$root/$mode-forced-image.log" 2>&1; then forced=0; else forced=$?; fi
           test "$forced" -ne 0
           grep -q 'runtime was built WITHOUT BENDER_NATIVE_EXECUTORS' "$root/$mode-forced-image.log" ;;
    esac
    echo "native build mode $mode: object refresh and runtime registration verified"
done

# AI-authored: the native test targets must rebuild the runtime archive and
# header themselves. The tree is currently plain; naming only a native test
# target (no explicit build) used to relink build/bender but leave the stale
# plain-mode build/libbender.a, so AOT images reported an inert executor tier.
for target in test-executors test-native-op-cost test-native-diff \
        test-native-private-registration test-native-registry-overflow \
        test-forced-quantum; do
    make -pn "$target" 2> /dev/null \
        | awk -v t="$target" 'index($0, t ":") == 1 && !/^#/ { print }' > "$root/$target.deps"
    for need in build/bender build/libbender.a build/bender.h; do
        grep -Eq "(^|[ :])$need( |\$)" "$root/$target.deps" || {
            echo "$target does not depend on $need" >&2; exit 1; }
    done
done
archive_before=$(python3 -c 'import os; print(os.stat("build/libbender.a").st_mtime_ns)')
mkdir "$root/native-test-aot" "$root/native-test-cache"
BENDER_AOT_TEST_ROOT="$root/native-test-aot" XDG_CACHE_HOME="$root/native-test-cache" \
    make -j2 test-native-registry-overflow \
    > "$root/native-target-build.log" 2>&1 || {
    cat "$root/native-target-build.log" >&2
    echo "native test target did not rebuild a plain-mode archive" >&2; exit 1; }
archive_after=$(python3 -c 'import os; print(os.stat("build/libbender.a").st_mtime_ns)')
test "$archive_after" -gt "$archive_before"
test "$(cat build/.native-executors-mode)" = runtime
echo "native test targets rebuild the runtime archive from a stale plain tree"

# AI-authored: the mode switch must not depend on sub-second mtime ordering.
# make 3.81 compares whole seconds, so objects finished in the same second as
# the new stamp looked up to date and a native test target linked stale
# plain-mode code. Stamp every product with the current instant (the worst
# case: a build that ended this second) and switch back to plain: all of them
# must still be rebuilt, with the stamp following the new mode.
shared=$(if test -e build/libbender.dylib; then echo build/libbender.dylib; else echo build/libbender.so; fi)
planted=$(python3 - build/bender.o build/shell.o build/bender build/libbender.a build/libbender-vm.a "$shared" <<'PY'
import os, sys, time
now = time.time()
for path in sys.argv[1:]:
    os.utime(path, (now, now))
print(os.stat(sys.argv[1]).st_mtime_ns)
PY
)
make -j2 NATIVE_EXECUTORS=0 > "$root/same-second-plain-build.log" 2>&1
test "$(cat build/.native-executors-mode)" = disabled
python3 - "$planted" build/bender.o build/shell.o build/bender build/libbender.a build/libbender-vm.a "$shared" <<'PY'
import os, sys
planted = int(sys.argv[1])
for path in sys.argv[2:]:
    assert os.stat(path).st_mtime_ns > planted, path + " was not rebuilt by a same-second mode switch"
PY
echo "a mode switch in the same second rebuilds every product"

# AI-authored: every native fixture target passes the host compiler through, as
# the sibling targets do (checked on the recipe text, no compiler run needed).
for target in test-native-op-cost test-native-diff test-native-private-registration \
        test-native-registry-overflow; do
    make -n HOSTCC=sentinel-hostcc "$target" 2> /dev/null \
        | grep -q "CC='sentinel-hostcc'" || {
        echo "$target does not pass CC='\$(HOSTCC)' to its fixture" >&2; exit 1; }
done
echo "native fixture targets pass HOSTCC"

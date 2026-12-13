#!/bin/sh
# G1a AddressSanitizer matrix (`make asan-arena`). Builds the current tree
# with ASan in a disposable copy (never touching the caller's build/), then
# runs the GC and lane suites twice:
#   off  - the default: the arena is off, ASan's allocator sees pages
#   on   - BENDER_GC_ARENA=1: arena pages, with the slab poisoning fresh slot
#          areas and free slot bodies itself (gc.c BENDER_SLAB_POISON)
# Usage: sh tools/asan-arena.sh [suite-basename ...]   (default list below)
# Exit status is nonzero if any run fails; per-run logs stay in $ASAN_ARENA_OUT
# (default: a fresh directory under $TMPDIR, printed at the end).
set -u
unset MAKEFLAGS MFLAGS
here=$(pwd)
root=$(mktemp -d "${TMPDIR:-/tmp}/bender-asan-arena-XXXXXXXX")
out=${ASAN_ARENA_OUT:-$root/logs}
mkdir -p "$root/repo" "$out"
git ls-files -c -o --exclude-standard | tar -cf - -T - | tar -x -C "$root/repo"
cd "$root/repo"
# -mllvm -asan-stack=0: plain ASan reports false stack-buffer errors across
# fiber stack switches; heap and global instrumentation stay fully on
# (docs/internals/aot-plan.md, "working ASAN recipe").
if ! BENDER_NO_PROFILE=1 make -j8 \
        CFLAGS="-O1 -g -fsanitize=address -fno-omit-frame-pointer -mllvm -asan-stack=0" \
        LDFLAGS="-rdynamic -fsanitize=address" > "$out/build.log" 2>&1; then
    echo "asan-arena: build failed, see $out/build.log" >&2
    exit 1
fi
if [ $# -gt 0 ]; then suites="$*"; else
suites="suite-gc-arena suite-gc-stress suite-gc-minor suite-gc-slab-pages
suite-gc-young suite-gc-young suite-gc-owner0-barrier suite-gc-queued-fiber-mark suite-gc-lazy-attach
suite-gc-strict-slot-reuse suite-process-heaps suite-fiber-capture suite-marsh suite-lazy suite-proc
suite-lanes suite-lane-stop-wake suite-ev"
fi
export BENDER_NO_PROFILE=1 ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0:abort_on_error=0}
# macOS has no GNU timeout; perl's alarm gives the same 20-minute cap
# (SIGALRM kills the suite, a nonzero exit) everywhere.
limit() { perl -e 'alarm 1200; exec @ARGV or die "exec $ARGV[0]: $!\n"' "$@"; }
status=0
for mode in off on; do
    pass=0; fail=0; failed=""
    for s in $suites; do
        [ -f "test/$s.ben" ] || continue
        if [ "$mode" = on ]; then
            limit env BENDER_GC_ARENA=1 ./build/bender "test/$s.ben" > "$out/$mode.$s.log" 2>&1
        else
            limit ./build/bender "test/$s.ben" > "$out/$mode.$s.log" 2>&1
        fi
        r=$?
        if [ $r -eq 0 ] && ! grep -q "ERROR: AddressSanitizer" "$out/$mode.$s.log"; then
            pass=$((pass+1))
        else
            fail=$((fail+1)); failed="$failed $s($r)"; status=1
        fi
    done
    echo "asan-arena[$mode] pass=$pass fail=$fail$failed"
done
echo "asan-arena: logs in $out"
cd "$here"
exit $status

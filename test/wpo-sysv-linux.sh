#!/bin/sh
# AI-authored linked and live SysV checks on Linux x86-64.
# Requires /usr/bin/clang (also used by the live loader), ar, and a complete
# generated amalgamation. Run: BENDER_MACHINE_BUILD=/path/to/build sh test/wpo-sysv-linux.sh
# BENDER_MACHINE_BUILD defaults to this checkout's build directory.
set -eu

fail() {
    echo "WPO SysV Linux: $*" >&2
    exit 1
}

[ "$(uname -s)" = Linux ] && [ "$(uname -m)" = x86_64 ] ||
    fail "requires Linux x86-64"
cc=/usr/bin/clang
[ -x "$cc" ] || fail "requires $cc for the linked oracle and live loader"
command -v ar >/dev/null || fail "requires ar"

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
build=${BENDER_MACHINE_BUILD:-"$repo/build"}
amalgamation="$build/c/bender.c"
[ -r "$amalgamation" ] && [ -r "$build/bender.h" ] && [ -r "$build/bender-auto-jit.h" ] ||
    fail "expected generated c/bender.c and matching headers in $build"

umask 077
scratch=$(mktemp -d "${TMPDIR:-/tmp}/wpo-sysv-linux.XXXXXXXX")
scratch=$(CDPATH= cd -- "$scratch" && pwd -P)
trap 'rm -rf -- "$scratch"' EXIT
trap 'exit 1' HUP INT TERM
export TMPDIR="$scratch" BENDER_AOT_TEST_ROOT="$scratch"

cp "$build"/bender-*.h "$scratch/"
# Match the runtime configuration in test-generated C and live modules.
{
    printf '#ifndef BENDER_NO_JIT\n#define BENDER_NO_JIT 1\n#endif\n'
    cat "$build/bender.h"
} >"$scratch/bender.h"

"$cc" -std=c99 -O2 -fvisibility=hidden -fPIC \
    -I"$scratch" -I"$repo/src/include" -I"$repo/src/conf" \
    -c "$amalgamation" -o "$scratch/bender.o"
ar rcs "$scratch/libbender.a" "$scratch/bender.o"
"$cc" -std=c99 -O2 -rdynamic -I"$scratch" \
    "$repo/src/mainclient/shell.c" "$scratch/libbender.a" -lm -ldl -lpthread -o "$scratch/bender"

cd "$repo"
export CC="$cc" BENDER_MACHINE_BUILD="$scratch"
export BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_EXECUTORS=1

echo "WPO SysV Linux: linked differential oracle"
BENDER_NATIVE_FORCE_DEOPT=0 "$scratch/bender" --noprofile \
    test/suite-wpo-physical-sysv.ben </dev/null

echo "WPO SysV Linux: deferred loops"
BENDER_MACHINE_TEST_SYSV_LOOPS=1 BENDER_MACHINE_EXPECT_LIVE=1 BENDER_NATIVE_FORCE_DEOPT=0 \
    "$scratch/bender" --noprofile test/suite-wpo-machine-entry.ben </dev/null

for force_deopt in 0 1; do
    echo "WPO SysV Linux: live tier (BENDER_NATIVE_FORCE_DEOPT=$force_deopt)"
    BENDER_NATIVE_FORCE_DEOPT="$force_deopt" "$scratch/bender" --noprofile \
        test/suite-wpo-physical-live.ben </dev/null
done

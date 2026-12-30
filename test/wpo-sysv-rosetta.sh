#!/bin/sh
# AI-authored linked and live SysV checks on Apple Silicon with Rosetta and
# the Apple command-line tools. Use an existing amalgamated build. Set
# BENDER_MACHINE_BUILD to its build directory (defaults to this checkout's build).
set -eu

fail() {
    echo "WPO SysV Rosetta: $*" >&2
    exit 1
}

[ "$(uname -s)" = Darwin ] && [ "$(sysctl -n hw.optional.arm64 2>/dev/null)" = 1 ] ||
    fail "requires Apple Silicon macOS"
/usr/bin/arch -x86_64 /usr/bin/true ||
    fail "requires Rosetta to run x86-64 binaries"

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
build=${BENDER_MACHINE_BUILD:-"$repo/build"}
amalgamation="$build/c/bender.c"
[ -r "$amalgamation" ] && [ -r "$build/bender.h" ] && [ -r "$build/bender-auto-jit.h" ] ||
    fail "expected generated c/bender.c and matching headers in $build"
cc=${CC:-/usr/bin/clang}

umask 077
scratch=$(mktemp -d "${TMPDIR:-/tmp}/wpo-sysv-rosetta.XXXXXXXX")
scratch=$(CDPATH= cd -- "$scratch" && pwd -P)
trap 'rm -rf -- "$scratch"' EXIT
trap 'exit 1' HUP INT TERM
export TMPDIR="$scratch" BENDER_AOT_TEST_ROOT="$scratch"

cp "$build"/bender-*.h "$scratch/"
# Expose the same no-JIT configuration to the test-generated C and modules.
{
    printf '#ifndef BENDER_NO_JIT\n#define BENDER_NO_JIT 1\n#endif\n'
    cat "$build/bender.h"
} >"$scratch/bender.h"

# The x86-64 runtime enables native executors by default, independently of JIT.
"$cc" -arch x86_64 -std=c99 -O2 -DBENDER_NO_JIT -fvisibility=hidden -fPIC \
    -I"$scratch" -I"$repo/src/include" -I"$repo/src/conf" \
    -c "$amalgamation" -o "$scratch/bender.o"
ar rcs "$scratch/libbender.a" "$scratch/bender.o"
"$cc" -arch x86_64 -std=c99 -O2 -DBENDER_NO_JIT -rdynamic -I"$scratch" \
    "$repo/src/mainclient/shell.c" "$scratch/libbender.a" -lm -ldl -lpthread -o "$scratch/bender"

cd "$repo"
export CC="$cc" BENDER_MACHINE_BUILD="$scratch"
export BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_EXECUTORS=1

echo "WPO SysV Rosetta: linked differential oracle"
CC="$cc -arch x86_64" WPO_MACHINE_BUILD="$scratch" WPO_MACHINE_CLIBS="-lm -ldl -lpthread" \
    python3 -B test/wpo-length-guard.py
CC="$cc -arch x86_64" WPO_MACHINE_BUILD="$scratch" WPO_MACHINE_CLIBS="-lm -ldl -lpthread" \
    python3 -B test/wpo-length-loop.py
CC="$cc -arch x86_64" WPO_MACHINE_BUILD="$scratch" WPO_MACHINE_CLIBS="-lm -ldl -lpthread" \
    python3 -B test/wpo-length-write.py
CC="$cc -arch x86_64" WPO_MACHINE_BUILD="$scratch" WPO_MACHINE_CLIBS="-lm -ldl -lpthread" \
    python3 -B test/wpo-write-i32.py
BENDER_NATIVE_FORCE_DEOPT=0 /usr/bin/arch -x86_64 "$scratch/bender" --noprofile \
    test/suite-wpo-physical-sysv.ben </dev/null

echo "WPO SysV Rosetta: deferred loops"
BENDER_MACHINE_TEST_SYSV_LOOPS=1 BENDER_MACHINE_EXPECT_LIVE=1 BENDER_NATIVE_FORCE_DEOPT=0 \
    /usr/bin/arch -x86_64 "$scratch/bender" --noprofile test/suite-wpo-machine-entry.ben </dev/null

for force_deopt in 0 1; do
    echo "WPO SysV Rosetta: live tier (BENDER_NATIVE_FORCE_DEOPT=$force_deopt)"
    BENDER_NATIVE_FORCE_DEOPT="$force_deopt" /usr/bin/arch -x86_64 "$scratch/bender" --noprofile \
        test/suite-wpo-physical-live.ben </dev/null
done

if [ "${BENDER_BENCH_SYSV_LOOPS:-0}" = 1 ]; then
    WPO_TIER_ROOT="$scratch" XDG_CACHE_HOME="$scratch" BENDER_WPO_INCREMENTAL=0 \
        BENDER_TIMESLICE=0 BENDER_QUANTUM_REFILL=0 BENDER_NATIVE_FORCE_DEOPT=0 \
        /usr/bin/arch -x86_64 "$scratch/bender" --noprofile bench/wpo_semantic_loops.ben </dev/null
fi

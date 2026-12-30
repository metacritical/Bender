#!/bin/sh
# AI-authored regression gate: generated native executor code must not be
# silently compiled out under one GCC-compatible compiler while another keeps
# it. Found on macOS arm64 with Homebrew GCC: the general loop strips were
# guarded by defined(__clang__), so a GCC-built runtime ran linalg matmul
# boxed (about 45x slower) and GCC-compiled --native images lost every strip,
# with no error, refusal or log line.
#
# The check is static and uses the build compiler ($CC, as `make` passes it):
# preprocess the generated executor C twice with the same flags, once as is
# and once pretending to be the other compiler family (-D__clang__=1 under
# GCC, -U__clang__ under clang), and require the same set of generated
# executor identifiers both times. Covered:
#   - the runtime's precompiled linalg executors (build/c/bender.c, the
#     amalgamation build/bender.o is compiled from; identifiers lanx*);
#   - a --native image of strip-eligible fixtures (native.c; identifiers nx*).
# Target-gated code (e.g. aarch64-only strips) is unaffected: both runs see
# the same target. Compilers that are not GCC-compatible, and runtimes built
# without the executor tier, are skipped before executing the target CLI.
# Pass the CLI and any launcher as arguments, e.g. `sh ... qemu-aarch64 ./build/bender`.
set -eu
cc=${CC:-cc}
cflags=${BENDER_PARITY_CFLAGS:-"-std=c99 -Isrc/include -Isrc/conf"}
if [ "$#" -eq 0 ]; then
    set -- ./build/bender
fi
root=$(mktemp -d "${TMPDIR:-/tmp}/bender-native-cc-parity-XXXXXXXX")
trap 'rm -rf "$root"' EXIT HUP INT TERM

printf '#include <bender.h>\n#ifdef BENDER_NATIVE_EXECUTORS\nparity_executors\n#endif\n#if defined(__clang__)\nparity_clang\n#elif defined(__GNUC__)\nparity_gnuc\n#endif\n#if defined(__aarch64__) && defined(BENDER_NANBOX_64)\nparity_strip_target\n#endif\n' > "$root/probe.c"
# shellcheck disable=SC2086 # cflags is a flag list
"$cc" -E -P -Ibuild -Isrc/include $cflags "$root/probe.c" > "$root/probe.i"
if ! grep -q parity_executors "$root/probe.i"; then
    echo "native-compiler-parity: skipped (runtime built without the native executor tier)"
    exit 0
fi
if grep -q parity_clang "$root/probe.i"; then
    other="-U__clang__"
elif grep -q parity_gnuc "$root/probe.i"; then
    other="-D__clang__=1"
else
    echo "native-compiler-parity: skipped ($cc is not GCC-compatible)"
    exit 0
fi
# The loop strips are aarch64-only (their FP-mode check reads FPCR) for every
# compiler. There, a build with zero strips is itself a failure, whichever
# compiler produced it; elsewhere say that strip parity is not exercised.
strip_target=0
if grep -q parity_strip_target "$root/probe.i"; then
    strip_target=1
else
    echo "native-compiler-parity: note: not an aarch64 NaN-boxing target; loop strips are compiled out for every compiler here, so only non-strip executor code is compared"
fi

# ids PATTERN FILE FLAGS...: sorted generated identifiers surviving -E.
ids() {
    pattern=$1; file=$2; shift 2
    "$cc" -E -P "$@" "$file" 2> "$root/cpp.err" | grep -oE "$pattern" | sort -u || true
}
failed=0
# compare NAME PATTERN FILE FLAGS...
compare() {
    name=$1; pattern=$2; file=$3; shift 3
    ids "$pattern" "$file" "$@" > "$root/$name.this"
    ids "$pattern" "$file" "$@" $other > "$root/$name.other"
    n=$(wc -l < "$root/$name.this" | tr -d ' ')
    if test "$n" -eq 0; then
        echo "native-compiler-parity: $name: no generated executor code survived preprocessing" >&2
        cat "$root/cpp.err" >&2
        failed=1
        return
    fi
    if ! cmp -s "$root/$name.this" "$root/$name.other"; then
        echo "native-compiler-parity: $name: generated executor code depends on the compiler family ($cc vs $other):" >&2
        echo "  only with $other: $(comm -13 "$root/$name.this" "$root/$name.other" | head -8 | tr '\n' ' ')" >&2
        echo "  only with $cc: $(comm -23 "$root/$name.this" "$root/$name.other" | head -8 | tr '\n' ' ')" >&2
        failed=1
        return
    fi
    strips=$(grep -cE '^(la)?nxls_' "$root/$name.this" || true)
    if test "$strip_target" = 1 && test "$strips" -eq 0; then
        echo "native-compiler-parity: $name: no loop strip compiled in on an aarch64 target (under $cc and $other alike)" >&2
        failed=1
        return
    fi
    echo "native-compiler-parity: $name: $n generated identifiers ($strips loop-strip), identical under $cc and $other"
}

# shellcheck disable=SC2086 # cflags is a flag list
compare runtime '\blanx[a-z]*_[A-Za-z0-9_]+' build/c/bender.c $cflags

# The flags `bender --aot --native` compiles an image with (boot.ben).
aotflags="-O3 -fwrapv -fno-math-errno -fno-trapping-math -ffp-contract=off -DBENDER_AOT_NATIVE_INIT -DBENDER_NATIVE_TELEMETRY=0 -Ibuild -Isrc/include"
for fixture in native-loop-strip native-loop-strip-array native-loop-strip-snan; do
    if ! BENDER_NO_PROFILE=1 XDG_CACHE_HOME="$root" "$@" --aot "test/fixtures/$fixture.ben" \
            --native --no-auto-pgo --no-jit -c -o "$root/$fixture" > "$root/$fixture.log" 2>&1; then
        echo "native-compiler-parity: $fixture: AOT C emission failed" >&2
        cat "$root/$fixture.log" >&2
        failed=1
        continue
    fi
    # shellcheck disable=SC2086
    compare "$fixture" '\bnx[a-z]*_[A-Za-z0-9_]+' "$root/$fixture-native/native.c" $aotflags
done
exit "$failed"

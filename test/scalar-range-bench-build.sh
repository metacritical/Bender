#!/bin/sh
# AI-authored, user-directed Phase1 BUILD ONLY; never runs measurement children.
# Only normal callgraph generation differs: range certificate opt-out vs opt-in.
# Parent freshly supplies build/bender + build/c/bender.c; no runtime rebuild here.
set -eu
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo 'usage: sh test/scalar-range-bench-build.sh OUTDIR [SOURCE]' >&2
    exit 2
fi
out=$1
source=${2:-test/fixtures/native-scalar-loop.ben}
bender=${BENDER_TEST_BIN:-./build/bender}
cc=${CLANG:-clang}
case "$out" in /*) ;; *) out="$(pwd)/$out" ;; esac
case "$source" in /*) ;; *) source="$(pwd)/$source" ;; esac
case "$bender" in /*) ;; *) bender="$(pwd)/$bender" ;; esac
case $(uname -s):$(uname -m) in
    Darwin:arm64) ;;
    *) echo 'frozen scalar range comparison requires Darwin arm64' >&2; exit 1 ;;
esac
[ ! -e "$out" ] || { echo "refusing existing output: $out" >&2; exit 1; }
[ -f "$source" ] || { echo "missing actual source: $source" >&2; exit 1; }
[ -x "$bender" ] || { echo "missing parent-built generator: $bender" >&2; exit 1; }
[ -f build/c/bender.c ] || { echo 'parent must freshly build build/c/bender.c first' >&2; exit 1; }
mkdir -p "$out"
# Freeze existing switches. WRITE_TAGS is future-proof phase isolation; Phase1
# changes range only and must not accidentally acquire a later write-tag pass.
export BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1
export BENDER_NATIVE_SCALAR_LOOP=1 BENDER_NATIVE_NUMERIC_LOOP=0
export BENDER_NATIVE_SCALAR_WRITE_TAGS=0
export BENDER_NATIVE_S1A=1 BENDER_NATIVE_S1B=3 BENDER_NATIVE_S3LITE=3
export BENDER_NATIVE_FIELD_HINT=1 BENDER_NATIVE_EQ_IDENTITY=1 BENDER_NATIVE_S4=7
export BENDER_NATIVE_FORCE_DEOPT=0
unset BENDER_EXECUTOR_LEAF_MIN_CALLS BENDER_EXECUTOR_EDGE_MIN_CALLS
unset BENDER_NATIVE_NO_CONTINUATION BENDER_AUTO_PGO_ACTIVE BENDER_AUTO_PGO_MIN_CALLS
unset BENDER_PROFILE_OUT BENDER_PROFILE_STATS BENDER_PROFILE_DEF_FLUSH BENDER_PROFILE_WEAK_FUNC
unset BENDER_CODEGEN_LEGACY BENDER_CODEGEN_SUPEROPS BENDER_CODEGEN_COALESCE
printf '%s\n' '1 branch-weighted' '2 branch-extra' '3 branch-copy' '4 branch-root' \
    > "$out/expected-executors.txt"
for range in 0 1; do
    if [ "$range" = 0 ]; then version=before; else version=after; fi
    BENDER_NATIVE_SCALAR_RANGE=$range "$bender" tools/callgraph.ben "$source" \
        --emit-native-lib "$out/generated-$version" \
        > "$out/emitter-$version.stdout" 2> "$out/emitter-$version.stderr"
    gen=$out/generated-$version
    [ -s "$gen/native.c" ] || { echo "missing $version native.c" >&2; exit 1; }
    [ -f "$gen/native-names.txt" ] && [ ! -s "$gen/native-names.txt" ] || {
        echo "expected zero Tier-A kernels in $version" >&2; exit 1;
    }
    cmp "$out/expected-executors.txt" "$gen/native-executors.txt" || {
        echo "$version normal executor manifest differs from actual source targets" >&2; exit 1;
    }
    [ ! -s "$gen/native-dispatch.txt" ] || { echo "unexpected $version dispatch kernels" >&2; exit 1; }
    grep -q 'BENDER_NATIVE_SCALAR_LOOP_HOOK' "$gen/native.c"
    if [ "$range" = 0 ]; then
        if grep -q 'BENDER_NATIVE_SCALAR_RANGE_HOOK' "$gen/native.c"; then
            echo 'range-off source unexpectedly contains range FAST hook' >&2; exit 1
        fi
    else
        [ "$(grep -c 'BENDER_NATIVE_SCALAR_RANGE_HOOK(' "$gen/native.c")" -eq 4 ] || {
            echo 'range-on source must contain exactly four FAST hooks' >&2; exit 1;
        }
    fi
done
flags='-O3 -g -ffp-contract=off -fno-fast-math -fno-lto -mcpu=apple-m1 -target arm64-apple-macosx26.0.0'
printf '%s\n' "$flags" > "$out/flags.txt"
"$cc" --version > "$out/compiler.txt"
uname -a > "$out/platform.txt"
git rev-parse HEAD > "$out/commit.txt"
git status --short > "$out/working-tree.txt"
for activation in 0 1; do
    # Genuine identical runtime object shared by before and after. No range
    # macro is supplied to runtime: range is generated executor code only.
    "$cc" $flags -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_SCALAR_LOOP=1 \
        -DBENDER_NATIVE_NUMERIC_LOOP=0 -DBENDER_NATIVE_SCALAR_WRITE_TAGS=0 \
        "-DBENDER_NATIVE_TELEMETRY=$activation" -Isrc/include -Isrc/conf \
        -c build/c/bender.c -o "$out/runtime-$activation.o" \
        > "$out/runtime-$activation-build.log" 2>&1
    for range in 0 1; do
        if [ "$range" = 0 ]; then version=before; else version=after; fi
        name=scalar-range-$version
        if [ "$activation" = 1 ]; then name=$name-activation; fi
        "$cc" $flags -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_SCALAR_LOOP=1 \
            -DBENDER_NATIVE_NUMERIC_LOOP=0 -DBENDER_NATIVE_SCALAR_WRITE_TAGS=0 \
            "-DBENDER_NATIVE_SCALAR_RANGE=$range" "-DSCALAR_RANGE_REQUESTED=$range" \
            "-DBENDER_NATIVE_TELEMETRY=$activation" "-DSCALAR_RANGE_ACTIVATION=$activation" \
            "-DSCALAR_RANGE_NATIVE_C=\"$out/generated-$version/native.c\"" \
            -Isrc/include -Isrc/conf -Isrc/core -c test/scalar-range-bench.c \
            -o "$out/harness-$version-$activation.o" > "$out/$name-build.log" 2>&1
        "$cc" $flags "$out/harness-$version-$activation.o" "$out/runtime-$activation.o" \
            -lm -lpthread -ldl -o "$out/$name" >> "$out/$name-build.log" 2>&1
        test -s "$out/$name"
        nm -n "$out/harness-$version-$activation.o" > "$out/$name-symbols.txt"
        otool -tvV "$out/harness-$version-$activation.o" > "$out/$name-disassembly.txt"
        nm -n "$out/$name" > "$out/$name-linked-symbols.txt"
        otool -tvV "$out/$name" > "$out/$name-linked-disassembly.txt"
    done
done
{
    echo 'AI-authored normal-pipeline Phase1 scalar range before/after full-call harness; BUILD ONLY'
    echo "source=$source"
    echo "generator=$bender"
    echo "compiler=$cc"
    echo "flags=$flags"
    echo 'before: emit BENDER_NATIVE_SCALAR_RANGE=0; compile range=0 requested=0'
    echo 'after: emit BENDER_NATIVE_SCALAR_RANGE=1; compile range=1 requested=1'
    echo 'shared runtime object per activation; no runtime range flag or source changes'
    echo 'native descriptors=4; Tier-A=0; normal native_init; lazy first continue attachment'
    echo 'scalar=1; weighted_numeric=0; write_tags=0; s1a=1; s1b=3; s3lite=3; s4=7'
    echo 'no PGO/autopgo; no poll removal; protocol config quantum/inherit/remaining=0'
    echo 'timed telemetry=0 both hook macros absent; activation telemetry=1 exact-def scalar/range hooks'
    echo 'independent expected range sites=11,14,13,11; range hook count native+after=actual_calls else0'
    echo 'N positive integer<=1000000; SCALE exactly0.25; copy cutoff2; root opaque rooted table'
    echo 'parent new protocol N120000 SCALE0.25 REPS24 eight balanced pairs; not old frozen SBCL rerun'
    echo "command=$out/scalar-range-{before,after} CASE native|interpreter N SCALE REPS $source"
    echo "activation=$out/scalar-range-{before,after}-activation CASE native|interpreter N SCALE REPS $source"
    echo 'PREFLIGHT_ONLY=1: exactly one full call; expected repeated checksum outside timer; no clock reads'
    echo 'raw fixture stdout banner retained; native_init diagnostics on stderr'
} > "$out/build-provenance.txt"
shasum -a 256 build/c/bender.c "$bender" "$source" \
    test/scalar-range-bench.c test/scalar-range-bench-build.sh \
    tools/callgraph.ben tools/callgraph-native-lib.ben tools/callgraph-executors.ben \
    tools/loop-executor.ben tools/loop-executor-plan.ben tools/native-scalar-loop.ben tools/bytecode-range-verify.ben \
    "$out/generated-before/native.c" "$out/generated-after/native.c" \
    "$out/generated-before/native-executors.txt" "$out/generated-after/native-executors.txt" \
    "$out/runtime-0.o" "$out/runtime-1.o" "$out"/harness-*.o \
    "$out/scalar-range-before" "$out/scalar-range-after" \
    "$out/scalar-range-before-activation" "$out/scalar-range-after-activation" > "$out/sha256.txt"
printf 'BUILD ONLY complete: %s\n' "$out"

#!/bin/sh
# AI-authored, user-directed BUILD ONLY. Parent owns correctness and timed runs.
# Run from repo root after the parent freshly builds baseline build/bender and
# build/c/bender.c. Never regenerate runtime, execute a study child, or delete.
set -eu
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo 'usage: sh test/scalar-sbcl-build.sh OUTDIR [SOURCE]' >&2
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
    *) echo 'frozen scalar/SBCL comparison requires Darwin arm64' >&2; exit 1 ;;
esac
[ ! -e "$out" ] || { echo "refusing existing output: $out" >&2; exit 1; }
[ -f "$source" ] || { echo "missing actual source: $source" >&2; exit 1; }
[ -x "$bender" ] || { echo "missing parent-built generator: $bender" >&2; exit 1; }
[ -f build/c/bender.c ] || { echo 'parent must freshly build build/c/bender.c first' >&2; exit 1; }
mkdir -p "$out"
# Fixed existing production switches, not profiles or tuning. The scalar tier
# is NEW verified lowering; NUMERIC_LOOP=0 disables old weighted resident tier.
export BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1
export BENDER_NATIVE_SCALAR_LOOP=1 BENDER_NATIVE_NUMERIC_LOOP=0
export BENDER_NATIVE_S1A=1 BENDER_NATIVE_S1B=3 BENDER_NATIVE_S3LITE=3
export BENDER_NATIVE_FIELD_HINT=1 BENDER_NATIVE_EQ_IDENTITY=1 BENDER_NATIVE_S4=7
export BENDER_NATIVE_FORCE_DEOPT=0
unset BENDER_EXECUTOR_LEAF_MIN_CALLS BENDER_EXECUTOR_EDGE_MIN_CALLS
unset BENDER_NATIVE_NO_CONTINUATION BENDER_AUTO_PGO_ACTIVE BENDER_AUTO_PGO_MIN_CALLS
unset BENDER_PROFILE_OUT BENDER_PROFILE_STATS BENDER_PROFILE_DEF_FLUSH BENDER_PROFILE_WEAK_FUNC
unset BENDER_CODEGEN_LEGACY BENDER_CODEGEN_SUPEROPS BENDER_CODEGEN_COALESCE
# Ordinary callgraph emission ONLY: no custom emitter, rewriting, second IR,
# PGO/autopgo, fabricated descriptor, or stripped native_init.
"$bender" tools/callgraph.ben "$source" --emit-native-lib "$out/generated" \
    > "$out/emitter.stdout" 2> "$out/emitter.stderr"
[ -s "$out/generated/native.c" ] || { echo 'missing native.c' >&2; exit 1; }
[ -f "$out/generated/native-names.txt" ] && [ ! -s "$out/generated/native-names.txt" ] || {
    echo 'expected zero Tier-A kernels' >&2; exit 1;
}
printf '%s\n' '1 branch-weighted' '2 branch-extra' '3 branch-copy' '4 branch-root' \
    > "$out/expected-executors.txt"
cmp "$out/expected-executors.txt" "$out/generated/native-executors.txt" || {
    echo 'normal executor manifest differs from all four actual source targets' >&2; exit 1;
}
[ ! -s "$out/generated/native-dispatch.txt" ] || { echo 'unexpected dispatch kernels' >&2; exit 1; }
grep -q 'BENDER_NATIVE_SCALAR_LOOP_HOOK' "$out/generated/native.c"
# Arrays and raw hooks are compiled ONLY in activation. Runtime, harness,
# generated C and link all receive identical O3/strict-FP/CPU/target/no-LTO flags.
flags='-O3 -g -ffp-contract=off -fno-fast-math -fno-lto -mcpu=apple-m1 -target arm64-apple-macosx26.0.0'
printf '%s\n' "$flags" > "$out/flags.txt"
"$cc" --version > "$out/compiler.txt"
uname -a > "$out/platform.txt"
git rev-parse HEAD > "$out/commit.txt"
git status --short > "$out/working-tree.txt"
for activation in 0 1; do
    if [ "$activation" = 0 ]; then name=scalar-sbcl-bender; else name=scalar-sbcl-bender-activation; fi
    # Intentional field splitting of fixed flags; no user CFLAGS/LDFLAGS.
    "$cc" $flags -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_SCALAR_LOOP=1 \
        -DBENDER_NATIVE_NUMERIC_LOOP=0 "-DBENDER_NATIVE_TELEMETRY=$activation" \
        -Isrc/include -Isrc/conf -c build/c/bender.c -o "$out/runtime-$activation.o" \
        > "$out/$name-build.log" 2>&1
    "$cc" $flags -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_SCALAR_LOOP=1 \
        -DBENDER_NATIVE_NUMERIC_LOOP=0 "-DBENDER_NATIVE_TELEMETRY=$activation" \
        "-DSCALAR_SBCL_ACTIVATION=$activation" \
        "-DSCALAR_SBCL_NATIVE_C=\"$out/generated/native.c\"" \
        -Isrc/include -Isrc/conf -Isrc/core -c test/scalar-sbcl-bender.c \
        -o "$out/harness-$activation.o" >> "$out/$name-build.log" 2>&1
    "$cc" $flags "$out/harness-$activation.o" "$out/runtime-$activation.o" \
        -lm -lpthread -ldl -o "$out/$name" >> "$out/$name-build.log" 2>&1
    test -s "$out/$name"
    nm -n "$out/harness-$activation.o" > "$out/$name-symbols.txt"
    otool -tvV "$out/harness-$activation.o" > "$out/$name-disassembly.txt"
    # Preserve linked code as well; source size is not executable-region size.
    nm -n "$out/$name" > "$out/$name-linked-symbols.txt"
    otool -tvV "$out/$name" > "$out/$name-linked-disassembly.txt"
done
{
    echo 'AI-authored normal-pipeline actual-source full-call scalar/SBCL harness; BUILD ONLY'
    echo "source=$source"
    echo "generator=$bender"
    echo "compiler=$cc"
    echo "flags=$flags"
    echo 'baseline_expected=12192618; parent verifies fresh baseline runtime/generator before invoking'
    echo 'native descriptors=4; Tier-A=0; publication=normal native_init; attachment=lazy first continue'
    echo 'scalar=1; weighted_numeric=0; s1a=1; s1b=3; s3lite=3; field_hint=1; eq_identity=1; s4=7'
    echo 'no PGO/autopgo; no poll removal; protocol config quantum/inherit/remaining=0; no runtime edits or optimization'
    echo 'timed: telemetry=0 activation=0 hook macro absent; activation: telemetry=1 raw exact-def hooks=1'
    echo 'N positive integer<=1000000; SCALE exactly0.25; copy cutoff2; root opaque rooted table'
    echo 'parent freezes N100000 SCALE0.25 REPS20 separately before all timed trials'
    echo "command=$out/scalar-sbcl-bender CASE native|interpreter N SCALE REPS $source"
    echo "activation=$out/scalar-sbcl-bender-activation CASE native|interpreter N SCALE REPS $source"
    echo 'PREFLIGHT_ONLY=1 makes exactly one full call, expected checksum outside timer, no clock reads'
    echo 'raw fixture banner is retained before child JSON on stdout; native_init diagnostics on stderr'
} > "$out/build-provenance.txt"
shasum -a 256 build/c/bender.c "$bender" "$source" \
    test/scalar-sbcl-bender.c test/scalar-sbcl-build.sh \
    tools/callgraph.ben tools/callgraph-native-lib.ben tools/callgraph-executors.ben \
    tools/loop-executor.ben tools/loop-executor-plan.ben tools/native-scalar-loop.ben \
    "$out/generated/native.c" "$out/generated/native-executors.txt" \
    "$out/runtime-0.o" "$out/runtime-1.o" "$out/harness-0.o" "$out/harness-1.o" \
    "$out/scalar-sbcl-bender" "$out/scalar-sbcl-bender-activation" > "$out/sha256.txt"
printf 'BUILD ONLY complete: %s\n' "$out"

#!/bin/sh
# AI-authored, user-directed BUILD ONLY: one image/binary for public and private.
# Parent supplies fresh generator/amalgamation, owns all child runs and timing.
set -eu
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo 'usage: sh test/native-private-call-bench-build.sh OUTDIR [SOURCE]' >&2
    exit 2
fi
out=$1
source=${2:-test/fixtures/native-private-call-bench.ben}
bender=${BENDER_TEST_BIN:-./build/bender}
cc=${CLANG:-clang}
case "$out" in /*) ;; *) out="$(pwd)/$out" ;; esac
case "$source" in /*) ;; *) source="$(pwd)/$source" ;; esac
case "$bender" in /*) ;; *) bender="$(pwd)/$bender" ;; esac
case $(uname -s):$(uname -m) in
    Darwin:arm64) ;;
    *) echo 'frozen private-call comparison requires Darwin arm64' >&2; exit 1 ;;
esac
[ ! -e "$out" ] || { echo "refusing existing output: $out" >&2; exit 1; }
[ -f "$source" ] || { echo "missing actual source: $source" >&2; exit 1; }
[ -x "$bender" ] || { echo "missing parent-built generator: $bender" >&2; exit 1; }
[ -f build/c/bender.c ] || { echo 'parent must freshly build build/c/bender.c first' >&2; exit 1; }
mkdir -p "$out"
export BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_PRIVATE_CALLS=1
export BENDER_NATIVE_SCALAR_LOOP=0 BENDER_NATIVE_NUMERIC_LOOP=0
export BENDER_NATIVE_SCALAR_RANGE=0 BENDER_NATIVE_SCALAR_WRITE_TAGS=0
export BENDER_NATIVE_S1A=1 BENDER_NATIVE_S1B=3 BENDER_NATIVE_S3LITE=3
export BENDER_NATIVE_FIELD_HINT=1 BENDER_NATIVE_EQ_IDENTITY=1 BENDER_NATIVE_S4=7
export BENDER_NATIVE_FORCE_DEOPT=0
unset BENDER_EXECUTOR_LEAF_MIN_CALLS BENDER_EXECUTOR_EDGE_MIN_CALLS
unset BENDER_NATIVE_NO_CONTINUATION BENDER_AUTO_PGO_ACTIVE BENDER_AUTO_PGO_MIN_CALLS
unset BENDER_PROFILE_OUT BENDER_PROFILE_STATS BENDER_PROFILE_DEF_FLUSH BENDER_PROFILE_WEAK_FUNC
unset BENDER_CODEGEN_LEGACY BENDER_CODEGEN_SUPEROPS BENDER_CODEGEN_COALESCE
# ONE ordinary emission, intact native_init and static sidecar registration.
"$bender" tools/callgraph.ben "$source" --emit-native-lib "$out/generated" \
    > "$out/emitter.stdout" 2> "$out/emitter.stderr"
gen=$out/generated
[ -s "$gen/native.c" ] || { echo 'missing normal native.c' >&2; exit 1; }
[ -f "$gen/native-names.txt" ] && [ ! -s "$gen/native-names.txt" ] || {
    echo 'expected zero Tier-A kernels' >&2; exit 1;
}
printf '%s\n' '1 private-bench-add' '2 private-bench-sub' '3 private-bench-mul' '4 private-bench-caller' \
    > "$out/expected-executors.txt"
cmp "$out/expected-executors.txt" "$gen/native-executors.txt" || {
    echo 'normal manifest differs from four exact source targets' >&2; exit 1;
}
[ ! -s "$gen/native-dispatch.txt" ] || { echo 'unexpected dispatch kernels' >&2; exit 1; }
[ "$(grep -c 'BENDER_NATIVE_PRIVATE_PREPARE_HOOK(1)' "$gen/native.c")" -eq 1 ]
[ "$(grep -c 'BENDER_NATIVE_PRIVATE_ARGS_HOOK(0)' "$gen/native.c")" -eq 3 ]
[ "$(grep -c 'BENDER_NATIVE_PRIVATE_TAKE_HOOK(3)' "$gen/native.c")" -eq 1 ]
[ "$(grep -c '(void)bender_native_private_register(&nx_' "$gen/native.c")" -eq 4 ]
grep -q 'nx_private_register_all();' "$gen/native.c"
flags='-O3 -g -ffp-contract=off -fno-fast-math -fno-lto -mcpu=apple-m1 -target arm64-apple-macosx26.0.0'
printf '%s\n' "$flags" > "$out/flags.txt"
"$cc" --version > "$out/compiler.txt"
uname -a > "$out/platform.txt"
git rev-parse HEAD > "$out/commit.txt"
git status --short > "$out/working-tree.txt"
for activation in 0 1; do
    name=private-call-bench
    if [ "$activation" = 1 ]; then name=$name-activation; fi
    # No chain-budget override, poll hooks, forced deopt, LTO or extra noinline:
    # the same producer-prescribed raw leaf helper serves both modes.
    "$cc" $flags -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_PRIVATE_CALLS=1 \
        -DBENDER_NATIVE_SCALAR_LOOP=0 -DBENDER_NATIVE_NUMERIC_LOOP=0 \
        -DBENDER_NATIVE_SCALAR_RANGE=0 -DBENDER_NATIVE_SCALAR_WRITE_TAGS=0 \
        "-DBENDER_NATIVE_TELEMETRY=$activation" -Isrc/include -Isrc/conf \
        -c build/c/bender.c -o "$out/runtime-$activation.o" > "$out/$name-build.log" 2>&1
    "$cc" $flags -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_PRIVATE_CALLS=1 \
        -DBENDER_NATIVE_SCALAR_LOOP=0 -DBENDER_NATIVE_NUMERIC_LOOP=0 \
        -DBENDER_NATIVE_SCALAR_RANGE=0 -DBENDER_NATIVE_SCALAR_WRITE_TAGS=0 \
        "-DBENDER_NATIVE_TELEMETRY=$activation" "-DPRIVATE_BENCH_ACTIVATION=$activation" \
        "-DPRIVATE_BENCH_NATIVE_C=\"$gen/native.c\"" -Isrc/include -Isrc/conf -Isrc/core \
        -c test/native-private-call-bench.c -o "$out/harness-$activation.o" \
        >> "$out/$name-build.log" 2>&1
    "$cc" $flags "$out/harness-$activation.o" "$out/runtime-$activation.o" \
        -lm -lpthread -ldl -o "$out/$name" >> "$out/$name-build.log" 2>&1
    test -s "$out/$name"
    nm -n "$out/harness-$activation.o" > "$out/$name-symbols.txt"
    otool -tvV "$out/harness-$activation.o" > "$out/$name-disassembly.txt"
    nm -n "$out/$name" > "$out/$name-linked-symbols.txt"
    otool -tvV "$out/$name" > "$out/$name-linked-disassembly.txt"
done
{
    echo 'AI-authored real cross-call ABI harness; ONE emitted image / timed binary; BUILD ONLY'
    echo "source=$source"
    echo "generator=$bender"
    echo "compiler=$cc"
    echo "flags=$flags"
    echo 'PRIVATE_CALLS=1 generation/CPP in both modes; public setter0, private setter1, interpreter setter0'
    echo 'normal native_init descriptor+sidecar publication=4; no Tier-A or synthetic registration'
    echo 'scalar/numeric/range/write_tags=0; S defaults1/3/3/7; production chain budget64; polls enabled'
    echo 'quantum/inherit/remaining=0; no profile/trace/deopt; retained boxed frames and 3 scheduled GC checks'
    echo 'timed telemetry0 hooks absent; activation telemetry1 exact source PREPARE1/ARGS0/TAKE3'
    echo 'untimed attachment_calls1 + preflight_calls1; timed_calls=CALLS; actual_calls=CALLS+2'
    echo 'PREFLIGHT_ONLY=1: cold+preflight full calls; actual_calls2; elapsed_nsnull; no clock reads/repeated call loop'
    echo 'cases add/sub/mul; fixed a2.25 b0.5; results5.75/4.75/3.625; checksum computed repeated double sum'
    echo 'parent protocol CALLS100000 eight balanced pairs three cases seed20261124; no tuning'
    echo "command=$out/private-call-bench add|sub|mul public|private|interpreter CALLS $source"
    echo "activation=$out/private-call-bench-activation add|sub|mul public|private|interpreter CALLS $source"
    echo 'whole-process counters include startup/load/cold/preflight; inner interval excludes them'
    echo 'source-answer stdout banner and native_init stderr diagnostics retained'
} > "$out/build-provenance.txt"
shasum -a 256 build/c/bender.c "$bender" "$source" test/native-private-call-bench.c \
    test/native-private-call-bench-build.sh src/core/native_private.c src/include/bender-native-private.h \
    tools/callgraph.ben tools/callgraph-native-lib.ben tools/callgraph-executors.ben \
    tools/native-private-call.ben tools/bytecode-private-call-verify.ben "$gen/native.c" \
    "$gen/native-executors.txt" "$out/runtime-0.o" "$out/runtime-1.o" \
    "$out/harness-0.o" "$out/harness-1.o" "$out/private-call-bench" \
    "$out/private-call-bench-activation" > "$out/sha256.txt"
printf 'BUILD ONLY complete: %s\n' "$out"

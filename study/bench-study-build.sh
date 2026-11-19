#!/bin/sh
# AI-authored build-only study entry point. No benchmark execution or tuning.
# Run from repository root after make; OUTDIR must not already exist.
set -eu
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo "usage: sh test/bench-study-build.sh OUTDIR [SOURCE]" >&2
    exit 2
fi
out=$1
source=${2:-test/bench-study-kernels.ben}
case "$out" in /*) ;; *) out="$(pwd)/$out" ;; esac
case "$source" in /*) ;; *) source="$(pwd)/$source" ;; esac
[ -f "$source" ] || { echo "missing source: $source" >&2; exit 1; }
[ ! -e "$out" ] || { echo "refusing existing output: $out" >&2; exit 1; }
[ -f build/c/bender.c ] || { echo "run make first (missing amalgamation)" >&2; exit 1; }
[ -x "${BENDER:-./build/bender}" ] || { echo "missing generator interpreter" >&2; exit 1; }
mkdir -p "$out"
export BENDER_NO_PROFILE=1
# Kill switches are fixed, not ambient performance tuning knobs. S1/S3/S4 keep
# committed defaults; no profiles, inferred ABI aliases, or continuation edges.
export BENDER_NATIVE_NUMERIC_LOOP=0
export BENDER_NATIVE_EXECUTORS=1
export BENDER_NATIVE_S1A=1 BENDER_NATIVE_S1B=1 BENDER_NATIVE_S3LITE=1
export BENDER_NATIVE_FIELD_HINT=1 BENDER_NATIVE_EQ_IDENTITY=1
unset BENDER_EXECUTOR_LEAF_MIN_CALLS BENDER_EXECUTOR_EDGE_MIN_CALLS
"${BENDER:-./build/bender}" test/bench-study-emit.ben "$source" "$out" > "$out/emitter.log" 2>&1
cc=${CC:-cc}
# Avoid fast-math/reassociation/FMA so the checksum gate is meaningful. Keep
# compiler flags identical across timing and activation except telemetry.
for telemetry in 0 1; do
    if [ "$telemetry" = 0 ]; then name=study-bender; else name=study-bender-activation; fi
    "$cc" -O3 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS \
        "-DBENDER_NATIVE_TELEMETRY=$telemetry" -Isrc/include -Isrc/conf \
        -c build/c/bender.c -o "$out/runtime-$telemetry.o" > "$out/$name-build.log" 2>&1
    "$cc" -O3 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS \
        "-DBENDER_NATIVE_TELEMETRY=$telemetry" -Isrc/include -Isrc/conf -Isrc/core \
        "-DSTUDY_NATIVE_C=\"$out/study-native.c\"" -c test/bench-study-bender.c \
        -o "$out/harness-$telemetry.o" >> "$out/$name-build.log" 2>&1
    "$cc" "$out/harness-$telemetry.o" "$out/runtime-$telemetry.o" \
        -lm -lpthread -ldl -o "$out/$name" >> "$out/$name-build.log" 2>&1
    # Preserve object symbol ranges and raw disassembly separately from binary
    # file sizes. nx_ID text symbols exclude shared VM/TLS/poll helper bodies.
    nm -n -S "$out/harness-$telemetry.o" > "$out/$name-symbols.txt" 2>&1 || \
        nm -n "$out/harness-$telemetry.o" > "$out/$name-symbols.txt" 2>&1
    if command -v llvm-objdump >/dev/null 2>&1; then
        llvm-objdump -d "$out/harness-$telemetry.o" > "$out/$name-disassembly.txt"
    elif command -v objdump >/dev/null 2>&1; then
        objdump -d "$out/harness-$telemetry.o" > "$out/$name-disassembly.txt"
    else
        echo "no objdump; parent must collect disassembly before measurements" > "$out/$name-disassembly-MISSING.txt"
    fi
done
{
    echo "AI-authored controlled frame-executor harness; build only, no executions"
    echo "source=$source"
    echo "compiler=$cc"
    "$cc" --version
    echo "compile_flags=-O3 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY={0,1}"
    echo "weighted_resident=0; no native_init; no registry publication; no PGO"
    echo "command=$out/study-bender CASE native|interpreter N SCALE REPS $source"
    echo "activation=$out/study-bender-activation CASE native|interpreter N SCALE REPS $source"
} > "$out/build-provenance.txt"
wc -c "$out/study-bender" "$out/study-bender-activation" "$out/study-native.c" \
      "$out/harness-0.o" "$out/runtime-0.o" > "$out/file-sizes.txt"
# Native symbol byte sizes must come from the target's actual symbol ranges,
# not C source lengths or the bytecode word count. Parent performs that audit.
printf '%s\n' "$out"

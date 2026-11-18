#!/bin/sh
# AI-authored, build only. Same emitted descriptors in all four arms.
set -eu
[ "$#" -eq 2 ] || { echo 'usage: sh test/native-scalar-tail-bench-build.sh NEW_OUTDIR PIPELINE_1' >&2; exit 2; }
[ "$(uname -s):$(uname -m)" = Darwin:arm64 ]
out=$1; input=$2
case "$out" in /*) ;; *) out=$PWD/$out ;; esac
[ ! -e "$out" ]; mkdir "$out"
cp test/fixtures/native-scalar-tail.ben "$out/source.ben"
cp test/native-scalar-tail-bench.c "$out/driver.c"
cp "$input/native.c" "$input/native-executors.txt" "$input/native-names.txt" "$out/"
cp build/c/bender.c "$out/runtime.c"
[ ! -s "$out/native-names.txt" ]
grep -q '1 residency-tail-linear' "$out/native-executors.txt"
grep -q '2 residency-tail-branch' "$out/native-executors.txt"
grep -q BENDER_NATIVE_SCALAR_TAIL_HOOK "$out/native.c"
cc=${CC:-/usr/bin/clang}
flags='-O3 -g -ffp-contract=off -fno-fast-math -fno-lto -mcpu=apple-m1 -target arm64-apple-macosx26.0.0'
"$cc" --version >"$out/compiler.txt"
printf '%s\n' "$flags" >"$out/flags.txt"
sysctl -n hw.model machdep.cpu.brand_string >"$out/host.txt"
sw_vers >"$out/os.txt"
for attr in 0 1; do
    "$cc" $flags -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=$attr -Isrc/include -Isrc/conf \
        -c "$out/runtime.c" -o "$out/runtime-$attr.o" >"$out/runtime-$attr.log" 2>&1
    for setting in 0 1; do
        "$cc" $flags -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=$attr \
            -DBENDER_NATIVE_SCALAR_LOOP=1 -DBENDER_NATIVE_SCALAR_LOOP_TAIL=$setting \
            -DTAIL_ATTRIBUTION=$attr "-DTAIL_NATIVE_C=\"$out/native.c\"" \
            -Isrc/include -Isrc/conf -Isrc/core "$out/driver.c" "$out/runtime-$attr.o" \
            -lm -lpthread -ldl -o "$out/tail-$attr-$setting" >"$out/build-$attr-$setting.log" 2>&1
        nm -n "$out/tail-$attr-$setting" >"$out/symbols-$attr-$setting.txt"
    done
done
printf 'Build only: %s\n' "$out"

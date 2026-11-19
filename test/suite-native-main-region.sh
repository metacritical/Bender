#!/bin/sh
# AI-authored original-AOT boxed main/captured-call correctness; no timing.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/main-region-XXXXXXXX")
echo "boxed main evidence: $root"
export BENDER_NO_PROFILE=1 BENDER_NATIVE_MAIN_REGION=1 BENDER_NATIVE_EXECUTORS=1
./build/bender test/native-main-selection.ben
./build/bender tools/callgraph.ben bench/benchmarksgame/mandelbrot.ben --emit-native-lib "$root/generated" >"$root/emit.log" 2>&1
for mode in ordinary nonnanbox nointerrupt portable sanitized; do
 flags='-DBENDER_NATIVE_EXECUTORS'
 case "$mode" in nonnanbox)flags="$flags -DBENDER_NO_NANBOX";; nointerrupt)flags="$flags -DBENDER_NO_INTERPRETER_INTERRUPT";; portable)flags="$flags -DBENDER_NO_COMPUTED_GOTOS";; sanitized)flags="$flags -fsanitize=address,undefined -fno-omit-frame-pointer";; esac
 cc -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf $flags -c build/c/bender.c -o "$root/$mode.o" >"$root/$mode-build.log" 2>&1
 cc -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core $flags "-DMAIN_NATIVE_C=\"$root/generated/native.c\"" test/native-main-region.c "$root/$mode.o" -lm -lpthread -ldl -o "$root/$mode" >>"$root/$mode-build.log" 2>&1
 "$root/$mode" bench/benchmarksgame/mandelbrot.ben >"$root/$mode.log" 2>&1;cat "$root/$mode.log"
done
echo "boxed main matrix passed: $root"

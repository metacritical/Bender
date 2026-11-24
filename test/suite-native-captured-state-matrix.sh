#!/bin/sh
# AI-authored captured-state strict FP, portable and sanitizer matrix.
# Caller builds build/bender and build/c/bender.c first. No benchmarks.
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d "${TMPDIR:-/tmp}/captured-matrix.XXXXXXXX")
export BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_CAPTURED_STATE_LEAF=1
./build/bender tools/callgraph.ben bench/benchmarksgame/fasta.ben --emit-native-lib "$tmp/generated" >"$tmp/emit.log" 2>&1
for mode in portable nonnanbox sanitized; do
    case "$mode" in
      portable) flags='-DBENDER_NO_COMPUTED_GOTOS' ;;
      nonnanbox) flags='-DBENDER_NO_NANBOX' ;;
      sanitized) flags='-fsanitize=address,undefined -fno-omit-frame-pointer' ;;
    esac
    ${CC:-cc} -O1 -g -ffp-contract=off -fno-fast-math -DBENDER_NATIVE_EXECUTORS $flags \
      -I src/include -I src/conf -c build/c/bender.c -o "$tmp/$mode-runtime.o" >"$tmp/$mode-build.log" 2>&1
    ${CC:-cc} -O1 -g -ffp-contract=off -fno-fast-math -Wno-unknown-pragmas -DBENDER_NATIVE_EXECUTORS $flags \
      -I src/include -I src/conf -I src/core -DNATIVE_EXECUTOR_C="\"$tmp/generated/native.c\"" \
      test/native-captured-production.c "$tmp/$mode-runtime.o" -lm -lpthread -ldl -o "$tmp/$mode" >>"$tmp/$mode-build.log" 2>&1
    "$tmp/$mode" >"$tmp/$mode.log" 2>&1
    echo "captured-state $mode passed"
done
echo "AI-authored captured-state matrix artifacts: $tmp"

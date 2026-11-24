#!/bin/sh
# AI-authored narrow fail-closed containment gate; no handoff implementation.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/cfun-contained-XXXXXXXX")
echo "contained direct-C evidence: $root"
${CC:-cc} -O2 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf -Isrc/core test/native-cfun-contained.c build/libbender.a -lm -lpthread -ldl -o "$root/test" >"$root/build.log" 2>&1
for mode in off individual combined-only both;do
 case "$mode" in off)a=0;b=0;;individual)a=1;b=0;;combined-only)a=0;b=1;;both)a=1;b=1;;esac
 BENDER_NATIVE_MAIN_REGION=1 BENDER_NATIVE_MAIN_CFUN="$a" BENDER_NATIVE_MAIN_REGION_V2="$b" BENDER_NO_PROFILE=1 "$root/test" >"$root/$mode.log" 2>&1
 cat "$root/$mode.log"
done
# Check the real whole-unit generator across all division-control combinations.
for div in 0 1; do for v2 in 0 1; do for strict in 0 1; do
 BENDER_NATIVE_MAIN_REGION=1 BENDER_NATIVE_MAIN_DIV="$div" BENDER_NATIVE_MAIN_CFUN=1 BENDER_NATIVE_MAIN_REGION_V2="$v2" BENDER_NATIVE_STRICT_DIV="$strict" BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 ./build/bender tools/callgraph.ben bench/benchmarksgame/mandelbrot.ben --emit-native-lib "$root/generated-$div-$v2-$strict" >"$root/emit-$div-$v2-$strict.log" 2>&1
 python3 - "$root/generated-$div-$v2-$strict/native.c" <<'PYCODE'
from pathlib import Path
import sys
s=Path(sys.argv[1]).read_text()
assert 'bender_native_cfun_call(' not in s
assert 'NX_BOUNDARY(60); /* VM owns effect/divide */' in s
assert 'NX_BOUNDARY(44); /* VM owns effect/divide */' in s
assert 'nxdiv_right_' not in s
PYCODE
done; done; done
printf 'contained direct-C and divide shape matrix passed: %s\n' "$root"

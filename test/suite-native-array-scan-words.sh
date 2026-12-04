#!/bin/sh
# AI-authored offline proof of read-only ARM64 array scanning.
set -eu
case $(uname -s):$(uname -m) in
  Darwin:arm64) ;;
  *) echo 'raw scan test requires arm64 macOS' >&2; exit 1 ;;
esac
: "${BENDER_AOT_TEST_ROOT:?use a private test root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-array-scan-words-XXXXXXXX")
export BENDER_NO_PROFILE=1
./build/bender test/native-array-scan-words-emit.ben "$root"
${CC:-cc} -O2 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS \
  -Isrc/include -Isrc/core -Isrc/conf -Itest \
  "-DNATIVE_SCAN_GLUE=\"$root/scan-glue.h\"" test/native-array-scan-words.c \
  build/libbender.a -lm -lpthread -ldl -o "$root/probe"
"$root/probe" "$root/qsort.ben"

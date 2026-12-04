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
${CC:-cc} -O3 -g -ffp-contract=off -fno-fast-math -fno-lto -DBENDER_NATIVE_EXECUTORS \
  -Isrc/include -Isrc/core -Isrc/conf -Itest \
  "-DNATIVE_SCAN_GLUE=\"$root/scan-glue.h\"" test/native-array-scan-words.c \
  build/libbender.a -lm -lpthread -ldl -o "$root/probe"
${CC:-cc} --version > "$root/compiler.txt"
shasum -a 256 build/libbender.a test/native-array-scan-words.c test/suite-native-array-scan-words.sh \
  tools/native-backend-arm64-array-scan.ben tools/native-backend-arm64-words.ben \
  "$root/probe" "$root/scan-glue.h" "$root/qsort.ben" > "$root/sha256.txt"
"$root/probe" "$root/qsort.ben"
printf 'scan probe artifacts: %s\n' "$root"

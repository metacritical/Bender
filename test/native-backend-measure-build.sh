#!/bin/sh
# AI-authored offline measurement build ONLY: never runs the resulting driver.
# Parent must first pass the frozen correctness gate and freeze trial protocol.
# All three backend objects and the common driver/runtime use O3, strict FP,
# no LTO, uniform instrumentation=false, and the real production poll service.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
bender=${BENDER_TEST_BIN:-./build/bender}
clang=${CLANG:-clang}
case $(uname -s):$(uname -m) in
  Darwin:arm64) ;;
  *) echo 'offline ARM64 measurement currently requires Darwin arm64' >&2; exit 1 ;;
esac
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-backend-measure-XXXXXXXX")
export BENDER_NO_PROFILE=1 BENDER_NATIVE_NUMERIC_LOOP=0 BENDER_NATIVE_SCALAR_LOOP=0
printf 'AI-authored measurement build artifacts: %s\n' "$root"
printf '%s\n' '-O3 -g -ffp-contract=off -fno-fast-math -fno-lto -mcpu=apple-m1 -target arm64-apple-macosx26.0.0 -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=0' > "$root/flags.txt"
"$clang" --version > "$root/compiler.txt"
uname -a > "$root/platform.txt"
"$bender" test/native-backend-prototype-emit.ben "$root" 0 raw mandel deferred > "$root/emission.log" 2>&1
"$bender" test/native-backend-pisum-emit.ben "$root" 0 > "$root/pisum-emission.log" 2>&1
# Driver-only provenance: -### records effective CPU/features without compiling
# or executing an additional object. Same fixed target/CPU applies to all inputs.
for extension in c ll S; do
  "$clang" -### -O3 -g -ffp-contract=off -fno-fast-math -fno-lto \
    -mcpu=apple-m1 -target arm64-apple-macosx26.0.0 -Itest \
    -c "$root/region-0.$extension" -o "$root/effective-$extension.o" \
    > "$root/effective-$extension-command.txt" 2>&1
done
# Link the four scalar fixtures, the canonical Mandelbrot region and the
# correctness-only supplemental regions referenced by the generated glue.
k=0
while [ "$k" -lt 11 ]; do
  "$clang" -O3 -g -ffp-contract=off -fno-fast-math -fno-lto -mcpu=apple-m1 -target arm64-apple-macosx26.0.0 -Itest \
    -c "$root/region-$k.c" -o "$root/c-$k.o" > "$root/c-$k-build.log" 2>&1
  "$clang" -O3 -g -ffp-contract=off -fno-fast-math -fno-lto -mcpu=apple-m1 -target arm64-apple-macosx26.0.0 \
    -c "$root/region-$k.ll" -o "$root/llvm-$k.o" > "$root/llvm-$k-build.log" 2>&1
  "$clang" -O3 -g -ffp-contract=off -fno-fast-math -fno-lto -mcpu=apple-m1 -target arm64-apple-macosx26.0.0 \
    -c "$root/region-$k.S" -o "$root/arm-$k.o" > "$root/arm-$k-build.log" 2>&1
  for backend in c llvm arm; do
    test -s "$root/$backend-$k.o"
    nm "$root/$backend-$k.o" > "$root/$backend-$k-symbols.txt"
    grep -q "_backend_${backend}_$k" "$root/$backend-$k-symbols.txt"
    otool -tvV "$root/$backend-$k.o" > "$root/$backend-$k-disassembly.txt"
  done
  k=$((k+1))
done
"$clang" -O3 -g -ffp-contract=off -fno-fast-math -fno-lto -mcpu=apple-m1 -target arm64-apple-macosx26.0.0 \
  -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=0 -Isrc/include -Isrc/conf \
  -c build/c/bender.c -o "$root/runtime.o" > "$root/runtime-build.log" 2>&1
"$clang" -O3 -g -ffp-contract=off -fno-fast-math -fno-lto -mcpu=apple-m1 -target arm64-apple-macosx26.0.0 \
  -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=0 -DNB_RAW=1 -DNB_MANDEL=1 \
  -Isrc/include -Isrc/conf -Isrc/core -Itest \
  "-DNATIVE_BACKEND_GLUE=\"$root/glue.c\"" \
  test/native-backend-measure.c "$root/runtime.o" \
  "$root"/c-*.o "$root"/llvm-*.o "$root"/arm-*.o \
  -lm -lpthread -ldl -o "$root/native-backend-measure" > "$root/driver-build.log" 2>&1
"$clang" -O3 -g -ffp-contract=off -fno-fast-math -fno-lto -mcpu=apple-m1 -target arm64-apple-macosx26.0.0 \
  -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=0 -Isrc/include -Isrc/conf -Isrc/core -Itest \
  "-DNATIVE_BACKEND_GLUE=\"$root/pisum-glue.c\"" test/native-backend-pisum.c "$root/runtime.o" \
  -lm -lpthread -ldl -o "$root/native-backend-pisum" > "$root/pisum-build.log" 2>&1
nm "$root/native-backend-measure" > "$root/linked-symbols.txt"
otool -tvV "$root/native-backend-measure" > "$root/linked-disassembly.txt"
shasum -a 256 test/native-backend-measure.c test/native-backend-measure-build.sh \
  test/native-backend-prototype-emit.ben test/native-backend-state.h test/native-backend-map.h \
  test/fixtures/native-scalar-loop.ben tools/native-backend-common.ben \
  tools/native-backend-c.ben tools/native-backend-llvm.ben tools/native-backend-arm64.ben tools/native-backend-arm64-words.ben \
  tools/native-backend-arm64-carry.ben tools/native-backend-strip-contract.ben \
  tools/native-backend-arm64-strip.ben tools/bytecode-write-tags.ben \
  tools/native-scalar-strip.ben test/native-backend-pisum-emit.ben test/native-backend-pisum.c \
  "$root/native-backend-pisum" "$root/pisum-glue.c" "$root/pisum.ben" \
  "$root/native-backend-measure" "$root/mandel.ben" "$root/glue.c" \
  "$root"/region-*.c "$root"/region-*.ll "$root"/region-*.S \
  "$root"/region-*-metadata.jdn > "$root/sha256.txt"
printf 'BUILD ONLY complete; executable: %s/native-backend-measure\n' "$root"
printf 'CLI: CASE BACKEND N SCALE REPS SOURCE; parent owns all frozen-protocol trials.\n'
printf 'Mandelbrot CLI: --grid SOURCE {c|raw|carry|deferred}\n'
printf 'Canonical pisum executable: %s/native-backend-pisum\n' "$root"
printf 'Pisum CLI: SOURCE {c|raw|carry|batched}\n'

#!/bin/sh
# AI-authored offline correctness gate. Parent builds bender/amalgamation first.
# No NDEBUG, timing, tool installation, or production dispatch changes.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-backend-prototype-XXXXXXXX")
bender=${BENDER_TEST_BIN:-./build/bender}
clang=${CLANG:-clang}
export BENDER_NO_PROFILE=1 BENDER_NATIVE_NUMERIC_LOOP=0 BENDER_NATIVE_SCALAR_LOOP=0
printf 'native backend correctness evidence: %s\n' "$root"
case $(uname -s):$(uname -m) in
  Darwin:arm64) ;;
  *) echo 'direct ARM64 prototype currently requires Darwin arm64' >&2; exit 1 ;;
esac
compile_regions() {
  k=0
  while [ "$k" -lt 11 ]; do
    "$clang" -O1 -g -ffp-contract=off -Itest -include "$root/poll-declaration.h" -c "$artifacts/region-$k.c" -o "$artifacts/c-$k.o" > "$artifacts/c-$k-build.log" 2>&1
    "$clang" -O1 -g -ffp-contract=off -c "$artifacts/region-$k.ll" -o "$artifacts/llvm-$k.o" > "$artifacts/llvm-$k-build.log" 2>&1
    "$clang" -g -c "$artifacts/region-$k.S" -o "$artifacts/arm-$k.o" > "$artifacts/arm-$k-build.log" 2>&1
    for backend in c llvm arm; do
      test -s "$artifacts/$backend-$k.o"
      otool -tvV "$artifacts/$backend-$k.o" > "$artifacts/$backend-$k-disassembly.txt"
      nm "$artifacts/$backend-$k.o" > "$artifacts/$backend-$k-symbols.txt"
      grep -q "_backend_${backend}_$k" "$artifacts/$backend-$k-symbols.txt"
    done
    k=$((k+1))
  done
}
build_case() {
  name=$1
  shift
  "$clang" -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS "$@" \
    -Isrc/include -Isrc/conf -c build/c/bender.c -o "$root/runtime-$name.o" > "$root/$name-build.log" 2>&1
  "$clang" -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS -DNB_ABI_TEST=1 -DNB_RAW=1 -DNB_MANDEL=1 "$@" \
    -Isrc/include -Isrc/conf -Isrc/core -Itest \
    "-DNATIVE_BACKEND_GLUE=\"$artifacts/glue.c\"" test/native-backend-prototype.c \
    "$root/runtime-$name.o" "$artifacts"/c-*.o "$artifacts"/llvm-*.o "$artifacts"/arm-*.o \
    "$root/abi.o" $poll_object -lm -lpthread -ldl -o "$root/$name" >> "$root/$name-build.log" 2>&1
  "$root/$name" test/fixtures/native-scalar-loop.ben "$artifacts/mandel.ben" > "$root/$name.log" 2>&1
  cat "$root/$name.log"
  otool -tvV "$root/$name" > "$root/$name-linked-disassembly.txt"
  case $name in
    default|sanitized|clobber)
      "$clang" -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS "$@" \
        -Isrc/include -Isrc/conf -Isrc/core -Itest "-DNATIVE_BACKEND_GLUE=\"$root/pisum-glue.c\"" \
        test/native-backend-pisum.c "$root/runtime-$name.o" $poll_object \
        -lm -lpthread -ldl -o "$root/pisum-$name" > "$root/pisum-$name-build.log" 2>&1
      "$root/pisum-$name" "$root/pisum.ben" > "$root/pisum-$name.log" 2>&1
      cat "$root/pisum-$name.log"
      ;;
  esac
}
printf 'extern int nb_clobber_poll(int);\n' > "$root/poll-declaration.h"
"$clang" -g -c test/native-backend-abi.S -o "$root/abi.o"
poll_object=
artifacts=$root
"$bender" test/native-backend-pisum-emit.ben "$root" > "$root/pisum-emission.log" 2>&1
"$bender" test/native-backend-prototype-emit.ben "$artifacts" 1 raw mandel deferred > "$artifacts/emission.log" 2>&1
compile_regions
build_case default -DBENDER_QUANTUM_BUDGET=2
build_case portable -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_COMPUTED_GOTOS
build_case nonnanbox -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_NANBOX
build_case nointerrupt -DBENDER_NO_INTERPRETER_INTERRUPT
# Sanitizers cover C glue/runtime. Foreign regions additionally have state and
# register canaries plus exact frontier comparisons and independent ABI review.
build_case sanitized -DBENDER_QUANTUM_BUDGET=2 -fsanitize=address,undefined -fno-omit-frame-pointer
# Explicit false is a generation option for all backends, not a C macro.
artifacts=$root/uninstrumented-regions
mkdir "$artifacts"
"$bender" test/native-backend-prototype-emit.ben "$artifacts" 0 raw mandel deferred > "$artifacts/emission.log" 2>&1
compile_regions
build_case uninstrumented -DBENDER_QUANTUM_BUDGET=2
# Private copies redirect only generated region polls; the actual runtime and
# existing inline reference retain the real poll. The shim calls that same poll
# then destroys every permitted caller-clobbered integer/FP/vector register.
artifacts=$root/clobber-regions
mkdir "$artifacts"
cp "$root/glue.c" "$artifacts/glue.c"
cp "$root/mandel.ben" "$artifacts/mandel.ben"
k=0
while [ "$k" -lt 11 ]; do
  for extension in c ll S; do
    sed 's/bender_native_poll/nb_clobber_poll/g' "$root/region-$k.$extension" > "$artifacts/region-$k.$extension"
  done
  k=$((k+1))
done
"$clang" -g -c test/native-backend-clobber-poll.S -o "$root/clobber-poll.o"
poll_object=$root/clobber-poll.o
compile_regions
build_case clobber -DBENDER_QUANTUM_BUDGET=2 -DNB_CLOBBER_POLL=1
printf 'native backend correctness matrix passed: %s\n' "$root"

#!/bin/sh
# AI-authored focused exact-strip replay; full gates are a separate runner's job.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/tvec-strips-XXXXXXXX")
# Compile each runtime configuration once; both emitter arms use it.
for mode in count reject nointerrupt gc; do
 flags='-DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1'
 test "$mode" != nointerrupt || flags="$flags -DBENDER_NO_INTERPRETER_INTERRUPT"
 cc -O1 -g -ffp-contract=off $flags -Isrc/include -Isrc/conf -c build/c/bender.c -o "$root/$mode.o"
done
for normalize in 0 1; do
BENDER_NATIVE_TVEC_REGION_INLINE_NORMALIZE=$normalize BENDER_NATIVE_TVEC=1 BENDER_NATIVE_TVEC_REGION=1 BENDER_NATIVE_TVEC_STRIPS=1 BENDER_NATIVE_EXECUTORS=1 \
 ./build/bender tools/callgraph.ben test/fixtures/native-tvec-region-quantum.ben --emit-native-lib "$root/quantum-$normalize" > "$root/generate-$normalize.log" 2>&1
if test "$normalize" = 1; then
 test "$(grep -c 'nx_tv_region_normalize_f64' "$root/quantum-$normalize/native.c")" -ge 2
else
 ! grep -q 'nx_tv_region_normalize_f64' "$root/quantum-$normalize/native.c"
fi
for mode in count reject nointerrupt gc; do
 flags='-DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1'
 case $mode in
 count) extra=-DEXPECT_STRIPS ;;
 gc) extra='-DEXPECT_STRIPS -DCOLLECT_STRIP_BOUNDARIES -fsanitize=address,undefined -fno-omit-frame-pointer' ;;
 reject) extra=-DREJECT_STRIP_CAPABILITY ;;
 nointerrupt) flags="$flags -DBENDER_NO_INTERPRETER_INTERRUPT"; extra= ;;
 esac
 cc -O1 -g -ffp-contract=off $flags $extra -Isrc/include -Isrc/conf -Isrc/core \
  "-DNATIVE_EXECUTOR_C=\"$root/quantum-$normalize/native.c\"" test/native-tvec-region-quantum.c "$root/$mode.o" \
  -lm -ldl -lpthread -o "$root/$mode-run"
 ASAN_OPTIONS=detect_leaks=0 "$root/$mode-run"
done
done
echo "strip focused artifacts: $root"

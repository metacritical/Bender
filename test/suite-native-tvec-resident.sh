#!/bin/sh
# AI-authored focused resident differential driver; full gates run separately.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/tvec-resident-XXXXXXXX")
for fixture in native-tvec-access native-tvec-resident; do
 ./build/bender "test/fixtures/$fixture.ben" > "$root/$fixture.vm"
 for mode in 0 1; do
  # Explicit compilation supports a source worktree without an installed header.
  BENDER_NATIVE_TVEC=1 BENDER_NATIVE_TVEC_REGION=$mode BENDER_NATIVE_EXECUTORS=1 \
    ./build/bender --aot "test/fixtures/$fixture.ben" --native --no-auto-pgo -o "$root/$fixture-$mode" > "$root/$fixture-$mode.log" 2>&1 || test -f "$root/$fixture-$mode.c"
  cc -O2 -ffp-contract=off -DBENDER_AOT_NATIVE_INIT -DBENDER_NATIVE_EXECUTORS \
    -Isrc/include -Isrc/conf "$root/$fixture-$mode.c" "$root/$fixture-$mode-native/native.c" \
    build/libbender.a -lm -ldl -lpthread -o "$root/$fixture-$mode-run"
  "$root/$fixture-$mode-run" > "$root/$fixture-$mode.out"
  sed '/^image-executor /d; /^native_init: /d' "$root/$fixture-$mode.out" > "$root/$fixture-$mode.body"
  cmp "$root/$fixture.vm" "$root/$fixture-$mode.body"
 done
done
# The C replay driver uses the generated quantum fixture's nx_1/nx_2 records.
# Compare generated C with the flag absent and explicitly disabled. Strip
# the inherited variable for the default run, even if the caller set it.
env -u BENDER_NATIVE_TVEC_REGION_INLINE_NORMALIZE BENDER_NATIVE_TVEC=1 BENDER_NATIVE_TVEC_REGION=1 BENDER_NATIVE_EXECUTORS=1 \
 ./build/bender tools/callgraph.ben test/fixtures/native-tvec-region-quantum.ben --emit-native-lib "$root/default-quantum" > "$root/default.log" 2>&1
for normalize in 0 1; do
 BENDER_NATIVE_TVEC_REGION_INLINE_NORMALIZE=$normalize BENDER_NATIVE_TVEC=1 BENDER_NATIVE_TVEC_REGION=1 BENDER_NATIVE_EXECUTORS=1 \
  ./build/bender tools/callgraph.ben test/fixtures/native-tvec-region-quantum.ben --emit-native-lib "$root/quantum-$normalize" > "$root/quantum-$normalize.log" 2>&1
done
cmp "$root/default-quantum/native.c" "$root/quantum-0/native.c"
# Require both a definition and at least one emitted use, not just parity via
# an unchanged fallback. This is the agreed emitter-level activation marker.
test "$(grep -c 'nx_tv_region_normalize_f64' "$root/quantum-1/native.c")" -ge 2
! grep -q 'nx_tv_region_normalize_f64' "$root/quantum-0/native.c"
cc -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1 \
 -Isrc/include -Isrc/conf -c build/c/bender.c -o "$root/runtime.o"
for normalize in 0 1; do
 cc -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1 \
  -Isrc/include -Isrc/conf -Isrc/core "-DNATIVE_EXECUTOR_C=\"$root/quantum-$normalize/native.c\"" \
  test/native-tvec-region-quantum.c "$root/runtime.o" -lm -ldl -lpthread -o "$root/quantum-$normalize-run"
 "$root/quantum-$normalize-run"
done
BENDER_NATIVE_TVEC=1 BENDER_NATIVE_TVEC_REGION=0 BENDER_NATIVE_EXECUTORS=1 \
 ./build/bender tools/callgraph.ben test/fixtures/native-tvec-region-quantum.ben --emit-native-lib "$root/boxed-quantum" > "$root/boxed-quantum.log" 2>&1
cc -O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1 -DEXPECT_BOXED \
 -Isrc/include -Isrc/conf -Isrc/core "-DNATIVE_EXECUTOR_C=\"$root/boxed-quantum/native.c\"" \
 test/native-tvec-region-quantum.c "$root/runtime.o" -lm -ldl -lpthread -o "$root/boxed-quantum-run"
"$root/boxed-quantum-run"
./build/bender test/native-tvec-region-refusal.ben
echo "resident sources and exact quantum replay: $root"

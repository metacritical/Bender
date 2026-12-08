#!/bin/sh
# AI-authored focused first-step native differential and boundary census.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/tvec-access-XXXXXXXX")
fixture=test/fixtures/native-tvec-access.ben
./build/bender "$fixture" > "$root/vm.log"
for mode in 0 1; do
  BENDER_NATIVE_TVEC=$mode BENDER_NATIVE_EXECUTORS=1 ./build/bender \
    --aot "$fixture" --native --no-auto-pgo --native-telemetry -o "$root/image-$mode" > "$root/build-$mode.log" 2>&1
  "$root/image-$mode" > "$root/native-$mode.log" 2>&1
  sed '/^image-executor /d; /^native_init: /d' "$root/native-$mode.log" > "$root/body-$mode.log"
  diff -u "$root/vm.log" "$root/body-$mode.log"
done
# Executor 7 is the 20000-iteration dot loop: two reads per iteration.
grep -q '^image-executor 7 .*vmexits=40001$' "$root/native-0.log"
grep -q '^image-executor 7 .*vmexits=1$' "$root/native-1.log"
echo "native tvec access differential and count census passed: $root"

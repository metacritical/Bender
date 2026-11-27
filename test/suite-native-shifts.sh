#!/bin/sh
# AI-authored: compare the actual generated executors with the interpreter.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-shifts-XXXXXXXX")
export BENDER_NO_PROFILE=1
./build/bender test/fixtures/native-shift-boundary.ben > "$root/vm.out"
BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot test/fixtures/native-shift-boundary.ben --native --no-auto-pgo -o "$root/image" > "$root/build.log" 2>&1
for name in left right unsigned left-imm right-imm unsigned-imm; do
  grep -q " $name$" "$root/image-native/native-executors.txt"
done
"$root/image" --work-profile "$root/profile.json" > "$root/native.out" 2> "$root/native.err"
! grep -q 'registration refused' "$root/native.err"
grep -Eq '"native_entries":[1-9][0-9]*' "$root/profile.json"
cmp "$root/vm.out" "$root/native.out"
echo 'native shift boundary parity passed'

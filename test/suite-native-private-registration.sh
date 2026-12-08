#!/bin/sh
# AI-authored regression: a private (defn-) function of an imported module must
# get its descriptor from the REAL loaded function (tools/callgraph.ben
# register-real-import-functions), not only from the one-thunk analysis copy.
# The analysis copy's constant table differs from the live function's, so a
# descriptor built from it never matches at attach time and the executor never
# runs. The importer here names only the public `run`, so this also pins that
# `:only` does not filter private functions out of the real registration.
#
# Requires a NATIVE_EXECUTORS=1 build, run from the repository root:
#   make NATIVE_EXECUTORS=1 test-native-private-registration
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-private-XXXXXXXX")
export BENDER_NO_PROFILE=1
echo "native private-registration evidence: $root"
fx=test/fixtures
cp $fx/native-private-lib.ben $fx/native-private-mid.ben $fx/native-private-main.ben "$root/"
bender=$(pwd)/build/bender
BENDER_NATIVE_EXECUTORS=1 "$bender" --aot "$root/native-private-main.ben" --native \
    --no-auto-pgo --native-telemetry -o "$root/image" > "$root/image-build.log" 2>&1 || {
    cat "$root/image-build.log" >&2; exit 1; }
manifest="$root/image-native/native-executors.txt"
id=$(awk '$2 == "pv-spin" { print $1 }' "$manifest")
test -n "$id" || { echo "pv-spin has no executor descriptor" >&2
    cat "$manifest" >&2; exit 1; }
# A second importer holds the library's `run` as a private alias. It must not
# be registered again: one descriptor per function, or attachment is ambiguous.
runs=$(awk '$2 == "run" { n++ } END { print n + 0 }' "$manifest")
test "$runs" = 1 || { echo "run has $runs executor descriptors (want exactly 1)" >&2
    cat "$manifest" >&2; exit 1; }
runid=$(awk '$2 == "run" { print $1 }' "$manifest")
"$bender" "$root/native-private-main.ben" > "$root/vm.out" 2>&1
PRIVATE_EXECUTOR_ID="$id" RUN_EXECUTOR_ID="$runid" "$root/image" > "$root/image.out" 2>&1 || {
    cat "$root/image.out" >&2
    echo "executors did not attach and run (pv-spin $id, run $runid)" >&2; exit 1; }
grep -E '^(private|run)-executor ' "$root/image.out"
grep '^result ' "$root/image.out" > "$root/image.result"
cmp "$root/image.result" "$root/vm.out"
echo "native private-registration passed: $root"

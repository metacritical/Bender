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
cp $fx/native-private-lib.ben $fx/native-private-main.ben "$root/"
bender=$(pwd)/build/bender
BENDER_NATIVE_EXECUTORS=1 "$bender" --aot "$root/native-private-main.ben" --native \
    --no-auto-pgo -o "$root/image" > "$root/image-build.log" 2>&1 || {
    cat "$root/image-build.log" >&2; exit 1; }
id=$(awk '$2 == "pv-spin" { print $1 }' "$root/image-native/native-executors.txt")
test -n "$id" || { echo "pv-spin has no executor descriptor" >&2
    cat "$root/image-native/native-executors.txt" >&2; exit 1; }
"$bender" "$root/native-private-main.ben" > "$root/vm.out" 2>&1
PRIVATE_EXECUTOR_ID="$id" "$root/image" > "$root/image.out" 2>&1 || {
    cat "$root/image.out" >&2
    echo "private executor did not attach and run (id $id)" >&2; exit 1; }
grep '^private-executor ' "$root/image.out"
grep '^result ' "$root/image.out" > "$root/image.result"
cmp "$root/image.result" "$root/vm.out"
echo "native private-registration passed: $root"

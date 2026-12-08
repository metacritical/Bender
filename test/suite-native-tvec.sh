#!/bin/sh
# AI-authored core/tvec native-executor gate (flat-typed-vectors-design.md
# commit 1). Requires a NATIVE_EXECUTORS=1 build; run through
#   make NATIVE_EXECUTORS=1 test-native-tvec   (a prerequisite of test-executors)
# Executors must be emitted for the tvec loops of test/fixtures/native-tvec.ben,
# and the native image, where no tvec access has a fast path (reads, puts and
# length exit to the VM; a callable (v i) takes the generic call ladder), must
# print exactly what the VM prints, errors included.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-tvec-XXXXXXXX")
export BENDER_NO_PROFILE=1
echo "native tvec evidence: $root"
fixture=test/fixtures/native-tvec.ben
./build/bender "$fixture" > "$root/vm.log"
BENDER_NATIVE_EXECUTORS=1 ./build/bender tools/callgraph.ben "$fixture" \
    --emit-native-lib "$root/generated" > "$root/emitter.log" 2>&1
id=0
for f in tvec-in-sum tvec-get-sum tvec-call-sum tvec-put-loop tvec-length-loop; do
    id=$((id + 1))
    grep -qx "$id $f" "$root/generated/native-executors.txt" || {
        cat "$root/generated/native-executors.txt" >&2
        echo "no executor emitted for $f" >&2
        exit 1
    }
done
BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot "$fixture" --native --no-auto-pgo --native-telemetry \
    -o "$root/image" > "$root/image-build.log" 2>&1 || {
    cat "$root/image-build.log" >&2
    exit 1
}
"$root/image" > "$root/image.log" 2>&1
test "$(grep -c '^image-executor [1-5] entries=' "$root/image.log")" = 5
grep '^image-executor' "$root/image.log"
grep -v '^image-executor\|^native_init: ' "$root/image.log" > "$root/image-body.log"
diff -u "$root/vm.log" "$root/image-body.log"
echo "native tvec: five executors entered and took the generic path at tvec access; output identical to the VM"

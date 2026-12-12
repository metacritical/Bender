#!/bin/sh
# AI-authored record native-executor gate (records step 8; run through
# `make test-native-record`, a prerequisite of test-executors). Executors
# must be emitted for the record loops of test/fixtures/native-record.ben
# with the record probes in them (the program references record types, so
# the lowering is on), and the native image must print exactly what the VM
# prints, errors included. A program without records must get no record
# probes (the lowering is keyed on record use).
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-record-XXXXXXXX")
export BENDER_NO_PROFILE=1
echo "native record evidence: $root"
fixture=test/fixtures/native-record.ben
./build/bender "$fixture" > "$root/vm.log"
BENDER_NATIVE_EXECUTORS=1 ./build/bender tools/callgraph.ben "$fixture" \
    --emit-native-lib "$root/generated" > "$root/emitter.log" 2>&1
id=0
for f in rec-get-sum rec-call-sum rec-in-sum rec-put-loop rec-list-sum rec-mixed-sum rec-link-loop rec-field-loop; do
    id=$((id + 1))
    grep -qx "$id $f" "$root/generated/native-executors.txt" || {
        cat "$root/generated/native-executors.txt" >&2
        echo "no executor emitted for $f" >&2
        exit 1
    }
done
for probe in bender_record_native_get bender_record_native_put; do
    grep -q "$probe(" "$root/generated/native.c" || { echo "no $probe call in native.c" >&2; exit 1; }
done
# Keyed on record use: the tvec fixture has none.
BENDER_NATIVE_EXECUTORS=1 ./build/bender tools/callgraph.ben test/fixtures/native-tvec.ben \
    --emit-native-lib "$root/generated-tvec" > "$root/emitter-tvec.log" 2>&1
if grep -q bender_record_native "$root/generated-tvec/native.c"; then
    echo "record probes emitted for a program without records" >&2
    exit 1
fi
BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot "$fixture" --native --no-auto-pgo --native-telemetry \
    -o "$root/image" > "$root/image-build.log" 2>&1 || {
    cat "$root/image-build.log" >&2
    exit 1
}
"$root/image" > "$root/image.log" 2>&1
test "$(grep -c '^image-executor [1-8] entries=' "$root/image.log")" = 8
grep '^image-executor' "$root/image.log"
grep -v '^image-executor\|^native_init: ' "$root/image.log" > "$root/image-body.log"
diff -u "$root/vm.log" "$root/image-body.log"
echo "native record: eight executors entered with record probes; output identical to the VM"

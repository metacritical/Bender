#!/bin/sh
# AI-authored gate for records in function-level native code (run through
# `make test-native-record`). test/fixtures/native-record-frame.ben builds,
# hashes and checks a defrecord tree in light-frame executors and probes
# every record miss from both light-frame and loop executors. The emitted
# light bodies must carry the record constructor, the native image must
# print exactly what the VM prints (stdout, and the uncaught error's message
# and stack trace), and the tree workload must stay native: a handful of VM
# exits (the VM-entry tail calls), not one per field access.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-record-frame-XXXXXXXX")
export BENDER_NO_PROFILE=1
echo "native record frame evidence: $root"
fixture=test/fixtures/native-record-frame.ben
./build/bender "$fixture" > "$root/vm.log"
./build/bender tools/callgraph.ben "$fixture" \
    --emit-native-lib "$root/generated" > "$root/emitter.log" 2>&1
for f in build hash-tree checked? call-light get-light put-light ctor-light ctor1-light; do
    grep -qx "native-executor [0-9]* $f light" "$root/emitter.log" || {
        grep '^native-executor' "$root/emitter.log" >&2
        echo "no light-frame executor for $f" >&2
        exit 1
    }
done
grep -q 'bender_record_native_ctor_admit(nxcv_' "$root/generated/native.c" || {
    echo "no record constructor in the light-frame bodies" >&2
    exit 1
}
# Keyed on record use: a program without records keeps its tail calls.
./build/bender tools/callgraph.ben test/fixtures/native-tvec.ben \
    --emit-native-lib "$root/generated-tvec" > "$root/emitter-tvec.log" 2>&1
if grep -q bender_record_native "$root/generated-tvec/native.c"; then
    echo "record probes emitted for a program without records" >&2
    exit 1
fi
./build/bender --aot "$fixture" --native --no-auto-pgo -o "$root/image" \
    > "$root/image-build.log" 2>&1 || {
    cat "$root/image-build.log" >&2
    exit 1
}
"$root/image" > "$root/image.log" 2> "$root/image.err"
grep -v '^native_init: ' "$root/image.log" > "$root/image-body.log" || true
diff -u "$root/vm.log" "$root/image-body.log"
exits=$(sed -n 's/^record-vm-exits //p' "$root/image.err")
test -n "$exits" || { cat "$root/image.err" >&2; echo "no record-vm-exits line" >&2; exit 1; }
test "$exits" -le 8 || { echo "record tree left native code $exits times" >&2; exit 1; }
# The uncaught error: the VM's message and the fixture's own frames (the
# image has no cli-main/run-main frames, and reports the error twice).
status=0
./build/bender "$fixture" raise > /dev/null 2> "$root/vm-raise.err" || status=$?
test "$status" = 1
status=0
"$root/image" raise > /dev/null 2> "$root/image-raise.err" || status=$?
test "$status" = 1
grep -v 'boot.ben\]' "$root/vm-raise.err" > "$root/vm-raise.trace"
grep -v '^native_init: \|^record-vm-exits ' "$root/image-raise.err" | head -n "$(wc -l < "$root/vm-raise.trace")" \
    > "$root/image-raise.trace"
diff -u "$root/vm-raise.trace" "$root/image-raise.trace"
echo "native record frame: light-frame record code stays native ($exits VM exits); output and errors identical to the VM"

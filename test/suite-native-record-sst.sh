#!/bin/sh
# AI-authored gate for record static site tables (records step 9,
# docs/internals/records-step9-design.md section 6; run by
# `make test-native-record`). test/fixtures/native-record-sst.ben reads and
# stores record fields through constant keywords in light-frame and loop
# executors, with every miss: another type with the same field at another
# offset, typed-vector, ordinary abstract, table and nil receivers, an
# unknown field, a malloc-large record, s64 past 2^53, integer ranges, f32
# rounding, NaN and non-number stores. The native image must print exactly
# what the VM prints (stdout, and the uncaught error's message and stack
# trace), the light bodies must carry site-table arms, and a mutant image
# whose site guards always pass (BENDER_TEST_RECORD_SST_FORCE) must differ.
# Constructor calls through module bindings (keyed constructor sites) build
# light; their arity and numeric errors are the VM's; a var binding stays out.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-record-sst-XXXXXXXX")
export BENDER_NO_PROFILE=1
echo "native record sst evidence: $root"
fixture=test/fixtures/native-record-sst.ben
./build/bender "$fixture" > "$root/vm.log"
./build/bender tools/callgraph.ben "$fixture" \
    --emit-native-lib "$root/generated" > "$root/emitter.log" 2>&1
for f in x-light y-light put-x-light put-y-light put-i-light ctor-a-light ctor-n-light \
         ctor-arity-light ctor-tail-light; do
    grep -qx "native-executor [0-9]* $f light" "$root/emitter.log" || {
        grep '^native-executor' "$root/emitter.log" >&2
        echo "no light-frame executor for $f" >&2
        exit 1
    }
done
# A var binding is a ref cell: its constructor call is never admitted.
if grep -qx "native-executor [0-9]* ctor-var-light light" "$root/emitter.log"; then
    echo "a var-bound constructor call was admitted to a light frame" >&2
    exit 1
fi
for pat in 'bender_record_native_type_desc(nxcv_) == nxr_desc_' 'bender_record_native_bind(' 'BENDER_RECORD_SST_HIT(nxrg_, nxr_gw_' \
           'BENDER_RECORD_SST_HIT(nxrg_, nxr_gwv_' 'nxr_bind_all();'; do
    grep -qF "$pat" "$root/generated/native.c" || {
        echo "no site-table text '$pat' in native.c" >&2
        exit 1
    }
done
# A program without records gets no site tables.
./build/bender tools/callgraph.ben test/fixtures/native-tvec.ben \
    --emit-native-lib "$root/generated-tvec" > "$root/emitter-tvec.log" 2>&1
if grep -q 'nxr_\|bender-native-record.h' "$root/generated-tvec/native.c"; then
    echo "record site tables emitted for a program without records" >&2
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
# Inline young record births (keyed constructors) under the heap and GC
# verifiers, in both arena modes.
for arena in 0 1; do
    BENDER_GC_ARENA=$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 "$root/image" \
        > "$root/image-verify-$arena.log" 2> "$root/image-verify-$arena.err"
    grep -v '^native_init: ' "$root/image-verify-$arena.log" > "$root/image-verify-$arena-body.log" || true
    diff -u "$root/vm.log" "$root/image-verify-$arena-body.log"
done
# The loop executors carry site-table arms before their call ladder.
grep -qF 'nxrh_) { if (bender_native_poll(1))' "$root/generated/native.c" || {
    echo "no loop-executor site-table arm in native.c" >&2
    exit 1
}
status=0
./build/bender "$fixture" raise > /dev/null 2> "$root/vm-raise.err" || status=$?
test "$status" = 1
status=0
"$root/image" raise > /dev/null 2> "$root/image-raise.err" || status=$?
test "$status" = 1
grep -v 'boot.ben\]' "$root/vm-raise.err" > "$root/vm-raise.trace"
grep -v '^native_init: ' "$root/image-raise.err" | head -n "$(wc -l < "$root/vm-raise.trace")" \
    > "$root/image-raise.trace"
diff -u "$root/vm-raise.trace" "$root/image-raise.trace"
# Mutant: every site guard passes. The fixture must notice.
cc_real=${CC:-cc}
printf '#!/bin/sh\nexec %s -DBENDER_TEST_RECORD_SST_FORCE "$@"\n' "$cc_real" > "$root/cc-mutant"
chmod +x "$root/cc-mutant"
CC="$root/cc-mutant" ./build/bender --aot "$fixture" --native --no-auto-pgo -o "$root/mutant" \
    > "$root/mutant-build.log" 2>&1 || {
    cat "$root/mutant-build.log" >&2
    exit 1
}
"$root/mutant" > "$root/mutant.log" 2> "$root/mutant.err" || true
grep -v '^native_init: ' "$root/mutant.log" > "$root/mutant-body.log" || true
if cmp -s "$root/vm.log" "$root/mutant-body.log"; then
    echo "site-table guard mutant escaped the fixture" >&2
    exit 1
fi
echo "native record sst: site-table reads and stores identical to the VM; forced-guard mutant caught"

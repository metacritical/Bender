#!/bin/sh
# AI-authored record strip gate; see docs/internals/records-step9-design.md.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-record-strip-XXXXXXXX")
trap 'rm -rf "$root"' EXIT
echo "record strip scratch: $root"
runtime=${BENDER_RUNTIME_BUILD:-build}
tools=${BENDER_RECORD_STRIP_TOOLS:-tools}
bender=$runtime/bender
fixture=test/fixtures/native-record-strip.ben
export BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_RECURSIVE=0
export BENDER_NATIVE_LOOP_STRIP=1 BENDER_NATIVE_LOOP_STRIP_ARRAYS=1 BENDER_NATIVE_LOOP_STRIP_LOG=1
export BENDER_QUANTUM_REFILL=0
export BENDER_JIT=off

"$bender" --no-jit test/native-record-strip-decode.ben </dev/null

emit() {
    # Descriptor lines and planner diagnostics use separate buffered streams.
    # Merge only after exit, so a flush cannot split a name mid-line.
    "$bender" --no-jit "$tools/callgraph.ben" "$1" --emit-native-lib "$root/$2" </dev/null > "$root/$2.log" 2>"$root/$2.err" ||
        { cat "$root/$2.log" "$root/$2.err" >&2; return 1; }
    cat "$root/$2.err" >>"$root/$2.log"
}
# Include the opt-in fused vector read in the short-stack differential.
(export BENDER_NATIVE_TVEC=1; emit "$fixture" fixture)
grep -q 'tv_inline_get(nxcallee_' "$root/fixture/native.c"

set -- "-DNATIVE_EXECUTOR_C=\"$root/fixture/native.c\""
for entry in ONE:one-call TWO:two-calls ARRAY:from-array RETAINED:retained ROUND:rounded \
    NARROW:narrow-write WIDE:wide-read UNSIGNED:unsigned-read REJECT:reject-first \
    INDEX:early-index-store CALL:early-call STRIP_PUSH:strip-before-push \
    FMA_PUSH:strip-fma-push; do
    label=${entry%%:*}
    name=${entry#*:}
    header=$(awk -v name="$name" '$1 == "loop-strip" && $2 == name && $4 == "admitted" {
        split($3, pcs, /[.][.]/); print pcs[1]
    }' "$root/fixture.log")
    id=$(awk -v name="$name" '$1 == "native-executor" && $3 == name {print $2}' "$root/fixture.log")
    test -n "$id" && test -n "$header" || { cat "$root/fixture.log" >&2; exit 1; }
    set -- "$@" "-D${label}_CODE=nx_${id}_code" "-D${label}_PROBE=nxls_nx_${id}_${header}_probe_"
done
key=$(awk '/^static Bender nxr_kw_[0-9]+; \/\* :real / {sub(/;$/, "", $3); print $3}' "$root/fixture/native.c")
test -n "$key"
set -- "$@" "-DREAL_KEY=$key"
for entry in MIXED_EXIT:mixed-exit CHANGED_KEY:changed-key \
    PUSH:early-push PUSH2:early-push2 PUSH3:early-push3 \
    READ_PUSH:read-before-push CONSECUTIVE:consecutive-push \
    PUSH_CHILD:push-child RETURN_PUSH:return-then-push NEXT_PUSH:next-before-push \
    VECTOR:early-vector; do
    id=$(awk -v name="${entry#*:}" '$1 == "native-executor" && $3 == name {print $2}' "$root/fixture.log")
    test -n "$id" || { cat "$root/fixture.log" >&2; exit 1; }
    set -- "$@" "-D${entry%:*}_CODE=nx_${id}_code"
done

for entry in boxed-field:record-value-field ambiguous-layout:record-layout-conflict \
    mixed-receiver:record-receiver-conflict moved-record:operand-type changed-key:type-join \
    mixed-exit:type-join; do
    grep -Eq "^loop-strip ${entry%:*} [0-9.]+ refused ${entry#*:}( |$)" "$root/fixture.log" ||
        { cat "$root/fixture.log" >&2; exit 1; }
done
(export BENDER_NATIVE_LOOP_STRIP_ARRAYS=0; emit "$fixture" disabled)
if grep -q 'nxls_rp[0-9]' "$root/disabled/native.c"; then
    echo 'record strips emitted with strip receivers disabled' >&2
    exit 1
fi

nbody=bench/micro/extended/nbody/bender/nbody-records.ben
emit "$nbody" nbody
for name in offset-momentum advance energy; do
    grep -Eq "^loop-strip $name [0-9.]+ admitted$" "$root/nbody.log" ||
        { cat "$root/nbody.log" >&2; exit 1; }
done
grep -q 'nxls_rp[0-9]' "$root/nbody/native.c"
grep -E '^loop-strip .* admitted$' "$root/nbody.log"

# Exercise the private call ABI's additional entry guards. Record stores
# cannot participate in array pointer comparisons. AI-authored by OpenAI GPT-6.3 Astra.
(export BENDER_WPO_CALL_ABI=1; emit "$nbody" nbody-abi)
grep -q 'nxls_rp[0-9]' "$root/nbody-abi/native.c"
"${CC:-cc}" -std=c99 -fsyntax-only -DBENDER_NATIVE_EXECUTORS \
    -I"$runtime" -Isrc/include -Isrc/conf -iquote src/core "$root/nbody-abi/native.c"

"${CC:-cc}" -std=c99 -O2 -fno-fast-math -ffp-contract=off \
    -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_LOOP_STRIP_PROBE \
    -I"$runtime" -Isrc/include -Isrc/conf -iquote src/core "$@" \
    test/native-record-strip.c "$runtime/libbender.a" \
    -lm -lpthread -ldl -o "$root/check"
"$root/check" "$fixture" </dev/null >"$root/check.log" || { cat "$root/check.log"; exit 1; }
cat "$root/check.log"
BENDER_QUANTUM_REFILL=1 "$root/check" "$fixture" </dev/null

# Admission alone misses an over-conservative physical stack bound. Both
# outer advance loops must run once per step; the inner loop is subsumed.
if grep -q 'record strip: runtime execution skipped' "$root/check.log"; then exit 0; fi
"$bender" --no-jit "$tools/mkimage.ben" "$nbody" --native "$root/nbody/native-names.txt" \
    --no-jit "$root/nbody.c" </dev/null
"${CC:-cc}" -std=c99 -O2 -fno-fast-math -ffp-contract=off \
    -DBENDER_AOT_NATIVE_INIT -DBENDER_NATIVE_LOOP_STRIP_PROBE \
    -I"$runtime" -Isrc/include -Isrc/conf -iquote src/core \
    "$root/nbody.c" "$root/nbody/native.c" "$runtime/libbender.a" \
    -lm -lpthread -ldl -o "$root/probe"
"$root/probe" 1000 </dev/null >"$root/out" 2>"$root/probes" || { cat "$root/probes" >&2; exit 1; }
cmp "$root/out" bench/micro/extended/nbody/expected/1000_out
id=$(awk '$1 == "native-executor" && $3 == "advance" {print $2}' "$root/nbody.log")
test -n "$id"
test "$(grep -Ec "^loop-strip-probe nxls_nx_${id}_[0-9]+ refused=0 exits=1000 interrupts=0$" "$root/probes")" = 2 ||
    { cat "$root/probes" >&2; exit 1; }
echo "record strip: both N-body advance loops executed 1000 times"

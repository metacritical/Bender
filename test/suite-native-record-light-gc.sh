#!/bin/sh
# AI-authored light-frame GC check; the runtime may be built in another tree.
# NATIVE_EXECUTORS=1 BENDER_RUNTIME_BUILD=/path/to/build BENDER_AOT_TEST_ROOT=/path/to/scratch \
#   timeout 40s sh test/suite-native-record-light-gc.sh </dev/null
# Use BENDER_RECORD_LIGHT_GC_TOOLS=/path/to/59cd4b436/tools for the parent failures.
# BENDER_RECORD_LIGHT_GC_CASE selects nested-growth, array-tail, array-tail-hop or record-tail.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-record-light-gc-XXXXXXXX")
trap 'rm -rf "$root"' EXIT
runtime=${BENDER_RUNTIME_BUILD:-build}
tools=${BENDER_RECORD_LIGHT_GC_TOOLS:-tools}
fixture=test/fixtures/native-record-light-gc.ben
export BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_QUANTUM_REFILL=0
export BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_RECURSIVE=0

record_cc() {
    "${CC:-cc}" -std=c99 ${CFLAGS:--O2} -UNDEBUG -fno-fast-math -ffp-contract=off \
        -DBENDER_NATIVE_EXECUTORS -I"$runtime" -Isrc/include -Isrc/conf -iquote src/core \
        "$@" </dev/null
}

"$runtime/bender" --no-jit "$tools/callgraph.ben" "$fixture" \
    --emit-native-lib "$root/generated" </dev/null >"$root/emit.log" 2>&1 ||
    { cat "$root/emit.log" >&2; exit 1; }

set --
if [ "$(uname -s)" = Darwin ]; then
    set -- -framework Metal -framework Foundation -framework MetalPerformanceShaders -framework MetalPerformanceShadersGraph
fi
if [ "$tools" = tools ]; then
    grep -q 'if (nf_return_checkpoint(cx)) s = f->data + f->frame;' "$root/generated/native.c"
    awk '/^if \(!bender_native_frame_enter.*BENDER_NATIVE_FRAME_GC_VERSION/ && !found++ { print }
         END { exit !found }' "$root/generated/native.c" >"$root/frame-entry.inc"
    record_cc -Werror=implicit-function-declaration "-DNATIVE_FRAME_ENTRY_C=\"$root/frame-entry.inc\"" \
        test/native-record-light-abi.c -o "$root/against-abi4"
    "$root/against-abi4" </dev/null
    record_cc test/native-record-light-abi.c "$runtime/libbender.a" -lm -lpthread -ldl "$@" \
        -o "$root/against-current"
    "$root/against-current" </dev/null
fi

# Test-only witness for actual generated internal entries. A descriptor
# being attached does not by itself prove an inline call took that entry.
awk '{ print }
  /^static Bender nf_[0-9]+\(NfCtx \*cx, BenderFuncDef \*d\) \{$/ {
    print "if (record_light_iep_probe) record_light_iep_probe(cx, d);"
  }' "$root/generated/native.c" > "$root/witness.c"

set -- "$@" "-DNATIVE_EXECUTOR_C=\"$root/witness.c\""
for entry in SST:sst-store GENERIC:generic-store PUSH:push-before-store \
    INDEX:index-before-store CALL:call-before-store INTO:call-into-store \
    PUSH_INTO:push-into-store LEAF:next-field-value \
    MKARR:mkarr-before-store LEN_MKARR:len-mkarr-before-store FILLED:filled-before-store \
    GROW_WRITER:nested-growth-writer GROW_MIDDLE:nested-growth-middle GROW_LEAF:nested-growth-leaf \
    ARRAY_WRITER:nested-array-writer ARRAY_TAIL:nested-array-tail \
    HOP_WRITER:nested-array-hop-writer ARRAY_HOP:nested-array-hop \
    RECORD_WRITER:nested-record-writer RECORD_TAIL:nested-record-tail; do
    label=${entry%%:*}
    name=${entry#*:}
    id=$(awk -v name="$name" '$1 == "native-executor" && $3 == name && $4 == "light" {print $2}' "$root/emit.log")
    test -n "$id" || { cat "$root/generated/native-light.txt" >&2; exit 1; }
    set -- "$@" "-D${label}_CODE=nx_${id}_code" "-D${label}_IEP=nf_${id}"
    if [ "$label" = SST ] || [ "$label" = GENERIC ]; then
        awk -v id="$id" -v label="$label" '
          $0 ~ "^static Bender nf_" id "\\(NfCtx \\*cx, BenderFuncDef \\*d\\) \\{" { body=1 }
          /^static const BenderNativeCode nx_/ { body=0 }
          body && /NX_ARRAY_PUT\(nxds_/ {
            if ($0 ~ /!nxrh_ &&/) sst++; else generic++;
          }
          END { exit !(label=="SST" ? sst==2 && !generic : generic==2 && !sst) }
        ' "$root/generated/native.c"
    fi
done

record_cc "$@" \
    test/native-record-light-gc.c "$runtime/libbender.a" -lm -lpthread -ldl \
    -o "$root/check"
"$root/check" "$fixture" </dev/null

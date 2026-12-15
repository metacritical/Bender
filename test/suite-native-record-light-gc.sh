#!/bin/sh
# AI-authored light-frame GC check; the runtime may be built in another tree.
# NATIVE_EXECUTORS=1 BENDER_RUNTIME_BUILD=/path/to/build BENDER_AOT_TEST_ROOT=/path/to/scratch \
#   timeout 40s sh test/suite-native-record-light-gc.sh </dev/null
# Use BENDER_RECORD_LIGHT_GC_TOOLS=/path/to/a09c3721b/tools for the parent failure.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-record-light-gc-XXXXXXXX")
trap 'rm -rf "$root"' EXIT
runtime=${BENDER_RUNTIME_BUILD:-build}
tools=${BENDER_RECORD_LIGHT_GC_TOOLS:-tools}
fixture=test/fixtures/native-record-light-gc.ben
export BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_QUANTUM_REFILL=0
export BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_RECURSIVE=0

"$runtime/bender" --no-jit "$tools/callgraph.ben" "$fixture" \
    --emit-native-lib "$root/generated" </dev/null >"$root/emit.log" 2>&1 ||
    { cat "$root/emit.log" >&2; exit 1; }

set -- "-DNATIVE_EXECUTOR_C=\"$root/generated/native.c\""
for entry in SST:sst-store GENERIC:generic-store PUSH:push-before-store \
    INDEX:index-before-store CALL:call-before-store INTO:call-into-store \
    PUSH_INTO:push-into-store LEAF:next-field-value \
    MKARR:mkarr-before-store LEN_MKARR:len-mkarr-before-store FILLED:filled-before-store; do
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

"${CC:-cc}" -std=c99 -O0 -fno-fast-math -ffp-contract=off -DBENDER_NATIVE_EXECUTORS \
    -I"$runtime" -Isrc/include -Isrc/conf -iquote src/core "$@" \
    test/native-record-light-gc.c "$runtime/libbender.a" -lm -lpthread -ldl \
    -o "$root/check" </dev/null
"$root/check" "$fixture" </dev/null

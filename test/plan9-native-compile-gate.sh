#!/bin/sh
# Compile-only matrix for the internal Plan 9 native-executor gate.
set -eu
cc=${CC:-cc}
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
source="$root/src/core/native_registry.c"
inc="-I$root/src/include -I$root/src/core -I$root/src/conf -I$root/build"
plain=$(mktemp); native=$(mktemp); other=$(mktemp); amalg=$(mktemp)
trap 'rm -f "$plain" "$native" "$other" "$amalg"' EXIT HUP INT TERM
# Ordinary Plan 9 interpreter builds must not trip the native-only gate.
"$cc" -E $inc -DBENDER_PLAN9 "$source" -o "$plain"
# Native Plan 9 builds fail closed with the stable diagnostic.
if "$cc" -E $inc -DBENDER_PLAN9 -DBENDER_NATIVE_EXECUTORS "$source" >"$native" 2>&1; then
    echo "Plan 9 native executor compile unexpectedly succeeded" >&2
    exit 1
fi
grep -Fq 'Plan 9 native executors require the verified registry synchronization backend' "$native"
# A capability macro alone cannot invent an implemented backend.
if "$cc" -E $inc -DBENDER_PLAN9 -DBENDER_NATIVE_EXECUTORS \
    -DBENDER_PLAN9_REGISTRY_SYNC_VERIFIED "$source" >"$other" 2>&1; then
    echo "Plan 9 native executor backend unexpectedly available" >&2
    exit 1
fi
grep -Fq 'Plan 9 native executors require the verified registry synchronization backend' "$other"
# Non-Plan 9 native builds remain unaffected by this gate (preprocessing only).
"$cc" -E $inc -DBENDER_NATIVE_EXECUTORS "$source" -o "$other"
# The same source is included by amalgamated builds; exercise that path too.
if "$cc" -E -DBENDER_AMALG -DBENDER_PLAN9 -DBENDER_NATIVE_EXECUTORS "$source" >"$amalg" 2>&1; then
    echo "amalgamated Plan 9 native executor compile unexpectedly succeeded" >&2
    exit 1
fi
grep -Fq 'Plan 9 native executors require the verified registry synchronization backend' "$amalg"
echo "Plan 9 native executor compile gate matrix passed"

#!/bin/sh
# Compile-only matrix for the internal Windows native-executor gate.
set -eu
cc=${CC:-cc}
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
source="$root/src/core/native_registry.c"
inc="-I$root/src/include -I$root/src/core -I$root/src/conf -I$root/build"
plain=$(mktemp); native=$(mktemp); other=$(mktemp); amalg=$(mktemp)
trap 'rm -f "$plain" "$native" "$other" "$amalg"' EXIT HUP INT TERM
# Ordinary Windows interpreter preprocessing is header-dependent; this host has
# no Windows SDK, so accept the expected windows.h failure while ensuring it is
# not our native-executor gate.
if ! "$cc" -E $inc -DBENDER_WINDOWS "$source" >"$plain" 2>&1; then
    if ! grep -Eq "windows\\.h|synchapi\\.h|stdlib\\.h" "$plain"; then
        echo "unexpected ordinary Windows preprocessing failure" >&2
        cat "$plain" >&2
        exit 1
    fi
fi
# Native Windows builds fail closed with the stable diagnostic.
if "$cc" -E $inc -D_WIN32 -DBENDER_NATIVE_EXECUTORS "$source" >"$native" 2>&1; then
    echo "Windows native executor compile unexpectedly succeeded" >&2
    exit 1
fi
grep -Fq 'Windows native executors require the verified Windows registry backend' "$native"
# The legacy WIN32 spelling recognized by bender.h must fail closed too.
if "$cc" -E $inc -DWIN32 -DBENDER_NATIVE_EXECUTORS "$source" >"$native" 2>&1; then
    echo "WIN32 native executor compile unexpectedly succeeded" >&2
    exit 1
fi
grep -Fq 'Windows native executors require the verified Windows registry backend' "$native"
# A capability macro alone cannot invent an implemented backend.
if "$cc" -E $inc -D_WIN32 -DBENDER_NATIVE_EXECUTORS \
    -DBENDER_WINDOWS_REGISTRY_SYNC_VERIFIED "$source" >"$other" 2>&1; then
    echo "Windows native executor backend unexpectedly available" >&2
    exit 1
fi
grep -Fq 'Windows native executors require the verified Windows registry backend' "$other"
# POSIX native preprocessing remains unaffected.
"$cc" -E $inc -DBENDER_NATIVE_EXECUTORS "$source" -o "$other"
# Amalgamated inclusion carries the same refusal.
if "$cc" -E -DBENDER_AMALG -D_WIN32 -DBENDER_NATIVE_EXECUTORS \
    "$source" >"$amalg" 2>&1; then
    echo "amalgamated Windows native executor compile unexpectedly succeeded" >&2
    exit 1
fi
grep -Fq 'Windows native executors require the verified Windows registry backend' "$amalg"
echo "Windows native executor compile gate matrix passed"

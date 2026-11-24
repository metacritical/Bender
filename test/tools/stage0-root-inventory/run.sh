#!/bin/sh
# AI-authored test; CFLAGS/LDFLAGS apply to fixture, not prebuilt runtime.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/../../.." && pwd)
bin=$(mktemp "${TMPDIR:-/tmp}/root-inventory.XXXXXXXX")
trap 'rm -f "$bin"' EXIT HUP INT TERM
mode=$(cat "$root/build/.native-executors-mode")
case "$mode" in enabled) native=-DBENDER_NATIVE_EXECUTORS;; disabled) native=;; *) echo "unknown runtime mode: $mode" >&2; exit 1;; esac
${CC:-cc} ${CFLAGS:--O2 -g} $native -I"$root/src/include" -I"$root/src/conf" -I"$root/src/core" "$root/test/tools/stage0-root-inventory/inventory.c" "$root/test/tools/stage0-pointer-publication/fixture.c" "$root/build/libbender.a" ${LDFLAGS:-} -lm -lpthread -ldl -o "$bin"
"$bin"
"$bin" mutant

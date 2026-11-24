#!/bin/sh
# AI-authored test-only runner. Uses existing runtime; CFLAGS only instrument fixture.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/../../.." && pwd)
bin=$(mktemp "${TMPDIR:-/tmp}/weak-oracle.XXXXXXXX")
trap 'rm -f "$bin"' EXIT HUP INT TERM
${CC:-cc} ${CFLAGS:--O2 -g} -DBENDER_NATIVE_EXECUTORS -I"$root/src/include" -I"$root/src/conf" -I"$root/src/core" "$root/test/tools/stage0-weak-oracle/oracle.c" "$root/build/libbender.a" ${LDFLAGS:-} -lm -lpthread -ldl -o "$bin"
"$bin"
"$root/build/bender" "$root/test/tools/stage0-weak-oracle/oracle.ben"

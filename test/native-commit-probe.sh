#!/bin/sh
# Opt-in helper contract with private /tmp scratch; make build/bender also
# updates ordinary build products before generating the executor image.
set -eu
root=$(mktemp -d "${TMPDIR:-/tmp}/bender-commit-probe-XXXXXXXX")
trap 'rm -rf "$root"' EXIT HUP INT TERM
cc=${CC:-cc}
# The make target supplies a matching NATIVE_TEST_RUNTIME. Keep this script
# runnable directly as well by rebuilding the opt-in driver and amalgamation.
make -s NATIVE_EXECUTORS=1 NATIVE_COMMIT_PROBE=1 build/bender build/c/bender.c
BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot \
    test/fixtures/native-executor.ben --native --native-telemetry --no-auto-pgo \
    -o "$root/image" > "$root/image-build.log" 2>&1
"$root/image" > "$root/image.log" 2>&1
grep -q 'image shared-stack resumes: passed' "$root/image.log"
# The source-derived amalgamation is compiled independently below so the
# callback fixture exercises the same opt-in runtime, not a stale object.
"$cc" -O2 -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_COMMIT_PROBE=1 \
    -Isrc/include -Isrc/conf -c build/c/bender.c -o "$root/runtime.o"
"$cc" -O2 -DBENDER_NATIVE_COMMIT_PROBE=1 -Isrc/include -Isrc/conf -Isrc/core \
    test/native-commit-probe.c "$root/runtime.o" -lm -lpthread -ldl \
    -o "$root/probe"
"$root/probe"
"$root/probe" strict-panic

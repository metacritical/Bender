#!/bin/sh
# AI-authored test-only RN oracle; no production/emitter integration or timing.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/region-ieee-XXXXXXXX")
${CC:-cc} -O2 -std=c99 -ffp-contract=off -fno-fast-math \
 test/native-region-norm-ieee.c -lm -o "$root/oracle" >"$root/build.log" 2>&1
"$root/oracle" 4 4 >"$root/boundary.log" 2>&1
BENDER_NO_PROFILE=1 ./build/bender test/suite-native-region-proof.ben >"$root/suite.log" 2>&1
cat "$root/boundary.log" "$root/suite.log"
printf 'IEEE proof evidence: %s\n' "$root"

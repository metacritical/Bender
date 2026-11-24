#!/bin/sh
# AI-authored explicit assembled CALL_1 array alias test.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique scratch root required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-array-alias-XXXXXXXX")
BENDER_NATIVE_ARRAY_READ=1 BENDER_NATIVE_S4_CFUN=0 BENDER_NO_PROFILE=1 ./build/bender test/native-array-alias-emit.ben "$root/alias.c"
test "$(grep -c 'BenderArray \*nxa_' "$root/alias.c")" -eq 3
${CC:-cc} -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf -DBENDER_NATIVE_EXECUTORS -c build/c/bender.c -o "$root/bender.o"
${CC:-cc} -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core -DBENDER_NATIVE_EXECUTORS "-DALIAS_C=\"$root/alias.c\"" test/native-array-alias.c "$root/bender.o" -lm -lpthread -ldl -o "$root/test"
BENDER_NO_PROFILE=1 "$root/test"

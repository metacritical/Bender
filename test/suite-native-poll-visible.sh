#!/bin/sh
# AI-authored same-effect poll drift and executor-state matrix; no timings.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique scratch root required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/poll-visible-XXXXXXXX")
echo "visible poll evidence: $root"
export BENDER_NO_PROFILE=1
bender=${BENDER_TEST_BIN:-./build/bender}
BENDER_NATIVE_PC0_ENTRY=1 BENDER_NATIVE_POLL_VISIBLE=0 "$bender" test/native-pc0-emit.ben "$root/control.c" 800
BENDER_NATIVE_PC0_ENTRY=1 BENDER_NATIVE_POLL_VISIBLE=1 "$bender" test/native-pc0-emit.ben "$root/visible.c" 810
build_case() {
 name=$1; runtime_flags=$2; client_flags=$3
 ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf $runtime_flags \
  -c build/c/bender.c -o "$root/$name.o" >"$root/$name-build.log" 2>&1
 ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core $client_flags \
  test/native-poll-visible.c "$root/$name.o" -lm -lpthread -ldl -o "$root/$name" >>"$root/$name-build.log" 2>&1
 "$root/$name" >"$root/$name.log" 2>&1
 cat "$root/$name.log"
 ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core $client_flags \
  "-DPOLL_CONTROL_C=\"$root/control.c\"" "-DPOLL_VISIBLE_C=\"$root/visible.c\"" \
  test/native-poll-executor.c "$root/$name.o" -lm -lpthread -ldl -o "$root/$name-executor" >>"$root/$name-build.log" 2>&1
 "$root/$name-executor" >"$root/$name-executor.log" 2>&1
 cat "$root/$name-executor.log"
 for reject in 1 2 3; do
  ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core $client_flags \
   -DPOLL_FORCE_REJECT=$reject "-DPOLL_CONTROL_C=\"$root/control.c\"" "-DPOLL_VISIBLE_C=\"$root/visible.c\"" \
   test/native-poll-executor.c "$root/$name.o" -lm -lpthread -ldl -o "$root/$name-reject$reject" >>"$root/$name-build.log" 2>&1
  "$root/$name-reject$reject" >"$root/$name-reject$reject.log" 2>&1
  cat "$root/$name-reject$reject.log"
 done
}
build_case native '-DBENDER_NATIVE_EXECUTORS' ''
build_case nointerrupt '-DBENDER_NATIVE_EXECUTORS -DBENDER_NO_INTERPRETER_INTERRUPT' ''
build_case client-nointerrupt '-DBENDER_NATIVE_EXECUTORS' '-DBENDER_NO_INTERPRETER_INTERRUPT'
build_case unsupported-client '-DBENDER_NATIVE_EXECUTORS' '-DBENDER_USE_STDATOMIC'
build_case sanitized '-DBENDER_NATIVE_EXECUTORS -fsanitize=address,undefined -fno-omit-frame-pointer' '-fsanitize=address,undefined -fno-omit-frame-pointer'
echo "visible poll matrix passed: $root"

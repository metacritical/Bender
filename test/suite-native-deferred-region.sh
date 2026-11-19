#!/bin/sh
# AI-authored hand-oracle/certificate lowering matrix; no timing.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/deferred-region-XXXXXXXX")
echo "deferred emitter evidence: $root"
export BENDER_NO_PROFILE=1 BENDER_NATIVE_PC0_ENTRY=1 BENDER_NATIVE_NUMERIC_LOOP=0 BENDER_NATIVE_SCALAR_LOOP=0 BENDER_NATIVE_REGION_ARG_BOUND=2
bender=${BENDER_TEST_BIN:-./build/bender}
# Hand witness as first arm; proof guard/resident must preserve every state.
BENDER_NATIVE_REGION_PUBLISH=eager BENDER_NATIVE_MANDEL_REGION=off BENDER_NATIVE_REGION_PROOF=resident "$bender" test/native-pc0-emit.ben "$root/hand.c" 800
BENDER_NATIVE_REGION_PUBLISH=deferred BENDER_NATIVE_MANDEL_REGION=off BENDER_NATIVE_REGION_PROOF=resident "$bender" test/native-pc0-emit.ben "$root/guard.c" 810
BENDER_NATIVE_REGION_PUBLISH=deferred BENDER_NATIVE_MANDEL_REGION=off BENDER_NATIVE_REGION_PROOF=resident "$bender" test/native-pc0-emit.ben "$root/resident.c" 820
BENDER_NATIVE_REGION_PUBLISH=eager BENDER_NATIVE_REGION_PROOF=resident "$bender" test/native-region-emit-source.ben "$root/shift-generic.c" 801
BENDER_NATIVE_REGION_PUBLISH=deferred BENDER_NATIVE_REGION_PROOF=resident "$bender" test/native-region-emit-source.ben "$root/shift-guard.c" 811
BENDER_NATIVE_REGION_PUBLISH=deferred BENDER_NATIVE_REGION_PROOF=resident "$bender" test/native-region-emit-source.ben "$root/shift-resident.c" 821
BENDER_NATIVE_REGION_PUBLISH=eager BENDER_NATIVE_REGION_PROOF=resident "$bender" test/native-region-argument-source.ben "$root/arg-generic.c" 801
BENDER_NATIVE_REGION_PUBLISH=deferred BENDER_NATIVE_REGION_PROOF=resident "$bender" test/native-region-argument-source.ben "$root/arg-guard.c" 811
BENDER_NATIVE_REGION_PUBLISH=deferred BENDER_NATIVE_REGION_PROOF=resident "$bender" test/native-region-argument-source.ben "$root/arg-resident.c" 821
# Generic prelude once for shifted descriptors, scoped to original declarations.
python3 - "$root" <<'PY'
from pathlib import Path
import sys
r=Path(sys.argv[1]);s=(r/'hand.c').read_text();pre=s[:s.index('static BENDER_THREAD_LOCAL')]
for name in ['shift-generic.c','arg-generic.c']:
 p=r/name;p.write_text(pre+p.read_text())
assert (r/'guard.c').read_text().count('/* BENDER_REGION_GUARD ')==3
assert (r/'resident.c').read_text().count('/* BENDER_REGION_GUARD ')==3
s=(r/'resident.c').read_text();(r/'fiber-deferred.c').write_text(s[s.index('static BENDER_THREAD_LOCAL'):])
PY
case_build() {
 name=$1;shift
 ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf "$@" -c build/c/bender.c -o "$root/$name.o" >"$root/$name-build.log" 2>&1
 for source in mandel shifted argument; do
  if [ "$source" = mandel ]; then generic=hand;guard=guard;resident=resident;driver=test/native-deferred-mandel.c; elif [ "$source" = shifted ]; then generic=shift-generic;guard=shift-guard;resident=shift-resident;driver=test/native-deferred-shifted.c; else generic=arg-generic;guard=arg-guard;resident=arg-resident;driver=test/native-deferred-argument.c; fi
  ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf "$@" \
   "-DMANDEL_GENERIC_C=\"$root/$generic.c\"" "-DMANDEL_GUARD_C=\"$root/$guard.c\"" "-DMANDEL_RESIDENT_C=\"$root/$resident.c\"" \
   "$driver" "$root/$name.o" -lm -lpthread -ldl -o "$root/$name-$source" >>"$root/$name-build.log" 2>&1
  "$root/$name-$source" >"$root/$name-$source.log" 2>&1
  cat "$root/$name-$source.log"
 done
 ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core "$@" \
  "-DFIBER_EAGER_C=\"$root/hand.c\"" "-DFIBER_DEFERRED_C=\"$root/fiber-deferred.c\"" \
  test/native-deferred-fiber.c "$root/$name.o" -lm -lpthread -ldl -o "$root/$name-fiber" >>"$root/$name-build.log" 2>&1
 "$root/$name-fiber" >"$root/$name-fiber.log" 2>&1
 cat "$root/$name-fiber.log"
}
case_build ordinary -DBENDER_NATIVE_EXECUTORS
case_build nonnanbox -DBENDER_NATIVE_EXECUTORS -DBENDER_NO_NANBOX
case_build nointerrupt -DBENDER_NATIVE_EXECUTORS -DBENDER_NO_INTERPRETER_INTERRUPT
case_build census -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_RETIRE_CENSUS=1
case_build sanitized -DBENDER_NATIVE_EXECUTORS -fsanitize=address,undefined -fno-omit-frame-pointer
echo "certificate emitter matrix passed: $root"

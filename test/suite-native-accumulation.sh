#!/bin/sh
# AI-authored additive theorem/emitter differential matrix; no timing.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/accumulation-XXXXXXXX")
echo "additive proof evidence: $root"
export BENDER_NO_PROFILE=1 BENDER_NATIVE_PC0_ENTRY=1 BENDER_NATIVE_REGION_ARG_BOUND=2
./build/bender test/suite-native-accumulation-proof.ben
BENDER_NATIVE_REGION_PROOF=off ./build/bender test/native-accumulation-emit.ben "$root/generic.c" 900
BENDER_NATIVE_REGION_PROOF=resident ./build/bender test/native-accumulation-emit.ben "$root/resident.c" 910
python3 - "$root" <<'PY'
from pathlib import Path
import sys
r=Path(sys.argv[1]);s=(r/'resident.c').read_text();s=s[s.index('static BENDER_THREAD_LOCAL'):];(r/'resident.c').write_text(s)
PY
for mode in ordinary nonnanbox nointerrupt census sanitized; do
 flags='-DBENDER_NATIVE_EXECUTORS'
 case "$mode" in nonnanbox)flags="$flags -DBENDER_NO_NANBOX";; nointerrupt)flags="$flags -DBENDER_NO_INTERPRETER_INTERRUPT";; census)flags="$flags -DBENDER_NATIVE_RETIRE_CENSUS=1";; sanitized)flags="$flags -fsanitize=address,undefined -fno-omit-frame-pointer";; esac
 cc -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf $flags -c build/c/bender.c -o "$root/$mode.o" >"$root/$mode-build.log" 2>&1
 cc -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf $flags "-DACC_GENERIC_C=\"$root/generic.c\"" "-DACC_RESIDENT_C=\"$root/resident.c\"" test/native-accumulation.c "$root/$mode.o" -lm -lpthread -ldl -o "$root/$mode" >>"$root/$mode-build.log" 2>&1
 "$root/$mode" >"$root/$mode.log" 2>&1;cat "$root/$mode.log"
done
echo "additive matrix passed: $root"

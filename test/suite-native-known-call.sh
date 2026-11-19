#!/bin/sh
# AI-authored no-timing normal leaf registration and known-call gate.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique scratch root required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-known-call-XXXXXXXX")
echo "known-call evidence: $root"
export BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_PRIVATE_CALLS=0 BENDER_NATIVE_S4=0 BENDER_NATIVE_S1A=0 BENDER_EXECUTOR_LEAF_MIN_CALLS=0
./build/bender test/native-known-call-sites.ben
BENDER_NATIVE_KNOWN_CALL=0 ./build/bender tools/callgraph.ben test/fixtures/native-call-residual.ben --emit-native-lib "$root/control" >"$root/control.log" 2>&1
test ! -s "$root/control/native-continuations.txt"
BENDER_NATIVE_KNOWN_CALL=1 ./build/bender tools/callgraph.ben test/fixtures/native-call-residual.ben --emit-native-lib "$root/candidate" >"$root/candidate.log" 2>&1
BENDER_NATIVE_KNOWN_CALL=0 ./build/bender tools/callgraph.ben test/fixtures/native-known-call-loop.ben --emit-native-lib "$root/loop" >"$root/loop.log" 2>&1
python3 - "$root" <<'PY'
from pathlib import Path
import re,sys
r=Path(sys.argv[1])
for mode in ['control','candidate']:
 s=(r/mode/'native.c').read_text();s=s[:s.index('static Bender cfun_executor_register')]
 if mode=='candidate':
  s=s[s.index('static BENDER_THREAD_LOCAL'):]
  s=re.sub(r'\bnx_(\d+)',lambda m:'nx_'+str(int(m[1])+100),s)
 (r/(mode+'.c')).write_text(s)
s=(r/'loop/native.c').read_text();s=s[s.index('static BENDER_THREAD_LOCAL'):s.index('static Bender cfun_executor_register')]
s=re.sub(r'\bnx_(\d+)',lambda m:'nx_'+str(int(m[1])+200),s)
(r/'loop.c').write_text(s)
PY
${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core -DBENDER_NATIVE_EXECUTORS \
 "-DKNOWN_CONTROL_C=\"$root/control.c\"" "-DKNOWN_CANDIDATE_C=\"$root/candidate.c\"" \
 test/native-known-call.c build/libbender.a -lm -lpthread -ldl -o "$root/test" >"$root/build.log" 2>&1
"$root/test" test/fixtures/native-call-residual.ben test/fixtures/native-known-call-loop.ben >"$root/test.log" 2>&1
cat "$root/test.log"
python3 - "$root" <<'PY'
from pathlib import Path
import sys
r=Path(sys.argv[1]);s=Path('build/c/bender.c').read_text()
marker='!bender_native_revalidate(def)) return 0;'
assert s.count(marker)==1
s=s.replace(marker,'!(++known_gate_revalidations, bender_native_revalidate(def))) return 0;')
s='uint64_t known_gate_revalidations;\n'+s
s='uint64_t known_lookup_count;\n#define BENDER_NATIVE_KNOWN_LOOKUP_HOOK(D) (++known_lookup_count)\n'+s
# uint64_t must be declared before generated amalgamation head.
s='#include <stdint.h>\n'+s
(r/'counted.c').write_text(s)
PY
for mode in counted portable nonnanbox sanitized; do
 flags="-DBENDER_NATIVE_EXECUTORS -DKNOWN_LOOKUP_COUNTED -include $PWD/test/native-known-call-observe.h"
 case "$mode" in portable) flags="$flags -DBENDER_NO_COMPUTED_GOTOS";; nonnanbox) flags="$flags -DBENDER_NO_NANBOX";; sanitized) flags="$flags -fsanitize=address,undefined -fno-omit-frame-pointer";; esac
 ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf $flags -c "$root/counted.c" -o "$root/$mode.o" >"$root/$mode-build.log" 2>&1
 ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core $flags \
  "-DKNOWN_CONTROL_C=\"$root/control.c\"" "-DKNOWN_CANDIDATE_C=\"$root/candidate.c\"" \
  "-DKNOWN_LOOP_C=\"$root/loop.c\"" test/native-known-call.c "$root/$mode.o" -lm -lpthread -ldl -o "$root/$mode" >>"$root/$mode-build.log" 2>&1
 "$root/$mode" test/fixtures/native-call-residual.ben test/fixtures/native-known-call-loop.ben >"$root/$mode.log" 2>&1
 cat "$root/$mode.log"
done

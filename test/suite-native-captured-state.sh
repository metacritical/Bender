#!/bin/sh
# AI-authored Stage B integration gate. No benchmark measurements.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
cd "$root"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/captured-stage-b.XXXXXXXX")
export BENDER_NO_PROFILE=1
for mode in unset off on; do
  case "$mode" in unset) unset BENDER_NATIVE_CAPTURED_STATE_LEAF;; off) export BENDER_NATIVE_CAPTURED_STATE_LEAF=0;; on) export BENDER_NATIVE_CAPTURED_STATE_LEAF=1;; esac
  BENDER_NATIVE_EXECUTORS=1 ./build/bender tools/callgraph.ben bench/benchmarksgame/fasta.ben --emit-native-lib "$tmp/$mode" >"$tmp/$mode.log" 2>&1
done
cmp "$tmp/unset/native.c" "$tmp/off/native.c"
cmp "$tmp/unset/native-executors.txt" "$tmp/off/native-executors.txt"
if grep -q ' gen-random$' "$tmp/off/native-executors.txt"; then echo "$tmp/off/native-executors.txt: unexpected match" >&2; exit 1; fi
grep -q '^1 gen-random$' "$tmp/on/native-executors.txt"
# Generation-1 flags do not satisfy the exact reviewed definition predicate.
BENDER_CODEGEN_SUPEROPS=0 BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_CAPTURED_STATE_LEAF=1 \
  ./build/bender tools/callgraph.ben bench/benchmarksgame/fasta.ben --emit-native-lib "$tmp/gen1" >"$tmp/gen1.log" 2>&1
if grep -q ' gen-random$' "$tmp/gen1/native-executors.txt"; then echo "$tmp/gen1/native-executors.txt: unexpected match" >&2; exit 1; fi
python3 - "$tmp/on/native.c" <<'PY'
import pathlib, sys
s=pathlib.Path(sys.argv[1]).read_text()
a=s.index('static BenderNativeStep nx_1('); b=s.index('static const BenderNativeCode nx_1_code',a)
s=s[a:b]
assert 'bender_verify(' not in s and 'bender_native_revalidate' not in s
assert s.count('v[4] = s[2]; CAP_COMMIT(); CAP_AFTER(7);') == 1
assert '#define CAP_EXIT(k) do { *pc = d->bytecode + (k); CAP_VMEXIT(); return BENDER_NATIVE_VM; } while (0)' in s
assert 'if (env->offset < 0) CAP_GUARD(1);' in s
PY
${CC:-cc} -std=c11 -O2 -ffp-contract=off -fno-fast-math -Wno-unknown-pragmas \
  -DBENDER_NATIVE_EXECUTORS -I src/include -I src/conf -I src/core \
  -DNATIVE_EXECUTOR_C="\"$tmp/on/native.c\"" test/native-captured-production.c \
  build/libbender.a -lm -ldl -lpthread -o "$tmp/differential"
"$tmp/differential"
${CC:-cc} -std=c11 -O2 -ffp-contract=off -fno-fast-math -Wno-unknown-pragmas \
  -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=0 -I src/include -I src/conf -I src/core \
  -DNATIVE_EXECUTOR_C="\"$tmp/on/native.c\"" test/native-captured-production.c \
  build/libbender.a -lm -ldl -lpthread -o "$tmp/differential-no-telemetry"
"$tmp/differential-no-telemetry"
${CC:-cc} -std=c11 -O2 -ffp-contract=off -fno-fast-math -Wno-unknown-pragmas \
  -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_RETIRE_CENSUS=1 -I src/include -I src/conf -I src/core \
  -DNATIVE_EXECUTOR_C="\"$tmp/on/native.c\"" test/native-captured-production.c \
  build/libbender.a -lm -ldl -lpthread -o "$tmp/differential-census"
"$tmp/differential-census"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I src/include -I src/conf \
  test/native-captured-admission.c build/libbender.a -lm -ldl -lpthread -o "$tmp/admission"
"$tmp/admission"
# Preserve the actual FASTA body and append read-only telemetry to its exit.
python3 - "$tmp/fasta.ben" <<'PY'
import pathlib,sys
s=pathlib.Path('bench/benchmarksgame/fasta.ben').read_text()
needle='(os/exit (do (main) 0))'
assert s.count(needle)==1
s=s.replace(needle, '''(os/exit (do (main)
  (when (get (curenv) 'executor-captured-stats)
    (def cs ((get (curenv) 'executor-captured-stats) :value))
    (def st ((get (curenv) 'executor-stats) :value))
    (def c (cs 1)) (def x (st 1))
    (assert (= 8000 (c 0))) (assert (= 8000 (x 0)))
    (assert (= 104000 (x 3))) (assert (= 8000 (x 4)))
    (assert (= 6 (length x)))
    (eprint "captured-commits=" (c 0))) 0))''')
pathlib.Path(sys.argv[1]).write_text(s)
PY
BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_CAPTURED_STATE_LEAF=1 ./build/bender --aot "$tmp/fasta.ben" --native --no-auto-pgo --native-telemetry -o "$tmp/fasta" >"$tmp/build.log" 2>&1
"$tmp/fasta" 1000 >"$tmp/fasta.out" 2>"$tmp/fasta.err"
cmp "$tmp/fasta.out" bench/benchmarksgame/expected/fasta.1000.out
grep -q 'captured-commits=8000' "$tmp/fasta.err"
echo "AI-authored captured-state Stage B gates passed; artifacts: $tmp"

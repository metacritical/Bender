#!/bin/sh
# AI-authored Phase 4 build only. No production edits or benchmark invocations.
set -eu
[ "$#" -eq 1 ] || { echo 'usage: sh test/native-call-residual-build.sh NEW_OUTDIR' >&2; exit 2; }
[ "$(uname -s):$(uname -m)" = Darwin:arm64 ] || { echo 'Phase 4 protocol is scoped to Darwin arm64' >&2; exit 1; }
case "$1" in /*) out=$1 ;; *) out=$PWD/$1 ;; esac
[ ! -e "$out" ]
mkdir "$out"
cp test/fixtures/native-call-residual.ben "$out/source.ben"
cp test/native-call-residual.c "$out/driver.c"
cp build/c/bender.c "$out/runtime.c"
# Use normal callgraph publication with optional unrelated native tiers disabled.
python3 - "$out" <<'PY'
import os, pathlib, subprocess, sys
out = pathlib.Path(sys.argv[1])
env = {k: v for k, v in os.environ.items() if not k.startswith('BENDER_')}
env.update(BENDER_NO_PROFILE='1', BENDER_NATIVE_EXECUTORS='1', BENDER_NATIVE_PRIVATE_CALLS='1',
           BENDER_NATIVE_SCALAR_LOOP='0', BENDER_NATIVE_NUMERIC_LOOP='0',
           BENDER_NATIVE_SCALAR_RANGE='0', BENDER_NATIVE_SCALAR_WRITE_TAGS='0', BENDER_NATIVE_S4='0')
with (out/'emit.log').open('w') as log:
    subprocess.run(['./build/bender', 'tools/callgraph.ben', str(out/'source.ben'), '--emit-native-lib',
                    str(out/'generated')], env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
p = out/'generated'
want = '\n'.join(f'{i} residual-{n}' for i, n in enumerate(('add','mul','edge','light','rich','direct'), 1))
assert (p/'native-executors.txt').read_text().strip() == want
assert not (p/'native-names.txt').read_text().strip()
assert (p/'native.c').read_text().count('static const BenderNativePrivateSpec ') == 3
# Count real entry calls in a separate scratch amalgamation. The timed runtime
# is an exact copy of the existing amalgamation, not this derived source.
s = (out/'runtime.c').read_text()
a = 'int bender_native_matches(BenderFuncDef *d, const BenderNativeCode *n) {'
b = 'int bender_verify(BenderFuncDef *def) {'
assert s.count(a) == s.count(b) == 1
s = s.replace(a, 'uint64_t residual_match_count;\n'+a+'\n    ++residual_match_count;')
s = s.replace(b, 'uint64_t residual_verify_count;\n'+b+'\n    ++residual_verify_count;')
(out/'runtime-count.c').write_text(s)
PY
cc=${CC:-/usr/bin/clang}
flags='-O3 -g -ffp-contract=off -fno-fast-math -fno-lto -mcpu=apple-m1 -target arm64-apple-macosx26.0.0'
"$cc" --version > "$out/compiler.txt"
sw_vers > "$out/os.txt"
sysctl -n hw.model hw.ncpu > "$out/host.txt"
printf '%s\n' "$flags" > "$out/flags.txt"
git rev-parse HEAD > "$out/commit.txt"
for kind in timed attribution; do
    rt=$out/runtime.c
    attr=0
    if [ "$kind" = attribution ]; then rt=$out/runtime-count.c; attr=1; fi
    "$cc" $flags -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=$attr \
        -Isrc/include -Isrc/conf -c "$rt" -o "$out/runtime-$kind.o" >"$out/build-$kind.log" 2>&1
    "$cc" $flags -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_PRIVATE_CALLS=1 \
        -DBENDER_NATIVE_TELEMETRY=$attr -DRESIDUAL_ATTRIBUTION=$attr \
        "-DRESIDUAL_NATIVE_C=\"$out/generated/native.c\"" -Isrc/include -Isrc/conf -Isrc/core \
        "$out/driver.c" "$out/runtime-$kind.o" -lm -lpthread -ldl -o "$out/$kind" >>"$out/build-$kind.log" 2>&1
    nm -n "$out/$kind" > "$out/symbols-$kind.txt"
done
# Confirm measurement recompilation did not accidentally include the probes.
if grep -E 'residual_(match_count|verify_count|hook)' "$out/symbols-timed.txt"; then echo "$out/symbols-timed.txt: unexpected match" >&2; exit 1; fi
shasum -a 256 "$out/source.ben" "$out/driver.c" "$out/runtime.c" "$out/runtime-count.c" \
    "$out/generated/native.c" "$out/timed" "$out/attribution" >"$out/build.sha256"
printf 'Build only: %s\n' "$out"

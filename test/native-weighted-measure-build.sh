#!/bin/sh
# AI-authored build-only setup for fixed-protocol measurement. No timing here.
set -eu
: "${BENDER_WEIGHTED_MEASURE_ROOT:?set a fresh private output directory}"
root=$BENDER_WEIGHTED_MEASURE_ROOT
mkdir -p "$root"
root=$(cd "$root" && pwd)
BENDER_NATIVE_NUMERIC_LOOP=0 ./build/bender test/native-weighted-loop-emit.ben "$root/control.c" 910
BENDER_NATIVE_NUMERIC_LOOP=1 ./build/bender test/native-weighted-loop-emit.ben "$root/resident.c" 911
./build/bender -e '(import ./tools/loop-executor :as ex) (prin ex/nanbox-inline-prelude)' > "$root/prelude.c"
cc=${CC:-cc}
"$cc" --version > "$root/compiler.txt"
printf '%s\n' '-O3 -g -ffp-contract=off -fwrapv -fno-math-errno -fno-trapping-math -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=0' > "$root/flags.txt"
"$cc" -O3 -g -ffp-contract=off -fwrapv -fno-math-errno -fno-trapping-math \
    -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=0 -Isrc/include -Isrc/conf \
    -c build/c/bender.c -o "$root/runtime.o" > "$root/runtime-build.log" 2>&1
for telemetry in 0 1; do
    "$cc" -O3 -g -ffp-contract=off -fwrapv -fno-math-errno -fno-trapping-math \
        -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=$telemetry \
        -Isrc/include -Isrc/conf -Isrc/core \
        "-DWEIGHTED_PRELUDE_C=\"$root/prelude.c\"" \
        "-DWEIGHTED_CONTROL_C=\"$root/control.c\"" \
        "-DWEIGHTED_RESIDENT_C=\"$root/resident.c\"" \
        test/native-weighted-measure.c "$root/runtime.o" -lm -lpthread -ldl \
        -o "$root/measure-$telemetry" > "$root/measure-$telemetry-build.log" 2>&1
    "$cc" -O3 -ffp-contract=off -fwrapv -fno-math-errno -fno-trapping-math \
        -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_TELEMETRY=$telemetry \
        -Isrc/include -Isrc/conf -Isrc/core \
        "-DWEIGHTED_PRELUDE_C=\"$root/prelude.c\"" \
        "-DWEIGHTED_CONTROL_C=\"$root/control.c\"" \
        "-DWEIGHTED_RESIDENT_C=\"$root/resident.c\"" \
        -S test/native-weighted-measure.c -o "$root/measure-$telemetry.s" \
        > "$root/assembly-$telemetry.log" 2>&1
done
python3 - "$root" <<'PY'
import hashlib,json,subprocess,sys
from pathlib import Path
r=Path(sys.argv[1]); files=['Makefile','src/include/bender.h','src/conf/benderconf.h',
'build/c/bender.c','tools/loop-executor.ben','tools/loop-executor-plan.ben','tools/native-numeric-loop.ben',
 'tools/bytecode-compat.ben','test/native-weighted-loop-emit.ben',
 'test/native-weighted-measure.c','test/native-weighted-measure.py',
 'test/native-weighted-measure-build.sh','docs/internals/numeric-loop-measurement-protocol.md']
files += [str(r/p) for p in ['control.c','resident.c','prelude.c','runtime.o',
'measure-0','measure-1','measure-0.s','measure-1.s','flags.txt','compiler.txt']]
manifest={'baseline':subprocess.check_output(['git','rev-parse','HEAD'],text=True).strip(),
'files':{str(Path(p).resolve()):hashlib.sha256(Path(p).read_bytes()).hexdigest() for p in files}}
(r/'build-manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
PY
printf 'measurement binaries built, not yet timed: %s\n' "$root"

#!/bin/sh
# AI-authored narrow existing-executor witness; not a broad native/AOT gate.
# Requires a hash-verified isolated runtime from suite-compile-escape-report.sh.
# RIPWIRE_TEST_DEPS: src/core/bytecode.c src/core/bytecode_inventory.c src/core/compile_api.c test/c/test-compile-escape-report-native.c test/c0-fixture-source.py
set -eu
: "${C0_FIXTURE_SOURCE:?select source-verified isolated fixture directory}"
root=$C0_FIXTURE_SOURCE
export BENDER_NO_PROFILE=1
python3 test/c0-fixture-source.py verify "$root"
mkdir -p "$root/cache"
export XDG_CACHE_HOME="$root/cache"
BENDER_NATIVE_EXECUTORS=1 "$root/bender" tools/callgraph.ben \
    test/fixtures/native-executor.ben --emit-native-lib "$root/native-generated" \
    > "$root/native-emitter.log" 2>&1
id=$(awk '$2 == "numeric-sum" {print $1}' "$root/native-generated/native-executors.txt")
test "$(printf '%s\n' "$id" | wc -w | tr -d ' ')" = 1
shasum -a 256 "$root/native-generated/native.c" \
    "$root/native-generated/native-executors.txt" > "$root/native-generated.sha256"
for mode in off on; do
    nativeflag=
    if [ "$mode" = on ]; then nativeflag=-DBENDER_NATIVE_EXECUTORS; fi
    python3 - "$root" "$mode" "$id" "$nativeflag" <<'PY'
import hashlib, json, os, pathlib, shlex, shutil, subprocess, sys
root = pathlib.Path(sys.argv[1])
mode, identity, nativeflag = sys.argv[2:]
compiler = shlex.split(os.environ.get('CC', 'cc'))
flags = shlex.split(os.environ.get('C0_TEST_CFLAGS', '-O1 -g -ffp-contract=off'))
source = json.loads((root / 'provenance.json').read_text())
assert source['compiler'] == compiler, 'C0 native compiler differs from verified fixture compiler'
assert source['fixture_flags'] == flags, 'C0 native flags differ from verified fixture flags'
command = compiler + flags + ([nativeflag] if nativeflag else []) + [
    '-std=c99', '-Isrc/include', '-Isrc/conf',
    '-DC0_AMALGAMATION="' + str(root / 'bender.c') + '"',
    '-DNATIVE_EXECUTOR_C="' + str(root / 'native-generated/native.c') + '"',
    '-DC0_NATIVE_CODE=nx_' + identity + '_code',
    '-DC0_NATIVE_ENTRIES=nx_' + identity + '_entries',
    '-DC0_NATIVE_OPS=nx_' + identity + '_ops',
    'test/c/test-compile-escape-report-native.c', '-lm', '-lpthread', '-ldl',
    '-o', str(root / ('native-' + mode))]
version = subprocess.run(compiler + ['--version'], check=True, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, text=True).stdout
with (root / ('native-' + mode + '-build.log')).open('wb') as log:
    subprocess.run(command, check=True, stdout=log, stderr=log)
binary = root / ('native-' + mode)
provenance = {'argv': command, 'compiler_resolved': shutil.which(compiler[0]),
              'compiler_version': version, 'base_flags': flags, 'mode': mode,
              'binary_sha256': hashlib.sha256(binary.read_bytes()).hexdigest(),
              'environment_scope': 'Not hermetic: CPATH, SDK and toolchain environment are not pinned'}
(root / ('native-' + mode + '-provenance.json')).write_text(
    json.dumps(provenance, indent=2, sort_keys=True) + '\n')
PY
    python3 test/c0-fixture-source.py verify "$root"
    shasum -a 256 -c "$root/native-generated.sha256" > "$root/native-$mode-hash-check.log"
    # POSIX sh has no pipefail: check the executable, not tee's exit status.
    "$root/native-$mode" > "$root/native-$mode.log" 2>&1
    cat "$root/native-$mode.log"
done
printf 'C0 existing executor evidence: %s\n' "$root"

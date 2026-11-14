#!/bin/sh
# AI-authored C0 private-field contracts, source-verified isolated runtime.
# NEVER links/rebuilds an incidental build archive. Default generates current
# source in a unique private directory. C0_FIXTURE_SOURCE selects a prior
# isolated directory ONLY after all source/generated hashes and flags verify.
# Optional C0_TEST_CFLAGS must match its manifest (including sanitizer switches).
# RIPWIRE_TEST_DEPS: src/core/bytecode.c src/core/bytecode_inventory.c src/core/compile_api.c src/core/compile.h test/c/test-compile-escape-report.c test/c0-fixture-source.py
set -eu
export BENDER_NO_PROFILE=1
export C0_TEST_CFLAGS=${C0_TEST_CFLAGS:--O1 -g -ffp-contract=off}
if [ -n "${C0_FIXTURE_SOURCE:-}" ]; then
    root=$C0_FIXTURE_SOURCE
else
    mkdir -p tmp/c0-fixtures
    root=$(mktemp -d "$PWD/tmp/c0-fixtures/run-XXXXXXXX")
    python3 test/c0-fixture-source.py generate "$root"
fi
python3 test/c0-fixture-source.py verify "$root"
python3 test/c0-fixture-source.py self-test "$root"
python3 - "$root" <<'PY'
import json, os, pathlib, shlex, sys
m = json.loads((pathlib.Path(sys.argv[1]) / 'provenance.json').read_text())
assert m['fixture_flags'] == shlex.split(os.environ['C0_TEST_CFLAGS']), 'C0 fixture flag mismatch'
assert m['compiler'] == shlex.split(os.environ.get('CC', 'cc')), 'C0 compiler mismatch'
PY
${CC:-cc} $C0_TEST_CFLAGS -std=c99 -Isrc/include -Isrc/conf \
    "-DC0_AMALGAMATION=\"$root/bender.c\"" \
    test/c/test-compile-escape-report.c -lm -lpthread -ldl -o "$root/contracts" \
    > "$root/contracts-build.log" 2>&1
python3 test/c0-fixture-source.py verify "$root"
"$root/contracts"
${CC:-cc} $C0_TEST_CFLAGS -std=c99 -Isrc/include -Isrc/conf \
    "-DC0_AMALGAMATION=\"$root/bender.c\"" \
    test/c/test-inline-branch-encoding.c -lm -lpthread -ldl -o "$root/inline-branches" \
    > "$root/inline-branches-build.log" 2>&1
python3 test/c0-fixture-source.py verify "$root"
"$root/inline-branches"
"$root/bender" test/fixtures/inline-branch-encoding.ben
"$root/bender" test/suite-compile-escape-report.ben
printf 'C0 source-verified focused evidence: %s\n' "$root"

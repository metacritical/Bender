#!/bin/sh
# AI-authored scalar store-materialization consistency diagnostic; not a
# semantic parity, complete publication, or pointer-root proof.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set scratch root}"
: "${XDG_CACHE_HOME:?set cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-scalar-audit-XXXXXXXX")
bender=${BENDER_TEST_BIN:-./build/bender}
cc=${CC:-cc}
export BENDER_NO_PROFILE=1 BENDER_NATIVE_NUMERIC_LOOP=0
BENDER_NATIVE_SCALAR_LOOP=1 "$bender" test/native-scalar-loop-emit.ben "$root/resident.c" 300 > "$root/emit.log" 2>&1
BENDER_NATIVE_SCALAR_LOOP=0 "$bender" test/native-scalar-loop-emit.ben "$root/generic.c" 310 >> "$root/emit.log" 2>&1
BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_SCALAR_LOOP=1 "$bender" tools/callgraph.ben test/fixtures/native-scalar-loop.ben --emit-native-lib "$root/pipeline" > "$root/pipeline.log" 2>&1
flags="-O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS -DBENDER_NATIVE_SCALAR_AUDIT=1 -DBENDER_QUANTUM_BUDGET=2 ${SCALAR_AUDIT_EXTRA_FLAGS:-}"
$cc $flags -Isrc/include -Isrc/conf -c build/c/bender.c -o "$root/runtime.o"
build() {
    $cc $flags -Isrc/include -Isrc/conf -Isrc/core \
        "-DNATIVE_SCALAR_RESIDENT_C=\"$1\"" \
        "-DNATIVE_SCALAR_GENERIC_C=\"$root/generic.c\"" \
        "-DNATIVE_SCALAR_PIPELINE_C=\"$root/pipeline/native.c\"" \
        test/native-scalar-loop.c "$root/runtime.o" -lm -lpthread -ldl -o "$2"
}
build "$root/resident.c" "$root/positive"
"$root/positive" test/fixtures/native-scalar-loop.ben > "$root/positive.log" 2>&1
# Suppress one real bool store on every occurrence of the same writeback site.
# The first zero-trip case writes false over a number, so tag verification fails.
python3 - "$root/resident.c" "$root/mutant.c" <<'PY'
import sys
s = open(sys.argv[1]).read()
old = 's[4] = bender_wrap_boolean(nxsl_b_[4]);'
assert old in s
s = s.replace(old, '(void)0; /* AI-authored missing-store mutant */')
open(sys.argv[2], 'w').write(s)
PY
build "$root/mutant.c" "$root/mutant"
ulimit -c 0 || :
set +e
"$root/mutant" test/fixtures/native-scalar-loop.ben > "$root/mutant.log" 2>&1
rc=$?
set -e
if [ "$rc" -ne 134 ] || ! grep -q 'scalar materialization audit failed' "$root/mutant.log"; then
    echo "mutant did not abort in the audit (status $rc); see $root/mutant.log" >&2
    exit 1
fi
# Wrong-value mutant retains a real store but inverts the boolean payload.
python3 - "$root/resident.c" "$root/wrong-value.c" <<'PY'
import sys
s = open(sys.argv[1]).read()
old = 's[4] = bender_wrap_boolean(nxsl_b_[4]);'
assert old in s
s = s.replace(old, 's[4] = bender_wrap_boolean(!nxsl_b_[4]);')
open(sys.argv[2], 'w').write(s)
PY
build "$root/wrong-value.c" "$root/wrong-value"
set +e
"$root/wrong-value" test/fixtures/native-scalar-loop.ben > "$root/wrong-value.log" 2>&1
rc=$?
set -e
if [ "$rc" -ne 134 ] || ! grep -q 'scalar materialization audit failed' "$root/wrong-value.log"; then
    echo "wrong-value mutant did not abort in the audit (status $rc); see $root/wrong-value.log" >&2
    exit 1
fi
# Suppress operational dirty marking while leaving audit tracking untouched.
python3 - "$root/resident.c" "$root/dirty-bit.c" <<'PY'
import sys
s = open(sys.argv[1]).read()
old = 'nxsl_dirty_[4] = 1;'
assert old in s
s = s.replace(old, '(void)0; /* AI-authored missing dirty-bit mutant */')
open(sys.argv[2], 'w').write(s)
PY
build "$root/dirty-bit.c" "$root/dirty-bit"
set +e
"$root/dirty-bit" test/fixtures/native-scalar-loop.ben > "$root/dirty-bit.log" 2>&1
rc=$?
set -e
if [ "$rc" -ne 134 ] || ! grep -q 'scalar materialization audit failed' "$root/dirty-bit.log"; then
    echo "dirty-bit mutant did not abort in the audit (status $rc); see $root/dirty-bit.log" >&2
    exit 1
fi
echo "AI-authored scalar store-materialization positive and three negative mutants passed: $root"
# Exercise dynamic tag-dispatch with identical flags for generated C and runtime.
if [ "${SCALAR_AUDIT_DISPATCH_CASE:-0}" != 1 ]; then
    SCALAR_AUDIT_DISPATCH_CASE=1 SCALAR_AUDIT_EXTRA_FLAGS="${SCALAR_AUDIT_EXTRA_FLAGS:-} -DBENDER_NATIVE_SCALAR_WRITE_TAGS=0" sh "$0"
fi

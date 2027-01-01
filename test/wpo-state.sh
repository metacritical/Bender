#!/bin/sh
# AI-authored Phase 5B gate. From the checkout root: make all && sh test/wpo-state.sh
# Requires a native-executor build, a binary64 Clang/GCC host, and Python 3.
set -eu
: "${CC:=cc}"
export CC LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_EXECUTORS=1
unset BENDER_WPO_STATE BENDER_NATIVE_CAPTURED_STATE_LEAF BENDER_NATIVE_FORCE_DEOPT
unset BENDER_WPO_STATE_U32 BENDER_WPO_STATE_LITERALS BENDER_WPO_STATE_CALL BENDER_NATIVE_U32_REM
unset BENDER_WPO_STATE_TEST_ID BENDER_GC_VERIFY BENDER_HEAP_VERIFY BENDER_QUANTUM_REFILL
root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-state.XXXXXXXX")
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO captured-state artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

fixture=test/suite-wpo-state.ben
./build/bender --no-jit "$fixture" >"$root/vm.out" 2>"$root/vm.err" ||
    { cat "$root/vm.err" >&2; exit 1; }
"$CC" -Ibuild -E -P -x c - >"$root/capability" <<'EOF'
#include <bender.h>
#include <float.h>
#if defined(BENDER_NATIVE_EXECUTORS) && FLT_EVAL_METHOD == 0 && FLT_RADIX == 2 \
    && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024 && (defined(__clang__) || defined(__GNUC__))
wpo_state_supported
#endif
EOF
if ! grep -qx wpo_state_supported "$root/capability"; then
    echo 'SKIP WPO captured-state native gate: unsupported executor or floating-point target'
    exit 0
fi

compile() {
    mode=$1 source=$2
    shift 2
    ./build/bender --aot "$source" --native --native-telemetry --no-auto-pgo --no-jit \
        -o "$root/$mode" "$@" >"$root/$mode.log" 2>&1 ||
        { cat "$root/$mode.log" >&2; exit 1; }
}
compile default "$fixture" -c
BENDER_WPO_STATE=0 compile off "$fixture"
BENDER_WPO_STATE=1 compile on "$fixture"
for name in native.c native-executors.txt native-continuations.txt; do
    cmp "$root/default-native/$name" "$root/off-native/$name"
done
if grep -Eq 'BENDER_NATIVE_CAPTURED_NUMERIC|BENDER_NATIVE_CAPTURE_READ' "$root/off-native/native.c"; then
    echo 'disabled captured-state specialization emitted native C' >&2
    exit 1
fi
on_id=$(awk '$2 == "wpo-state-step" {print $1}' "$root/on-native/native-executors.txt")
test -n "$on_id"
python3 - "$root/on-native/native.c" "$on_id" <<'PY'
from pathlib import Path
import sys

text = Path(sys.argv[1]).read_text()
tag = f"nx_{sys.argv[2]}"
body = text.split(f"static BenderNativeStep {tag}(", 1)[1].split("#undef WPOS_FP", 1)[0]
assert "bender_native_captured_values" in body
assert body.count(" = v[") == 1  # forwarded loads, including after either store
assert body.count("WPOS_COUNT(_commits)") == 2
assert body.index("v[") < body.index("WPOS_RETIRE(0)")
for pc in (2, 5):
    assert body.index("WPOS_COUNT(_commits)", body.index(f"WPOS_SEAM({pc})")) \
        < body.index(f"WPOS_RETIRE({pc})")
assert "goto wpo_state_exit_7;" in body
assert "*pc = d->bytecode + 4;" in body
assert "bender_wrap_number(wpos_result_1)" in body
assert f"{tag}_mask[] = {{1}}" in text
PY

run() {
    binary=$1 mode=$2
    shift 2
    env "$@" "$root/$binary" >"$root/$mode.out" 2>"$root/$mode.err" ||
        { cat "$root/$mode.err" >&2; exit 1; }
    cmp "$root/vm.out" "$root/$mode.out"
}
run off off
run on on BENDER_WPO_STATE_TEST_ID="$on_id"
run on forced BENDER_WPO_STATE_TEST_ID="$on_id" BENDER_NATIVE_FORCE_DEOPT=1
run on verify BENDER_WPO_STATE_TEST_ID="$on_id" BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1 BENDER_QUANTUM_REFILL=0
grep -Fx 'wpo-state-evidence commits=11 forced=0 storage=0 range=1 type=2 entries=7 ops=40' "$root/on.err"
grep -Fx 'wpo-state-evidence commits=0 forced=7 storage=0 range=0 type=0 entries=7 ops=0' "$root/forced.err"
grep -Fx 'wpo-state-evidence commits=11 forced=0 storage=0 range=1 type=2 entries=7 ops=40' "$root/verify.err"

"$CC" -std=c99 -O2 -ffp-contract=off -fno-fast-math \
    -Ibuild -Isrc/include -Isrc/conf -iquote src/core \
    -DWPO_STATE_NATIVE_C="\"$root/on-native/native.c\"" -DWPO_STATE_EXECUTOR="nx_$on_id" \
    test/wpo-state-seams.c build/libbender.a -lm -ldl -lpthread -o "$root/seams"
"$root/seams"

fasta=bench/benchmarksgame/fasta.ben
BENDER_WPO_STATE=1 compile fasta "$fasta"
grep -q ' = nx_int_rem(wpos_result_' "$root/fasta-native/native.c"
grep -q 'BENDER_NATIVE_CAPTURE_READ' "$root/fasta-native/native.c"
./build/bender --no-jit "$fasta" 1000 >"$root/fasta.vm"
cmp "$root/fasta.vm" bench/benchmarksgame/expected/fasta.1000.out

# Exercise the same linked prefix with the optional integer chain and the
# generic remainder helper both present. AI-authored by OpenAI GPT-6.3 Astra.
BENDER_WPO_STATE=1 BENDER_WPO_STATE_U32=1 compile u32 "$fasta"
BENDER_WPO_STATE=1 BENDER_WPO_STATE_U32=1 BENDER_NATIVE_U32_REM=1 compile combined "$fixture"
run combined combined
generated=$root/u32-native/native.c
grep -Fq 'uint32_t wpos_u32_6 = wpos_u32_4 % wpos_load_5_u32;' "$generated"
grep -Fq 'v[4] = bender_wrap_number(((double)wpos_u32_6));' "$generated"
id=$(awk '$2 == "gen-random" {print $1}' "$root/u32-native/native-executors.txt")
test -n "$id"
"$CC" -std=c99 -O2 -ffp-contract=off -fno-fast-math \
    -Ibuild -Isrc/include -Isrc/conf -iquote src/core \
    -DWPO_STATE_NATIVE_C="\"$generated\"" -DWPO_STATE_EXECUTOR="nx_$id" \
    test/wpo-state-u32.c build/libbender.a -lm -ldl -lpthread -o "$root/u32-seams"
"$root/u32-seams"

# Validate each lexical candidate at its live load. Use the very same
# registered descriptor with a different closure and changed storage.
# AI-authored by OpenAI GPT-6.3 Astra.
(unset BENDER_NATIVE_U32_REM BENDER_WPO_STATE_U32
 BENDER_WPO_STATE=1 BENDER_WPO_STATE_LITERALS=1 compile hints-only "$fasta" -c)
cmp "$root/fasta-native/native.c" "$root/hints-only-native/native.c"
(unset BENDER_NATIVE_U32_REM
 BENDER_WPO_STATE=1 BENDER_WPO_STATE_U32=1 BENDER_WPO_STATE_LITERALS=1 compile literal "$fasta")
generated=$root/literal-native/native.c
grep -Fq 'uint32_t wpos_u32_6 = wpos_u32_4 % 139968u;' "$generated"
for pc in 1 3 5; do
    grep -Fq "if (wpos_load_${pc}_bits != wpos_load_${pc}_want) WPOS_GUARD($pc, 2);" "$generated"
done
"$CC" -std=c99 -O2 -ffp-contract=off -fno-fast-math \
    -Ibuild -Isrc/include -Isrc/conf -iquote src/core -DWPO_TEST_LITERALS=1 \
    -DWPO_STATE_NATIVE_C="\"$generated\"" -DWPO_STATE_EXECUTOR="nx_$id" \
    test/wpo-state-u32.c build/libbender.a -lm -ldl -lpthread -o "$root/literal-seams"
"$root/literal-seams"

for image in "$root/fasta" "$root/u32" "$root/literal"; do
    "$image" --work-profile "$image.json" 1000 >"$image.native" 2>"$image.err"
    BENDER_NATIVE_NO_CONTINUATION=1 "$image" --work-profile "$image-no-cont.json" 1000 >"$image.no-cont" 2>"$image-no-cont.err"
    BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1 "$image" 1000 >"$image.verified" 2>"$image-verified.err"
    BENDER_NATIVE_FORCE_DEOPT=1 "$image" 1000 >"$image.forced" 2>"$image-forced.err"
    for output in native no-cont verified forced; do
        cmp "$root/fasta.vm" "$image.$output"
    done
    python3 - "$image.json" "$image-no-cont.json" <<'PY'
import json
from pathlib import Path
import sys

profile, disabled = (json.loads(Path(path).read_text()) for path in sys.argv[1:])
rows = profile["top_native_ops"]
active = profile["deterministic"]
control = disabled["deterministic"]
assert active["chained_calls"] == 16000 and control["chained_calls"] == 0, (active, control)
assert active["interpreted_calls"] + 16000 <= control["interpreted_calls"], (active, control)
assert active["continuation_refusals"] == 0, active
random = next(row for row in rows if row["name"] == "gen-random")
assert random["entries"] == 8000 and random["ops"] == 104000, random
print(f"FASTA gen-random: {random['entries']} native entries, {random['ops']} retired words")
PY
done
echo 'PASS WPO captured numeric state: disabled identity, native and forced VM parity, GC, FASTA'

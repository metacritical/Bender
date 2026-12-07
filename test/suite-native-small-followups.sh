#!/bin/sh
# AI-authored gate for two small native follow-ups:
#  1. Tier-A C names stay distinct for Bender names that differ only by
#     operator characters (native-name-collide.ben builds and matches the
#     interpreter; the generated C defines each kernel once);
#  2. NaN constants with payload and sign reach Tier-A kernels through ldc and
#     are emitted by exact bits (NXTA_BITS), bit-exact against the interpreter.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-small-followups-XXXXXXXX")
echo "native small follow-ups evidence: $root"
for fx in native-name-collide native-nan-const; do
    cp "test/$fx.ben" "$root/$fx.ben"
    BENDER_NO_PROFILE=1 ./build/bender "test/$fx.ben" >"$root/$fx.interp" </dev/null
    BENDER_NO_PROFILE=1 ./build/bender --aot "$root/$fx.ben" --native \
        --no-auto-pgo --no-jit -o "$root/$fx" >"$root/$fx.build.log" 2>&1 </dev/null ||
        { echo "$fx: --aot --native failed:" >&2; tail -20 "$root/$fx.build.log" >&2; exit 1; }
    BENDER_NO_PROFILE=1 BENDER_JIT=off "$root/$fx" >"$root/$fx.native" 2>"$root/$fx.err" </dev/null
    cmp "$root/$fx.native" "$root/$fx.interp" ||
        { echo "$fx: --native output differs from the interpreter" >&2; exit 1; }
done
c="$root/native-name-collide-native/native.c"
grep -q 'registered 6 wrappers' "$root/native-name-collide.err" ||
    { echo "native-name-collide: expected 6 registered kernels" >&2; cat "$root/native-name-collide.err" >&2; exit 1; }
[ "$(grep -c '^double dd_' "$c")" -eq 6 ] ||
    { echo "native-name-collide: expected 6 distinct dd* kernel definitions" >&2; exit 1; }
n="$root/native-nan-const-native/native.c"
grep -q 'registered 3 wrappers' "$root/native-nan-const.err" ||
    { echo "native-nan-const: expected 3 registered kernels" >&2; cat "$root/native-nan-const.err" >&2; exit 1; }
grep -q 'NXTA_BITS(0x7ff8000000000011ULL)' "$n" || { echo "no +payload NaN constant by bits" >&2; exit 1; }
grep -q 'NXTA_BITS(0xfff8000000000022ULL)' "$n" || { echo "no -payload NaN constant by bits" >&2; exit 1; }
grep -q 'NXTA_BITS(0x7ff8000000004433ULL)' "$n" || { echo "no  second-payload NaN constant by bits" >&2; exit 1; }
echo "PASS native name collisions and NaN constants"

#!/bin/sh
# AI-authored exact VM/native division checks, rebuilt in both boxing modes.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-divide-XXXXXXXX")
echo "division quarantine evidence: $root"
sh test/suite-native-main-divide-shape.sh
# These compiler switches must not enable division in ordinary loop executors.
for flags in default strict all; do
 case "$flags" in
 default) BENDER_NO_PROFILE=1 BENDER_NATIVE_S4B=1 ./build/bender test/native-divide-emit.ben "$root/$flags.c" ;;
 strict) BENDER_NO_PROFILE=1 BENDER_NATIVE_S4B=1 BENDER_NATIVE_STRICT_DIV=1 ./build/bender test/native-divide-emit.ben "$root/$flags.c" ;;
 all) BENDER_NO_PROFILE=1 BENDER_NATIVE_S4B=1 BENDER_NATIVE_STRICT_DIV=1 BENDER_NATIVE_MAIN_DIV=1 BENDER_NATIVE_MAIN_CFUN=1 BENDER_NATIVE_MAIN_REGION_V2=1 ./build/bender test/native-divide-emit.ben "$root/$flags.c" ;;
 esac
 if grep -q 'nxdiv_right_' "$root/$flags.c"; then echo "$root/$flags.c: unexpected match" >&2; exit 1; fi
 test "$(grep -c ': VM executes once' "$root/$flags.c")" -ge 5
 done
cp "$root/default.c" "$root/divide.c"
for mode in ordinary nonnanbox; do
 flags='-DBENDER_NATIVE_EXECUTORS'
 test "$mode" != nonnanbox || flags="$flags -DBENDER_NO_NANBOX"
 ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf $flags -c build/c/bender.c -o "$root/$mode.o" >"$root/$mode-build.log" 2>&1
 ${CC:-cc} -O2 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core $flags "-DDIVIDE_C=\"$root/divide.c\"" test/native-divide-bits.c "$root/$mode.o" -lm -lpthread -ldl -o "$root/$mode" >>"$root/$mode-build.log" 2>&1
 BENDER_NO_PROFILE=1 "$root/$mode" 0 > "$root/$mode.log"
 BENDER_NO_PROFILE=1 "$root/$mode" 1 >> "$root/$mode.log"
 cat "$root/$mode.log"
done

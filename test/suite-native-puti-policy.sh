#!/bin/sh
# AI-authored focused matrix. Reuses the existing emitter/bootstrap but builds
# every tested runtime object privately; no ordinary build products change.
set -eu
root=${1:-$(mktemp -d "${TMPDIR:-/tmp}/bender-puti-policy-XXXXXXXX")}
mkdir -p "$root"
root=$(cd "$root" && pwd)
cc=${CC:-cc}
fixture=test/fixtures/native-puti.ben
gen="$root/generated"
BENDER_NATIVE_EXECUTORS=1 ./build/bender tools/callgraph.ben "$fixture" --emit-native-lib "$gen" > "$root/emitter.log" 2>&1
awk '{ n=$2; gsub("-", "_", n); print "#define NXID_" n " " $1 }' "$gen/native-executors.txt" > "$gen/ids.h"
./build/bender_boot . BENDER_PATH /usr/local/lib/bender image-only > "$root/image.c"
printf 'include Makefile\nprint-policy-core:\n\t@echo $(BENDER_CORE_SOURCES)\n' > "$root/sources.mk"
core=$(make -s -f "$root/sources.mk" print-policy-core)
flags="-O1 -g -ffp-contract=off -DBENDER_NATIVE_EXECUTORS -Isrc/include -Isrc/conf ${POLICY_TEST_CFLAGS:-}"
# shellcheck disable=SC2086
"$cc" $flags -c "$root/image.c" -o "$root/image.o"
objects=
for source in $core; do
    [ "$source" = src/core/value.c ] && continue
    obj="$root/$(basename "$source" .c).o"
    # shellcheck disable=SC2086
    "$cc" $flags -c "$source" -o "$obj"
    objects="$objects $obj"
done
# AI-authored: linalg's precompiled executors are not in BENDER_CORE_SOURCES
# (the Makefile adds them beside it); linalg_rt.c references them.
# shellcheck disable=SC2086
"$cc" $flags -c src/core/linalg_native_gen.c -o "$root/linalg_native_gen.o"
objects="$objects $root/linalg_native_gen.o"
for policy in default 0 1; do
    policy_flag=
    [ "$policy" = default ] || policy_flag="-DBENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE=$policy"
    # shellcheck disable=SC2086
    "$cc" $flags $policy_flag -c src/core/value.c -o "$root/value-$policy.o"
    # shellcheck disable=SC2086
    "$cc" $flags $policy_flag -Isrc/core -Itest \
      "-DNATIVE_EXECUTOR_C=\"$gen/native.c\"" "-DNATIVE_IDS_H=\"$gen/ids.h\"" \
      test/native-puti.c "$root/value-$policy.o" "$root/image.o" $objects -lm -lpthread -ldl -o "$root/puti-$policy"
    "$root/puti-$policy" "$fixture" > "$root/puti-$policy.log" 2>&1
    echo "modular puti policy=$policy passed: $root/puti-$policy.log"
done

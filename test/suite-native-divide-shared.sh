#!/bin/sh
# AI-authored investigation: pinned old VM vs experimental VM and active executors.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique scratch root required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/divide-shared-XXXXXXXX")
echo "experimental division evidence: $root"
mkdir "$root/old"
repo=${BENDER_DIVIDE_ORACLE_REPO:-.}
rev=${BENDER_DIVIDE_ORACLE_REV:-b3f061929}
commit=$(git -C "$repo" rev-parse --verify "$rev^{commit}")
git -C "$repo" merge-base --is-ancestor "$commit" HEAD || { echo 'oracle must be an ancestor of HEAD' >&2; exit 1; }
if git -C "$repo" cat-file -e "$commit:src/core/native_divide.c" 2>/dev/null; then
 echo 'oracle contains shared division helper; refusing non-baseline' >&2; exit 1
fi
git -C "$repo" cat-file -e "$commit:src/core/vm.c" || { echo 'oracle VM source missing' >&2; exit 1; }
git -C "$repo" archive "$commit" > "$root/oracle.tar"
tar -xf "$root/oracle.tar" -C "$root/old"
printf 'oracle revision=%s vm_sha256=' "$commit"
shasum -a 256 "$root/old/src/core/vm.c" | awk '{print $1}' 
make -C "$root/old" -j4 build/bender >"$root/old-build.log" 2>&1
BENDER_NATIVE_DIVIDE=1 BENDER_NO_PROFILE=1 ./build/bender test/native-divide-shared-emit.ben "$root/native.c"
flags='-O2 -g0 -ffp-contract=off -DBENDER_NATIVE_EXECUTORS'
for mode in ordinary nonnanbox; do
 box=''; test "$mode" != nonnanbox || box='-DBENDER_NO_NANBOX'
 cc=${CC:-cc}
 $cc $flags $box -I"$root/old/src/include" -I"$root/old/src/conf" -c "$root/old/build/c/bender.c" -o "$root/$mode-old.o" >"$root/$mode-build.log" 2>&1
 $cc $flags $box -DBENDER_NATIVE_DIVIDE_SHARED=1 -Isrc/include -Isrc/conf -c build/c/bender.c -o "$root/$mode-new.o" >>"$root/$mode-build.log" 2>&1
 $cc $flags $box -I"$root/old/src/include" -I"$root/old/src/conf" -I"$root/old/src/core" test/native-divide-shared-bits.c "$root/$mode-old.o" -lm -lpthread -ldl -o "$root/$mode-old" >>"$root/$mode-build.log" 2>&1
 $cc $flags $box -DBENDER_NATIVE_DIVIDE_SHARED=1 -Isrc/include -Isrc/conf -Isrc/core test/native-divide-shared-bits.c "$root/$mode-new.o" -lm -lpthread -ldl -o "$root/$mode-new" >>"$root/$mode-build.log" 2>&1
 $cc $flags $box -DBENDER_NATIVE_DIVIDE_SHARED=1 -DSHARED_NATIVE -Isrc/include -Isrc/conf -Isrc/core "-DDIVIDE_C=\"$root/native.c\"" test/native-divide-shared-bits.c "$root/$mode-new.o" -lm -lpthread -ldl -o "$root/$mode-native" >>"$root/$mode-build.log" 2>&1
 for variant in old new native; do BENDER_NO_PROFILE=1 "$root/$mode-$variant" >"$root/$mode-$variant.bits"; done
 BENDER_NO_PROFILE=1 BENDER_NATIVE_DIVIDE=0 DIVIDE_TEST_KILL=1 "$root/$mode-native" >"$root/$mode-kill.bits"
 cmp "$root/$mode-old.bits" "$root/$mode-new.bits"
 cmp "$root/$mode-old.bits" "$root/$mode-native.bits"
 echo "$mode: $(wc -l < "$root/$mode-old.bits") old/new/native exact-bit rows match"
done
# Mutate the VM/helper and native together: comparing only those two would miss it.
cp build/c/bender.c "$root/mutant.c"
python3 - "$root/mutant.c" <<'PY'
import sys
p = sys.argv[1]
s = open(p).read()
needle = 'double quotient = lhs / rhs;'
assert s.count(needle) == 2
s = s.replace(needle, 'double quotient = rhs == -1.0 ? -lhs : lhs / rhs;')
open(p, 'w').write(s)
PY
$cc $flags -DBENDER_NATIVE_DIVIDE_SHARED=1 -Isrc/include -Isrc/conf -c "$root/mutant.c" -o "$root/mutant.o" >"$root/mutant-build.log" 2>&1
$cc $flags -DBENDER_NATIVE_DIVIDE_SHARED=1 -Isrc/include -Isrc/conf -Isrc/core test/native-divide-shared-bits.c "$root/mutant.o" -lm -lpthread -ldl -o "$root/mutant" >>"$root/mutant-build.log" 2>&1
BENDER_NO_PROFILE=1 "$root/mutant" >"$root/mutant.bits"
if cmp -s "$root/ordinary-old.bits" "$root/mutant.bits"; then echo 'negative control NOT DETECTED: unsupported/inadequate evidence' >&2; exit 1; fi
echo 'negative control: -1 negation mutant detected by old-VM oracle'

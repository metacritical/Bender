#!/bin/sh
# AI-authored matrix and positive-control mutant; no target is certified.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/strict-fp.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cc=${CC:-cc}
# Spoofing an opt-in or purported certificate never grants capability.
for box in default BENDER_NO_NANBOX; do
  for opt in default BENDER_NATIVE_STRICT_FP_OPT_IN BENDER_NATIVE_STRICT_FP_CERTIFIED; do
    for math in default fast notrap; do
      flags=""
      [ "$box" = default ] || flags="$flags -D$box"
      [ "$opt" = default ] || flags="$flags -D$opt"
      case "$math" in fast) flags="$flags -ffast-math";; notrap) flags="$flags -fno-trapping-math";; esac
      # Intentional word splitting of the fixed flags above.
      "$cc" -std=c99 -O2 $flags "$root/test/native-strict-fp.c" "$root/src/core/native_strict_fp.c" -lm -o "$tmp/test"
      "$tmp/test"
    done
  done
done
# The skeleton has no certification adapter at all: require the entire function
# body to be exactly an unconditional zero, so conditional positives fail too.
python3 - "$root/src/core/native_strict_fp.c" <<'PY'
import re, sys
s = open(sys.argv[1], encoding='utf-8').read()
s = re.sub(r'/\*.*?\*/|//[^\n]*', '', s, flags=re.S)
if not re.search(r'unsigned\s+bender_native_strict_fp_caps\s*\(\s*void\s*\)\s*\{\s*return\s+0\s*;\s*\}', s):
    raise SystemExit('strict FP function must remain an unconditional zero until separately reviewed')
PY
# Mutate the implementation, then prove the same assertion rejects BASIC.
sed 's/return 0;/return BENDER_NATIVE_STRICT_FP_BASIC;/' "$root/src/core/native_strict_fp.c" > "$tmp/mutant.c"
"$cc" -std=c99 -I"$root/src/core" "$root/test/native-strict-fp.c" "$tmp/mutant.c" -lm -o "$tmp/mutant"
if "$tmp/mutant" >/dev/null 2>&1; then
  echo 'FAIL: positive-capability mutant survived' >&2; exit 1
fi
echo 'strict FP zero-capability matrix and mutant passed'

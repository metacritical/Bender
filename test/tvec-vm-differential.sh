#!/bin/sh
# AI-authored standalone differential and deliberate fractional-store mutation.
# Run after make; binaries are private and do not replace build/bender.
set -eu
out=$(mktemp -d "${TMPDIR:-/tmp}/tvec-vm-diff.XXXXXXXX")
cc=${CC:-cc}
for mode in fast slow mutant; do
  flags=
  case "$mode" in slow) flags=-DBENDER_TEST_TVEC_SLOW;; mutant) flags=-DBENDER_TEST_TVEC_MUTANT;; esac
  "$cc" -O2 -std=c99 -Isrc/include -Isrc/conf $flags -c build/c/bender.c -o "$out/$mode.o"
  "$cc" -rdynamic -o "$out/$mode" "$out/$mode.o" build/shell.o -lm -lpthread -ldl
  "$out/$mode" test/tvec-vm-differential.ben > "$out/$mode.out"
done
cmp "$out/fast.out" "$out/slow.out"
if cmp -s "$out/fast.out" "$out/mutant.out"; then
  echo 'FAIL: fractional-store mutation escaped differential' >&2; exit 1
fi
echo "AI-authored differential passed; fractional-store mutant caught; artifacts $out"

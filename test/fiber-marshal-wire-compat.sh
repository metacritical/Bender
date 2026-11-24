#!/bin/sh
# AI-authored: compare baseline writer/reader with candidate.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
base=${1:?usage: test/fiber-marshal-wire-compat.sh BASELINE_SOURCE_DIR}
base=$(CDPATH= cd -- "$base" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/fiber-wire-compat.XXXXXX")
echo "Temporary output: $tmp"
cd "$root"
make -C "$base" -j4 > "$tmp/baseline-build.log" 2>&1
make -j4 > "$tmp/candidate-build.log" 2>&1
cc -I"$base/src/include" -I"$base/src/conf" -I"$base/src/core" test/c/fiber-marshal-wire-probe.c "$base/build/libbender.a" -lm -lpthread -ldl -o "$tmp/old"
cc -Isrc/include -Isrc/conf -Isrc/core test/c/fiber-marshal-wire-probe.c build/libbender.a -lm -lpthread -ldl -o "$tmp/new"
for name in fresh suspended multiframe child pending; do
  "$tmp/old" write "$name" "$tmp/old-$name"
  "$tmp/new" write "$name" "$tmp/new-$name"
  "$tmp/new" read "$name" "$tmp/old-$name"
  if [ "$name" != pending ]; then cmp "$tmp/old-$name" "$tmp/new-$name"; fi
done
"$tmp/new" read pending "$tmp/new-pending"
set +e
"$tmp/old" read pending "$tmp/new-pending" > "$tmp/reject" 2>&1
rc=$?
set -e
cat "$tmp/reject"
test "$rc" -eq 2
grep -q 'unknown byte eb' "$tmp/reject"
echo 'fiber wire compatibility checks passed'

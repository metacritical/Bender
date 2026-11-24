#!/bin/sh
# AI-authored cross-version executable interoperability gate. Needs git, make, cc.
set -eu
root=$(git rev-parse --show-toplevel)
cd "$root"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/fiber-wire-compat.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
mkdir "$tmp/baseline"
git archive 3e5388c | tar -x -C "$tmp/baseline"
# Both libraries are built from source; the baseline has no working-tree edits.
make -C "$tmp/baseline" -j4 build/libbender.a > "$tmp/baseline-build.log" 2>&1 || { cat "$tmp/baseline-build.log"; exit 1; }
make -C "$root" -j4 build/libbender.a > "$tmp/new-build.log" 2>&1 || { cat "$tmp/new-build.log"; exit 1; }
probe="$root/test/tools/fiber-wire-compat/probe.c"
for version in baseline new; do
    if [ "$version" = baseline ]; then dir="$tmp/baseline"; define=; else dir="$root"; define=-DNEW_READER; fi
    ${CC:-cc} -std=c99 -UNDEBUG $define -I"$dir/src/core" -I"$dir/src/include" -I"$dir/src/conf" \
      "$probe" "$dir/build/libbender.a" -lm -lpthread -o "$tmp/probe-$version"
done
for fixture in fresh suspended multiframe child; do
    "$tmp/probe-baseline" write "$fixture" "$tmp/old-$fixture"
    "$tmp/probe-new" write "$fixture" "$tmp/new-$fixture"
    cmp "$tmp/old-$fixture" "$tmp/new-$fixture"
    echo "byte-identical: $fixture"
    "$tmp/probe-new" read "$fixture" "$tmp/old-$fixture"
done
"$tmp/probe-baseline" write parked "$tmp/old-parked"
"$tmp/probe-new" read parked "$tmp/old-parked"
"$tmp/probe-new" write parked "$tmp/new-parked"
"$tmp/probe-baseline" read reject "$tmp/new-parked"
echo 'fiber wire interoperability passed'

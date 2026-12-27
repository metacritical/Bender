#!/bin/sh
# AI-authored: process-local addresses must not reorder incremental launchers.
set -eu
root=$(mktemp -d "$PWD/build/registry.XXXXXXXX")
trap 'rm -rf "$root"' EXIT
export BENDER_WPO_INCREMENTAL=1 BENDER_NO_PROFILE=1 XDG_CACHE_HOME="$root/cache"
for pass in first second third; do
    ./build/bender --aot test/fixtures/wpo-pgo-cycle.ben --native --no-auto-pgo \
        -c -o "$root/app" > "$root/log" 2>&1 || { cat "$root/log"; exit 1; }
    if [ "$pass" = first ]; then
        cp "$root/app.c" "$root/reference.c"
    else
        cmp "$root/reference.c" "$root/app.c"
    fi
done

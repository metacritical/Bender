#!/bin/sh
# AI-authored: AOT always regenerates native.c; its PGO cache contains profile
# evidence, not emitted code. Reuse the output and cache paths across switches.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique scratch root required}"
: "${XDG_CACHE_HOME:?unique cache root required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-array-artifact-XXXXXXXX")
out="$root/app"
for mode in 0 1 0; do
    BENDER_NATIVE_ARRAY_READ=$mode BENDER_NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1 \
        ./build/bender --aot test/fixtures/native-call-ladder.ben --native -o "$out" \
        >"$root/build-$mode.log" 2>&1
    test -s "$out-native/native.c"
    if [ "$mode" = 1 ]; then
        grep -q 'BenderArray \*nxa_' "$out-native/native.c"
        cp "$out-native/native.c" "$root/on.c"
    else
        if grep -q 'BenderArray \*nxa_' "$out-native/native.c"; then echo "$out-native/native.c: unexpected match" >&2; exit 1; fi
        if [ -f "$root/off.c" ]; then cmp "$root/off.c" "$out-native/native.c"; else cp "$out-native/native.c" "$root/off.c"; fi
    fi
    BENDER_NO_PROFILE=1 "$out" >"$root/run-$mode.log" 2>&1
done
python3 test/native-array-read-shape.py "$root/off.c" "$root/on.c"
echo "AI-authored AOT same-output off/on/off regeneration and parity passed: $root"

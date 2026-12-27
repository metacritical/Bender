#!/bin/sh
# AI-authored production driver smoke test. Requires a native POSIX host.
set -eu
root=$(mktemp -d "$PWD/build/aot-jobs.XXXXXXXX")
trap 'rm -rf "$root"' EXIT
export BENDER_NO_PROFILE=1 XDG_CACHE_HOME="$root/cache"
src=test/fixtures/wpo-pgo-cycle.ben
build() {
    BENDER_AOT_JOBS="$1" ./build/bender --aot "$src" --native --no-auto-pgo \
        -o "$root/app" > "$root/$1.log" 2>&1
}
./build/bender --no-jit "$src" 73 79 forward > "$root/expected"
build 1
if grep -q 'scheduling .* tasks' "$root/1.log"; then exit 1; fi
cp "$root/app-native/native.c" "$root/reference.c"
build 2 || { cat "$root/2.log"; exit 1; }
grep 'scheduling .* tasks, job limit 2' "$root/2.log"
cmp "$root/reference.c" "$root/app-native/native.c"
"$root/app" 73 79 forward > "$root/actual"
cmp "$root/expected" "$root/actual"
BENDER_NATIVE_FORCE_DEOPT=1 "$root/app" 73 79 forward > "$root/forced"
cmp "$root/expected" "$root/forced"
cp "$root/app" "$root/good"
if build 0; then exit 1; fi
grep 'BENDER_AOT_JOBS must be' "$root/0.log"
cmp "$root/good" "$root/app"
test -z "$(find "$root" -name 'app.jobs-*' -print)"

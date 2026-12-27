#!/bin/sh
# AI-authored Apple Clang regression: actual planner launches and cache reuse.
set -eu
root=$(mktemp -d "$PWD/build/incremental-parts.XXXXXXXX")
trap 'if [ "$?" = 0 ]; then rm -rf "$root"; else echo "$root" >&2; fi' EXIT
export BENDER_WPO_INCREMENTAL=1 BENDER_AOT_PARTITIONS=4 BENDER_AOT_JOBS=4
export BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 BENDER_AOT_TASK_TRACE=1
export XDG_CACHE_HOME="$root/cache"
python3 -B bench/wpo_scale.py --out "$root/src" --definitions 512 --density 8
build() {
    ./build/bender --aot "$root/src/main.ben" --native --no-auto-pgo -o "$root/app" \
        >"$root/$1.out" 2>"$root/$1.log" || { cat "$root/$1.log"; exit 1; }
    grep -E 'wpo-cache |wpo-incremental-summary' "$root/$1.log"
    ./build/bender --no-jit "$root/src/main.ben" >"$root/$1.vm"
    "$root/app" >"$root/$1.native"
    BENDER_NATIVE_FORCE_DEOPT=1 "$root/app" >"$root/$1.forced"
    cmp "$root/$1.vm" "$root/$1.native"
    cmp "$root/$1.vm" "$root/$1.forced"
}
build cold
test "$(grep -c '^aot-task-start ' "$root/cold.log")" = 6
cp -R "$root/app-native" "$root/reference"
export BENDER_AOT_JOBS=1
build warm
diff -qr "$root/reference" "$root/app-native"
grep -q 'avoided-insns=[1-9]' "$root/warm.log"
test "$(grep -c '^wpo-cache object hit ' "$root/warm.log")" = 5
grep -q '^wpo-cache link hit' "$root/warm.log"
if grep -q '^aot-task-start ' "$root/warm.log"; then exit 1; fi
module="$root/src/kernels-0000.ben"
sed 's/(var acc 1)/(var acc 7)/' "$module" >"$root/edit"
mv "$root/edit" "$module"
export BENDER_AOT_JOBS=2
build edit
if cmp -s "$root/edit.vm" "$root/cold.vm"; then exit 1; fi
grep -q '^wpo-cache object hit native-' "$root/edit.log"
grep -q '^aot-task-start link' "$root/edit.log"
echo "Partitioned incremental compilation: cold, warm and edited parity passed"

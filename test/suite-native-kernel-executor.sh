#!/bin/sh
# AI-authored regression gate: Tier-A kernels and frame executors coexist in
# one native image. mkimage rewrites each kernel defn (wrapper rebind,
# dispatch %boxed registration, protected pure-leaf bridge); those rewrites
# once added top-level bindings (a prelude rebind, a second protected def)
# that shifted the image thunk's slots, so every executor's upvalue words
# stopped matching its descriptor and bender_native_register refused all of
# them at startup (the program then ran interpreted apart from the kernels).
# Builds test/native-kernel-executor-slots.ben twice -- default (a dispatch
# and a plain kernel) and --pgo (adds the protected pure leaf) -- and
# requires: the kernels in the image, no refused registration, the executor entered (executor-stats
# telemetry), and stdout identical to the interpreter's.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/kernel-executor-XXXXXXXX")
echo "kernel/executor coexistence evidence: $root"
src=test/native-kernel-executor-slots.ben
BENDER_NO_PROFILE=1 ./build/bender "$src" >"$root/vm.out"
fail() { echo "suite-native-kernel-executor: $*" >&2; exit 1; }
for mode in plain pgo; do
 dir="$root/$mode"
 mkdir -p "$dir/cache"
 case "$mode" in
 plain) env BENDER_NO_PROFILE=1 XDG_CACHE_HOME="$dir/cache" ./build/bender --aot "$src" --native --no-auto-pgo --native-telemetry -o "$dir/app" >"$dir/build.log" 2>&1 ;;
 pgo) env -u BENDER_NO_PROFILE XDG_CACHE_HOME="$dir/cache" ./build/bender --aot "$src" --native --native-telemetry --pgo '' -o "$dir/app" >"$dir/build.log" 2>&1 ;;
 esac || fail "$mode: build failed (see $dir/build.log)"
 names="$dir/app-native/native-names.txt"
 grep -qx 'sq' "$names" || fail "$mode: sq is not a Tier-A kernel ($names)"
 grep -qx 'fl' "$names" || fail "$mode: fl is not a Tier-A kernel ($names)"
 if test "$mode" = plain; then
  grep -qx 'lexical-shift' "$names" || fail "plain: missing nested kernel"
  # Cover both in-place rewrites: dispatch (boxed fallback) and plain rebind.
  dispatch="$dir/app-native/native-dispatch.txt"
  grep -qx 'sq' "$dispatch" || fail "plain: sq is not a dispatch kernel ($dispatch)"
  if grep -qx 'fl' "$dispatch"; then fail "plain: fl is not a plain kernel ($dispatch)"; fi
 fi
 if test "$mode" = pgo; then
  grep -q '^!protected-v1 [0-9]* half$' "$names" || fail "pgo: half is not a protected pure leaf ($names)"
 fi
 "$dir/app" >"$dir/app.out" 2>"$dir/app.err" || fail "$mode: image exited nonzero"
 grep -q '^native_init: registered [0-9]* wrappers$' "$dir/app.err" || fail "$mode: no kernel wrappers registered"
 if grep -q 'registration refused' "$dir/app.err"; then
  cat "$dir/app.err" >&2
  fail "$mode: executor registration refused"
 fi
 drive=$(awk '$2 == "drive" { print $1 }' "$dir/app-native/native-executors.txt")
 test -n "$drive" || fail "$mode: drive has no frame executor"
 awk -v id="$drive" '$1 == "executor-entered" && $2 == id && $3 > 0 { ok = 1 } END { exit !ok }' "$dir/app.err" \
  || fail "$mode: drive's executor (id $drive) was never entered"
 cmp "$root/vm.out" "$dir/app.out" || fail "$mode: native stdout differs from the interpreter"
 echo "$mode: kernel + executors coexist (drive id $drive entered), output matches VM"
done
echo "native kernel/executor coexistence passed: $root"

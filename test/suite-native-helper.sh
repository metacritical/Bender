#!/bin/sh
# AI-authored gate for Phase 3b (statically resolved helper calls from native
# executors, tools/native-helper.ben; exact native division/mod/rem and
# barriered arithmetic, tools/native-exact-divide.ben):
#  1. the fixture's helper sites are planned and every descriptor registers;
#  2. the --native image prints exactly the interpreter's output (IEEE bits of
#     every division/mod/rem edge case, int32 range errors raised inside
#     helpers, non-number arguments, rebinding and redefinition, and an ev
#     quantum interleaving that depends on every poll);
#  3. helper calls do not reach the VM;
#  4. the same output with every inline guard failing
#     (BENDER_NATIVE_FORCE_DEOPT=1) and with inlining switched off at run time
#     (BENDER_NATIVE_S1A=0): the fallback paths are exact too.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-helper-XXXXXXXX")
echo "native helper evidence: $root"
cp test/native-helper-calls.ben "$root/h.ben"
BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot "$root/h.ben" --native \
    --no-auto-pgo --no-jit -o "$root/h" >"$root/build.log" 2>&1
for callee in mix wrap iter fl tail-helper pick hneg hdiv hmod hrem hdivf scaled f5; do
    grep -q "^native-helper [0-9]* [0-9]* $callee callee=" "$root/build.log" ||
        { echo "no helper site planned for $callee" >&2; exit 1; }
done
# Nesting depth: f5 (4 bodies deep) is planned; f1 would nest 8 and is not.
if grep -q "^native-helper [0-9]* [0-9]* f1 callee=" "$root/build.log"; then
    echo "f1 planned beyond the nesting limit" >&2; exit 1
fi
BENDER_NO_PROFILE=1 ./build/bender test/native-helper-calls.ben >"$root/interp.out"
grep -q '^nan fff8000000000022 7ff8000000000022 ' "$root/interp.out" ||
    { echo "fixture lacks a negative NaN" >&2; exit 1; }
BENDER_NO_PROFILE=1 BENDER_JIT=off "$root/h" >"$root/native.out" 2>"$root/native.err"
if grep -q 'registration refused' "$root/native.err"; then
    echo "a helper or executor descriptor did not register:" >&2
    cat "$root/native.err" >&2; exit 1
fi
cmp "$root/native.out" "$root/interp.out"
calls=$(sed -n 's/^helper-vm-calls //p' "$root/native.err")
test -n "$calls" || { echo "no helper call count" >&2; exit 1; }
test "$calls" -le 4 || { echo "helper calls reached the VM: $calls" >&2; exit 1; }
BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_FORCE_DEOPT=1 "$root/h" >"$root/deopt.out" 2>"$root/deopt.err"
cmp "$root/deopt.out" "$root/interp.out"
dcalls=$(sed -n 's/^helper-vm-calls //p' "$root/deopt.err")
test "$dcalls" -gt 1000 || { echo "forced deopt did not reach the VM: $dcalls" >&2; exit 1; }
BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_S1A=0 "$root/h" >"$root/off.out" 2>/dev/null
cmp "$root/off.out" "$root/interp.out"
echo "PASS native helper calls, exact division and arithmetic, fallback parity"

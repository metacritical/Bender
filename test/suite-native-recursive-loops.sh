#!/bin/sh
# AI-authored gate for extended recursive executors (Phase 3d,
# tools/native-recursive.ben and tools/native-recursive-emit.ben): recursive
# functions with loops, array element reads and in-range numeric writes,
# immediate shifts and exact-int32 index slots.
#  1. qsort!, grow! and deep! get generated recursive executors (and the
#     frame executor leaves them to it);
#  2. the --native image prints exactly the interpreter's output: sorted
#     results bit for bit, signed zeros and NaN ordering, non-number
#     elements, out-of-range and non-integer indices, a tuple argument,
#     growth through out-of-range puts, the VM's stack overflow and an ev
#     quantum interleaving that depends on every poll;
#  3. a 4000-element sort does not reach the interpreter;
#  4. the same output with every native entry refused
#     (BENDER_NATIVE_FORCE_DEOPT=1).
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-recursive-loops-XXXXXXXX")
echo "native recursive loops evidence: $root"
cp test/native-recursive-loops.ben "$root/r.ben"
# BENDER_NATIVE_RECURSIVE=1 also prints each recursive-skip reason.
BENDER_NO_PROFILE=1 BENDER_NATIVE_RECURSIVE=1 ./build/bender --aot "$root/r.ben" --native \
    --no-auto-pgo --no-jit -o "$root/r" >"$root/build.log" 2>&1
case "$(uname -m)" in
    arm64|aarch64)
        for fn in 'qsort!' 'grow!' 'deep!' sum-split hi-arr last-arr two-arr; do
            grep -q "^recursive-native [0-9]* $fn\$" "$root/build.log" ||
                { echo "no recursive executor for $fn" >&2; exit 1; }
            if grep -q "^native-executor [0-9]* $fn\$" "$root/build.log"; then
                echo "$fn also got a frame executor" >&2; exit 1
            fi
        done
        # Over the runtime's 64-word limit: the analysis refuses it (no claim,
        # no descriptor the runtime would refuse).
        grep -q '^recursive-skip [0-9]* long-qsort! more than 64 instructions$' "$root/build.log" ||
            { echo "long-qsort! not refused for its length" >&2; exit 1; }
        if grep -q '^recursive-native [0-9]* long-qsort!$' "$root/build.log"; then
            echo "long-qsort! got a recursive descriptor over the runtime limit" >&2; exit 1
        fi ;;
esac
# Static guard on the generated recursive executors' context indexing.
${CC:-cc} -std=c99 -O2 -Warray-bounds -Werror=array-bounds -fsyntax-only \
    -DBENDER_AOT_NATIVE_INIT -Ibuild -Isrc/include "$root/r-native/native.c"
BENDER_NO_PROFILE=1 ./build/bender test/native-recursive-loops.ben >"$root/interp.out"
grep -q '^random true ' "$root/interp.out" || { echo "fixture sort failed" >&2; exit 1; }
grep -q '^deep-overflow error stack overflow' "$root/interp.out" ||
    { echo "fixture lacks the stack overflow" >&2; exit 1; }
BENDER_NO_PROFILE=1 BENDER_JIT=off "$root/r" >"$root/native.out" 2>"$root/native.err"
if grep -q 'registration refused' "$root/native.err"; then
    echo "a descriptor did not register:" >&2
    cat "$root/native.err" >&2; exit 1
fi
cmp "$root/native.out" "$root/interp.out"
case "$(uname -m)" in
    arm64|aarch64)
        calls=$(sed -n 's/^recursive-vm-calls //p' "$root/native.err")
        test -n "$calls" || { echo "no VM call count" >&2; exit 1; }
        test "$calls" -le 2 || { echo "the sort reached the VM: $calls calls" >&2; exit 1; } ;;
esac
BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_FORCE_DEOPT=1 "$root/r" >"$root/deopt.out" 2>"$root/deopt.err"
cmp "$root/deopt.out" "$root/interp.out"
echo "PASS native recursive executors with loops, arrays and shifts"

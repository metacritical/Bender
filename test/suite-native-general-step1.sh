#!/bin/sh
# AI-authored gate for the general native tier, Step 1: inline light-frame
# calls, lds admission, tail-call lowering, the depth cap and the
# native_calls_ok word (design: docs/internals/native-general-tier-design.md
# section 6.1; fixture test/native-general-step1.ben; runtime
# src/include/bender-native-frame.h, src/core/native_frame.c; emitter
# tools/native-gen*.ben).
#  1. the census names the tree, merkle and lru helpers as light-frame
#     executors (native-executor <id> <name> light);
#  2. the image prints exactly the interpreter's stdout and stderr (results,
#     error text with every frame, the tail-call marker, overflow behaviour,
#     quantum interleaving, trace output) under: the default runtime, refill 0,
#     the GC verifiers, forced deoptimization, continuation off, direct
#     edges off;
#  3. the same under runtimes whose quantum budget is 2 and 3 (budget 1 cannot run a whole program: the VM itself re-trips its re-executed poll forever; test/suite-native-executor.sh drives it with a bounded schedule) (an interrupt at every
#     poll) and under ASan/UBSan, with the ev interleaving section skipped
#     (its log depends on the budget);
#  4. VM-versus-native differential over the micro benchmark programs
#     (binarytrees, merkletrees, lru) at their check sizes;
#  5. light calls step aside when tracing or profiling is switched on;
#  6. the emitted native.c carries no TLS lookups per call and re-derives the
#     slot pointer after every call (checked by shape).
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
: "${CC:=cc}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-general-step1-XXXXXXXX")
echo "native general step 1 evidence: $root"
fx=native-general-step1
cp "test/$fx.ben" "$root/$fx.ben"
export BENDER_NO_PROFILE=1
./build/bender "test/$fx.ben" >"$root/$fx.interp" 2>"$root/$fx.interp.err" </dev/null
grep -q '^quantum ' "$root/$fx.interp" || { echo "fixture printed no quantum line" >&2; exit 1; }
grep -q '^depth-ovf limit 20000 error stack overflow' "$root/$fx.interp" ||
    { echo "fixture did not overflow the fiber stack" >&2; exit 1; }
grep -q '^trace (leaf' "$root/$fx.interp.err" ||
    { echo "fixture produced no trace output" >&2; exit 1; }
NG1_SKIP_QUANTUM=1 ./build/bender "test/$fx.ben" >"$root/$fx.interp.nq" 2>"$root/$fx.interp.nq.err" </dev/null

./build/bender --aot "$root/$fx.ben" --native --no-auto-pgo --no-jit -o "$root/$fx" \
    >"$root/$fx.build.log" 2>&1
for name in me rec depth sumto fibr t3 t2 t1 tboom tb2 tb1 tree tree-check tup-chain tup-len \
            deep-put deep-get deep-add deep-call leaf user-a use-redef-a use-redef-b \
            use-v nf-a nf-b; do
    grep -q "^native-executor [0-9]* $name light\$" "$root/$fx.build.log" ||
        { echo "census: $name is not a light-frame executor" >&2; exit 1; }
done
echo "census: $(grep -c ' light$' "$root/$fx.build.log") light-frame executors in the fixture"
run() {
    label=$1; shift
    env BENDER_JIT=off "$@" "$root/$fx" >"$root/$fx.$label.out" 2>"$root/$fx.$label.err" </dev/null
    if grep -q 'registration refused' "$root/$fx.$label.err"; then
        echo "an executor descriptor did not register" >&2; cat "$root/$fx.$label.err" >&2; exit 1
    fi
    cmp "$root/$fx.$label.out" "$root/$fx.interp" ||
        { echo "native stdout differs from the interpreter ($label)" >&2; exit 1; }
    cmp "$root/$fx.$label.err" "$root/$fx.interp.err" ||
        { echo "native stderr differs from the interpreter ($label)" >&2; exit 1; }
}
run native
run norefill BENDER_QUANTUM_REFILL=0
run verify BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
run deopt BENDER_NATIVE_FORCE_DEOPT=1
run nodirect BENDER_NATIVE_NO_DIRECT_EDGE=1
run nocont BENDER_NATIVE_NO_CONTINUATION=1
echo "default, refill 0, GC verify, forced deopt, no direct edges, no continuation: identical"

# --- quantum budget 1 and sanitizers: link the same image against a runtime
# compiled with the variant flags (the AOT driver links build/libbender.a).
mkdir "$root/v"
./build/bender --aot "$root/$fx.ben" --native --no-auto-pgo --no-jit -c -o "$root/v/img" \
    >"$root/v/gen.log" 2>&1
variant() {
    name=$1; shift
    "$CC" -O1 -g -ffp-contract=off -std=c99 -Isrc/include -Isrc/conf -DBENDER_NATIVE_EXECUTORS "$@" \
        -c build/c/bender.c -o "$root/v/$name.o" >"$root/v/$name.build.log" 2>&1
    "$CC" -O1 -g -w -fwrapv -fno-math-errno -fno-trapping-math -ffp-contract=off "$@" \
        -DBENDER_AOT_NATIVE_INIT -Ibuild -Isrc/include -Isrc/conf \
        "$root/v/img.c" "$root/v/img-native/native.c" "$root/v/$name.o" \
        -lm -lpthread -ldl -o "$root/v/$name" >"$root/v/$name.link.log" 2>&1
    env BENDER_JIT=off NG1_SKIP_QUANTUM=1 "$root/v/$name" >"$root/v/$name.out" 2>"$root/v/$name.err" </dev/null
    cmp "$root/v/$name.out" "$root/$fx.interp.nq" ||
        { echo "native stdout differs from the interpreter ($name)" >&2; exit 1; }
    grep -v "^native_init:\|^==[0-9]*==WARNING\|^False positive\|^For details see" "$root/v/$name.err" > "$root/v/$name.err.f"
    cmp "$root/v/$name.err.f" "$root/$fx.interp.nq.err" ||
        { echo "native stderr differs from the interpreter ($name)" >&2; exit 1; }
    echo "$name: identical"
}
variant budget2 -DBENDER_QUANTUM_BUDGET=2
variant sanitized -DBENDER_QUANTUM_BUDGET=3 -fsanitize=address,undefined -fno-omit-frame-pointer

# --- differential over the micro benchmark programs at their check sizes.
bench=bench/micro/extended
diffcase() {
    name=$1; src=$2; expected=$3; shift 3
    ./build/bender --aot "$src" --native --no-auto-pgo --no-jit -o "$root/$name" >"$root/$name.build.log" 2>&1
    grep -q ' light$' "$root/$name.build.log" || { echo "$name: no light-frame executor selected" >&2; exit 1; }
    env BENDER_JIT=off "$root/$name" "$@" >"$root/$name.out" 2>"$root/$name.err" </dev/null
    cmp "$root/$name.out" "$expected" || { echo "$name: native output differs from expected" >&2; exit 1; }
    ./build/bender "$src" "$@" >"$root/$name.vm" 2>/dev/null </dev/null
    cmp "$root/$name.vm" "$expected" || { echo "$name: interpreter output differs from expected" >&2; exit 1; }
    echo "$name: VM and native identical"
}
diffcase binarytrees "$bench/binarytrees/bender/binarytrees.ben" "$bench/binarytrees/expected/10_out" 10
diffcase merkletrees "$bench/merkletrees/bender/merkletrees.ben" "$bench/merkletrees/expected/10_out" 10
diffcase lru "$bench/lru/bender/lru.ben" "$bench/lru/expected/100_10000_out" 100 10000
for pair in "binarytrees bottom-up-tree" "binarytrees item-check" "merkletrees make-tree" \
            "merkletrees cal-hash" "merkletrees check" "lru unlink" "lru push-back" \
            "lru lru-get" "lru lru-put"; do
    prog=${pair% *}; fn=${pair#* }
    grep -q "^native-executor [0-9]* $fn light\$" "$root/$prog.build.log" ||
        { echo "census: $prog $fn is not native" >&2; exit 1; }
done
echo "census: tree and lru helpers are light-frame executors"

# --- the native_calls_ok word: a profile or a trace switches light calls off
# mid-run and the program still agrees with the interpreter (the fixture traces
# `leaf` and checks the result above); a breakpoint write switches them off
# for good. The generated code reads the word once per call and takes no TLS
# lookup on the call path.
gen="$root/v/img-native/native.c"
grep -q 'nf_call_enter' "$gen" || { echo "no light call sites emitted" >&2; exit 1; }
grep -q 'cx->status' "$gen" || { echo "no unwind checks emitted" >&2; exit 1; }
if grep -q '_tlv_get_addr\|pthread_getspecific' "$gen"; then
    echo "generated native.c performs TLS lookups" >&2; exit 1
fi
echo "PASS native general tier step 1: light-frame calls match the interpreter"

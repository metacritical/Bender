#!/bin/sh
# AI-authored Phase 6B gate. Run from the checkout root with an AArch64 native
# executor build and Clang or GCC: make -j4 all && sh test/wpo-recursive.sh
# Optional full TAKR port check: WPO_RECURSIVE_TAKR_SOURCE=/path/to/takr.sc
# runs the repository's translator and requires Python 3.
set -eu

root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-recursive.XXXXXXXX")
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO recursive artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

unset BENDER_WPO_RECURSIVE BENDER_WPO_MUTUAL BENDER_WPO_RAW_MUTUAL BENDER_NATIVE_FORCE_DEOPT BENDER_NATIVE_NO_CONTINUATION BENDER_CODEGEN_LEGACY
export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_QUANTUM_REFILL=0
export BENDER_NATIVE_RECURSIVE=0 BENDER_NATIVE_PRIVATE_CALLS=0 BENDER_WPO_UNBOXED=0
export WPO_RECURSIVE_POLL_TEST=1
fixture=test/suite-wpo-recursive.ben
awk '/^# END AOT FIXTURE/{exit} {print}' "$fixture" >"$root/recursive.ben"
if [ -n "${WPO_RECURSIVE_TAKR_SOURCE:-}" ]; then
    export WPO_RECURSIVE_TAKR_PORT="$root/real-takr.ben"
    python3 -B - <<'PY'
import os
from pathlib import Path
from bench.stalin.takr import bender_source, call_graph

source = Path(os.environ["WPO_RECURSIVE_TAKR_SOURCE"]).read_text(encoding="utf-8")
lines = list(bender_source(call_graph(source)))
Path(os.environ["WPO_RECURSIVE_TAKR_PORT"]).write_text(
    "\n".join(lines[:-1]) + "\n(assert (= 7 (tak0 18 12 6)))\n", encoding="utf-8"
)
PY
fi
WPO_RECURSIVE_EMIT="$root/explicit.c" WPO_RECURSIVE_MUTUAL_EMIT="$root/native-mutual-explicit.c" \
    ./build/bender --no-jit "$fixture"

cc=${CC:-cc}
"$cc" -Ibuild -E -P -x c - >"$root/host" <<'EOF'
#include <bender.h>
#include <float.h>
#if defined(BENDER_NATIVE_EXECUTORS) && defined(__aarch64__) && (defined(__clang__) || defined(__GNUC__)) \
    && !defined(__NVCOMPILER) && !defined(__INTEL_COMPILER) && !defined(__INTEL_LLVM_COMPILER) \
    && FLT_EVAL_METHOD == 0 && FLT_RADIX == 2 && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024
wpo_recursive_supported
#endif
#if defined(__clang__)
wpo_recursive_clang
#endif
EOF
if ! grep -qx wpo_recursive_supported "$root/host"; then
    echo 'SKIP native recursive execution: requires an AArch64 native executor build and Clang or GCC'
    exit 0
fi
if grep -qx wpo_recursive_clang "$root/host"; then
    other_compiler=-U__clang__
else
    other_compiler=-D__clang__=1
fi
for family in default "$other_compiler"; do
    if [ "$family" = default ]; then
        "$cc" -Ibuild -Isrc/include -Isrc/conf -E -P "$root/explicit.c" >"$root/$family.i"
    else
        "$cc" "$family" -Ibuild -Isrc/include -Isrc/conf -E -P "$root/explicit.c" >"$root/$family.i"
    fi
    grep -oE 'nx_[1-4]_recursive_level' "$root/$family.i" | sort -u >"$root/$family.ids"
    [ "$(wc -l <"$root/$family.ids" | tr -d ' ')" -eq 4 ]
done

# Call the actual generated code at controlled poll, GC, and stack frontiers.
# The normal AOT driver differential below also tests attachment and VM return.
cat >"$root/seams.c" <<'EOF'
#include "fiber.h"
#include "state.h"
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#define BENDER_NATIVE_TELEMETRY 1
#define BENDER_NATIVE_RETIRE_CENSUS 1
#include "explicit.c"
#include <bender-native-frame.h>

static BenderFunction *load(BenderTable *env, const char *expr) {
    Bender fn;
    assert(!bender_dostring(env, expr, "recursive-seams", &fn));
    assert(bender_checktype(fn, BENDER_FUNCTION));
    bender_gcroot(fn);
    return bender_unwrap_function(fn);
}

static BenderFiber *new_fiber(BenderFunction *fn, Bender *args) {
    BenderFiber *f = bender_fiber(fn, 1024, fn->def->arity, args);
    bender_gcroot(bender_wrap_fiber(f));
    bender_collect();
    return f;
}

static void check_poll(BenderFunction *fn, const BenderNativeCode *code,
                       Bender *args, const double *pending, int argc, double result) {
    BenderFiber *f = new_fiber(fn, args);
    BenderFuncDef *d = fn->def;
    assert(bender_native_matches(d, code));
    int32_t root = f->frame;
    uint32_t *pc = d->bytecode;
    BenderFiber *saved = bender_vm.fiber;
    bender_vm.fiber = f;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = 2;
    assert(code->execute(f, d, &pc) == BENDER_NATIVE_INTERRUPT);
    assert(bender_vm.quantum_remaining == 0);
    assert(pc == d->bytecode + 5);
    assert(f->frame > root && NRG_FRAME(f->data + root)->pc == pc);
    assert(bender_fiber_frame(f)->prevframe == root && bender_fiber_frame(f)->pc == pc);
    assert(bender_fiber_frame(f)->func == fn && !bender_fiber_frame(f)->env);
    assert(bender_unwrap_number(f->data[f->frame]) == bender_unwrap_number(args[0]) - 1);
    assert(f->stacktop - f->stackstart == argc);
    for (int i = 0; i < argc; ++i)
        assert(bender_unwrap_number(f->data[f->stackstart + i]) == pending[i]);
    bender_vm.fiber = saved;
    bender_vm.quantum = 0;
    f->flags |= BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP;
    Bender out;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_unwrap_number(out) == result);
    bender_gcunroot(bender_wrap_fiber(f));
}

static void check_bounds(BenderFunction *tak, Bender *args) {
    BenderFiber *f = new_fiber(tak, args);
    BenderFuncDef *d = tak->def;
    BenderFiber *saved = bender_vm.fiber;
    bender_vm.fiber = f;
    uint32_t *pc = d->bytecode;
    uint64_t entries = nx_2_entries, pushes = nx_2_retired[4];
    uint64_t old_pressure = bender_vm.next_collection;
    bender_vm.next_collection = INT64_MAX;
    assert(bender_native_gc_due());
    assert(nx_2(f,d,&pc) == BENDER_NATIVE_VM && pc == d->bytecode);
    assert(nx_2_entries == entries);
    bender_vm.next_collection = old_pressure;
    assert(!fesetround(FE_UPWARD));
    assert(nx_2(f,d,&pc) == BENDER_NATIVE_VM && pc == d->bytecode);
    assert(!fesetround(FE_TONEAREST));
    assert(nx_2_entries == entries);
    f->maxstack = f->stacktop + 2;
    assert(nx_2(f,d,&pc) == BENDER_NATIVE_VM && pc == d->bytecode + 4);
    assert(f->stacktop == f->stackstart && nx_2_retired[4] == pushes);
    assert(nx_2_entries == entries + 1);
    bender_vm.fiber = saved;
    bender_gcunroot(bender_wrap_fiber(f));
}

static void check_numeric_commit(BenderFunction *fn) {
    Bender args[] = {bender_wrap_number(0), bender_wrap_number(1e308)};
    BenderFiber *f = new_fiber(fn, args);
    BenderFuncDef *d = fn->def;
    assert(bender_native_matches(d, &nx_3_code));
    uint32_t *pc = d->bytecode;
    assert(nx_3(f,d,&pc) == BENDER_NATIVE_VM && pc == d->bytecode + 4);
    assert(nx_3_retired[3] == 1 && nx_3_retired[4] == 0);
    unsigned dest = (d->bytecode[3] >> 8) & 255u;
    assert(bender_unwrap_number(f->data[f->frame + dest]) == INFINITY);
    bender_gcunroot(bender_wrap_fiber(f));
}

static void check_depth_cap(BenderFunction *fn) {
    Bender arg = bender_wrap_number(NRG_DEPTH_MAX + 10);
    BenderFiber *f = bender_fiber(fn, 4096, 1, &arg);
    bender_gcroot(bender_wrap_fiber(f));
    bender_collect();
    BenderFuncDef *d = fn->def;
    assert(bender_native_matches(d, &nx_4_code));
    uint32_t *pc = d->bytecode;
    int32_t root = f->frame;
    int32_t stride = d->slotcount + BENDER_FRAME_SIZE;
    assert(nx_4(f,d,&pc) == BENDER_NATIVE_VM && pc == d->bytecode + 5);
    assert(f->frame == root + stride * NRG_DEPTH_MAX);
    assert(nx_4_retired[5] == NRG_DEPTH_MAX && f->stacktop == f->stackstart);
    f->flags |= BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP;
    Bender out;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_unwrap_number(out) == NRG_DEPTH_MAX + 10);
    bender_gcunroot(bender_wrap_fiber(f));
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    bender_def(env, "fixture-path", bender_cstringv(argv[1]), NULL);
    BenderFunction *fib = load(env, "(def unit (dofile fixture-path)) (get-in unit ['wpo-rec-fib :value])");
    BenderFunction *tak = load(env, "(get-in unit ['wpo-rec-tak :value])");
    Bender fib_args[] = {bender_wrap_number(5)};
    {
        BenderFiber *f = new_fiber(fib, fib_args);
        const uint32_t enabled = 1;
        NfCtx cx = {.f = f, .okp = &enabled};
        int32_t original = f->frame;
        f->maxstack = f->stacktop;
        assert(f->stackstart == f->stacktop && !nf_call_refused(&cx));
        assert(nf_call_enter1(&cx, fib, fib->def->slotcount, fib->def->bytecode,
                              fib_args[0]) == 1);
        assert(f->frame == original && f->stacktop == f->maxstack && !cx.depth);
    }
    Bender tak_args[] = {bender_wrap_number(8), bender_wrap_number(4), bender_wrap_number(2)};
    const double pending[] = {6, 4, 2};
    check_poll(fib, &nx_1_code, fib_args, NULL, 0, 5);
    check_poll(tak, &nx_2_code, tak_args, pending, 3, 3);
    assert(nx_1_retired[5] == 1 && nx_2_retired[5] == 1 && nx_2_retired[4] == 2);
    check_bounds(tak, tak_args);
    check_numeric_commit(load(env, "(get-in unit ['wpo-rec-overflow :value])"));
    check_depth_cap(load(env, "(get-in unit ['wpo-rec-deep :value])"));
    bender_deinit();
    puts("WPO recursive poll recovery, numeric commit, GC/FP refusal and stack bounds passed");
    return 0;
}
EOF
"$cc" -std=c99 -O2 -ffp-contract=off -fno-fast-math \
    -Ibuild -Isrc/include -Isrc/conf -iquote src/core "$root/seams.c" \
    build/libbender.a -lm -ldl -lpthread -o "$root/seams"
WPO_RECURSIVE_POLL_TEST= "$root/seams" "$root/recursive.ben"
"$cc" -std=c99 -O2 -ffp-contract=off -fno-fast-math \
    -Ibuild -Isrc/include -Isrc/conf -I"$root" -iquote src/core test/native-raw-mutual-seams.c \
    build/libbender.a -lm -ldl -lpthread -o "$root/mutual-seams"
"$root/mutual-seams"
if [ "${1:-}" = --seams-only ]; then exit 0; fi

compile() {
    mode=$1 source=$2
    shift 2
    BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot "$source" \
        --native --native-telemetry --no-auto-pgo --no-jit -o "$root/$mode" "$@" \
        >"$root/$mode.log" 2>&1 || { cat "$root/$mode.log" >&2; exit 1; }
}

compile default "$root/recursive.ben" -c
# Both tiers prove the twins. Preserve one resumable chain for multiple
# call sites. Disabling that tier must still allow shared WPO emission.
sed -n '2,3p' "$fixture" > "$root/twins.ben"
sed -n '2,3s/wpo-rec-fib/wpo-rec-twin/gp' "$fixture" >> "$root/twins.ben"
echo '(assert (= 55 (wpo-rec-fib 10) (wpo-rec-twin 10)))' >> "$root/twins.ben"
(BENDER_NATIVE_RECURSIVE=1 BENDER_WPO_RECURSIVE=1 BENDER_NATIVE_EXPLAIN_RECURSION=1 compile preferred "$root/twins.ben")
test "$(grep -Ec '^recursive-native [0-9]+ wpo-rec-(fib|twin)$' "$root/preferred.log")" = 1
test "$(grep -c 'wpo-recursion .* prefer-resumable ' "$root/preferred.log")" = 2
if grep -q 'WPO recursive numeric self-call' "$root/preferred-native/native.c"; then
    echo 'multi-site chain replaced by entry-only WPO executor' >&2
    exit 1
fi
"$root/preferred"
# Candidate 65 must reuse the preferred descriptor across the cutoff.
awk 'NR==2 || NR==3 {line[NR]=$0}
     END {for(i=1;i<=65;i++) for(j=2;j<=3;j++) {
         s=line[j]; gsub(/wpo-rec-fib/, "chain-" i, s); print s
     }}' "$fixture" > "$root/cutoff.ben"
echo '(assert (= 55 (chain-1 10) (chain-65 10)))' >> "$root/cutoff.ben"
(BENDER_NATIVE_RECURSIVE=1 BENDER_WPO_RECURSIVE=1 BENDER_NATIVE_EXPLAIN_RECURSION=1 compile cutoff "$root/cutoff.ben")
test "$(grep -c 'wpo-recursion .* prefer-resumable ' "$root/cutoff.log")" = 65
test "$(grep -c '^recursive-native .* chain-' "$root/cutoff.log")" = 1
if grep -q 'WPO recursive numeric self-call' "$root/cutoff-native/native.c"; then
    echo 'duplicate executor across recursive registry cutoff' >&2
    exit 1
fi
"$root/cutoff"
(BENDER_WPO_RECURSIVE=1 compile twins "$root/twins.ben")
test "$(grep -c 'WPO recursive numeric self-call' "$root/twins-native/native.c")" = 1
if grep -E '^recursive-native [0-9]+ wpo-rec-(fib|twin)$' "$root/twins.log"; then
    echo 'duplicate legacy recursive executor' >&2
    exit 1
fi
"$root/twins"
BENDER_WPO_RECURSIVE=0 compile off "$root/recursive.ben"
BENDER_WPO_RECURSIVE=1 compile ordinary "$root/recursive.ben" -c
if grep -q 'wpo-rec-takr-' "$root/ordinary-native/native-executors.txt"; then
    echo 'ordinary recursion unexpectedly seeded a mutual component' >&2
    exit 1
fi
export BENDER_WPO_MUTUAL=1
BENDER_WPO_RECURSIVE=1 BENDER_WPO_RAW_MUTUAL=0 compile on "$root/recursive.ben" --ldflags '-DBENDER_WPO_LIGHT_PROBE'
for name in native.c native-executors.txt native-continuations.txt; do
    cmp "$root/default-native/$name" "$root/off-native/$name"
done
gen="$root/on-native"
if grep -q 'WPO recursive numeric self-call' "$root/off-native/native.c"; then
    echo 'Disabled WPO recursion emitted a recursive specialization' >&2
    exit 1
fi
./build/bender --no-jit "$root/recursive.ben" >"$root/vm.out"
"$root/off" >"$root/off.out" 2>"$root/off.err"
cmp "$root/vm.out" "$root/off.out"

id_for() {
    awk -v name="wpo-rec-$1" '$2 == name { id = $1; ++n } END { if (n == 1) print id; else exit 1 }' \
        "$gen/native-executors.txt"
}
for name in fib tak overflow deep; do
    id=$(id_for "$name")
    grep -q "nx_${id}_recursive_level(c,k+1," "$gen/native.c"
    export "WPO_RECURSIVE_$(echo "$name" | tr '[:lower:]' '[:upper:]')=$id"
done
export WPO_RECURSIVE_PEERA="$(id_for takr-a)"
export WPO_RECURSIVE_PEERB="$(id_for takr-b)"
grep -qF 'cx->depth--; return nrv_;' "$gen/native.c"
if grep -qF 'cx->depth--; NF_RET_VALUE(nrv_)' "$gen/native.c"; then
    echo 'tail hop records a duplicate return through the old frame' >&2
    exit 1
fi
for id in "$WPO_RECURSIVE_PEERA" "$WPO_RECURSIVE_PEERB"; do
    grep -q "ndef_->native_code != nf_code_$id()" "$gen/native.c"
    if grep -q "nx_${id}_recursive_level" "$gen/native.c"; then
        echo 'TAKR was incorrectly treated as self-recursive' >&2
        exit 1
    fi
done
run() {
    label=$1
    shift
    env "$@" "$image" >"$root/$label.out" 2>"$root/$label.err" ||
        { cat "$root/$label.err" >&2; exit 1; }
    sed -E '/^\[(FIB|TAK|OVERFLOW|DEEP|PEERA|PEERB|WIDEA|WIDEB)\] /d' "$root/$label.out" >"$root/$label.program.out"
    cmp "$root/vm.out" "$root/$label.program.out"
}
image="$root/on"
run on
run force BENDER_NATIVE_FORCE_DEOPT=1
run no-cont BENDER_NATIVE_NO_CONTINUATION=1
run verify BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
for name in PEERA PEERB; do
    grep -Eq "^\[$name\] [1-9][0-9]* [1-9][0-9]* 0 0$" "$root/on.out"
    for label in force no-cont; do
        grep -Eq "^\[$name\] [0-9]+ 0 0 0$" "$root/$label.out"
    done
done
for name in FIB TAK OVERFLOW DEEP; do
    grep -Eq "^\[$name\] [1-9][0-9]* [1-9][0-9]* [0-9]+ [1-9][0-9]*$" "$root/on.out"
    grep -Fx "[$name] 0 0 0 0" "$root/force.out"
    grep -Fx "[$name] 0 0 0 0" "$root/no-cont.out"
done
grep '^\[' "$root/on.out"

BENDER_WPO_RECURSIVE=1 BENDER_WPO_RAW_MUTUAL=1 compile raw "$root/recursive.ben"
gen="$root/raw-native"
image="$root/raw"
export WPO_RECURSIVE_WIDEA="$(id_for wide-a)"
export WPO_RECURSIVE_WIDEB="$(id_for wide-b)"
for name in takr-a takr-b wide-a wide-b single-a single-b single-c; do
    id=$(id_for "$name")
    grep -q "^native-executor $id wpo-rec-$name raw-mutual$" "$root/raw.log"
    grep -q "nx_${id}_mutual_level(c,k+1,top,i,child," "$gen/native.c"
done
run raw
run raw-force BENDER_NATIVE_FORCE_DEOPT=1
run raw-no-cont BENDER_NATIVE_NO_CONTINUATION=1
run raw-verify BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
for name in PEERA PEERB WIDEA WIDEB; do
    grep -Eq "^\[$name\] [1-9][0-9]* [1-9][0-9]* [0-9]+ [1-9][0-9]*$" "$root/raw.out"
    grep -Fx "[$name] 0 0 0 0" "$root/raw-force.out"
    grep -Fx "[$name] 0 0 0 0" "$root/raw-no-cont.out"
done
grep -Eq '^\[PEERA\] [0-9]+ [0-9]+ [1-9][0-9]* ' "$root/raw.out"

# The pre-existing private caller/leaf ABI and the recursive executor are
# independent producers. Build and run one real image containing both.
./build/bender test/native-private-call-emit.ben \
    "$root/legacy.c" "$root/legacy.ben" "$root/legacy.h"
cat "$root/recursive.ben" "$root/legacy.ben" >"$root/both.ben"
printf '\n(private-source-caller)\n' >>"$root/both.ben"
BENDER_WPO_RECURSIVE=1 BENDER_NATIVE_PRIVATE_CALLS=1 compile both "$root/both.ben"
grep -q '_private_spec = .*BENDER_NATIVE_PRIVATE_CALLER' "$root/both-native/native.c"
grep -q '_private_spec = .*BENDER_NATIVE_PRIVATE_LEAF' "$root/both-native/native.c"
grep -q 'WPO recursive numeric self-call' "$root/both-native/native.c"
(
    unset WPO_RECURSIVE_FIB WPO_RECURSIVE_TAK WPO_RECURSIVE_OVERFLOW WPO_RECURSIVE_DEEP
    unset WPO_RECURSIVE_PEERA WPO_RECURSIVE_PEERB WPO_RECURSIVE_WIDEA WPO_RECURSIVE_WIDEB
    BENDER_NATIVE_PRIVATE_CALLS=1 "$root/both"
) >"$root/both.out" 2>"$root/both.err"
cmp "$root/vm.out" "$root/both.out"
echo 'WPO recursive native calls, disabled emission identity and VM/fallback parity passed'

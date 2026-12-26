#!/bin/sh
# Run from repository root after make. All outputs stay in a unique scratch root.
set -eu
: "${BENDER_AOT_TEST_ROOT:?set a private scratch root}"
: "${XDG_CACHE_HOME:?set a private cache root}"
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-executor-XXXXXXXX")
export BENDER_NO_PROFILE=1
echo "native executor evidence: $root"
python3 test/native-executor-allowlist.py
python3 test/native-executor-allowlist-test.py
sh test/suite-native-shifts.sh
sh test/suite-native-closure.sh
sh test/suite-native-closure-guards.sh
BENDER_NATIVE_EXECUTORS=1 ./build/bender tools/callgraph.ben test/fixtures/native-executor.ben --emit-native-lib "$root/generated" > "$root/emitter.log" 2>&1
# Resolve exact mixed-fixture roles from the manifest paired with native.c.
# BEGIN mixed-role-map (also extracted verbatim for source-only checks)
awk '
BEGIN {
    role["boundary"] = "BOUNDARY"; role["tail-boundary"] = "TAIL"
    role["build-buffer"] = "BUFFER"; role["iterate-table"] = "ITER"
    role["numeric-sum"] = "SUM"
}
{
    key = $1
    if (key ~ /^[0-9]+$/) {
        sub(/^0+/, "", key)
        if (key == "") key = "0"
    }
    ids["id:" key]++
    if ($2 in role) {
        count[$2]++
        id[$2] = $1
        if (NF != 2 || $1 !~ /^(0|[1-9][0-9]*)$/) {
            print "invalid mixed executor manifest row: " $0 > "/dev/stderr"
            bad = 1
        }
    }
}
END {
    for (name in role) {
        if (count[name] != 1) {
            print "mixed executor role must occur exactly once: " name > "/dev/stderr"
            bad = 1
        } else if (ids["id:" id[name]] != 1) {
            print "mixed executor ID collision: " name " " id[name] > "/dev/stderr"
            bad = 1
        }
    }
    if (bad) exit 1
    for (name in role) print "#define MIXED_ID_" role[name] " " id[name]
}
' "$root/generated/native-executors.txt" > "$root/mixed-native-ids.h"
# END mixed-role-map
./build/bender test/native-executor-opcodes.ben "$root/generated/native.c"
test ! -s "$root/generated/native-names.txt"
grep 'numeric-sum' "$root/generated/native-executors.txt"
grep 'numeric-nested' "$root/generated/native-executors.txt"
# Stage 2: mixed-op bodies (calls/pushes/collection ops/division as VM
# boundaries) are admitted, including through the imported mixed module.
grep 'boundary' "$root/generated/native-executors.txt"
grep 'unsupported-loop' "$root/generated/native-executors.txt"
# AI-authored (Phase 3h step 4): bit immediates (borim) are lowered now, so
# the former unsupported-bit fixture becomes an executor.
grep 'unsupported-bit' "$root/generated/native-executors.txt"
# Fast-path calls must be emitted, not just the generic VM boundaries.
grep -q 'bender_native_array_put_fast' "$root/generated/native.c"
grep -q 'bender_native_buffer_put_fast' "$root/generated/native.c"
grep -q 'bender_native_table_get_fast' "$root/generated/native.c"
grep -q 'bender_native_container_call_fast' "$root/generated/native.c"
grep -q 'bender_native_table_put_fast' "$root/generated/native.c"
grep -q 'bender_native_buffer_push_string_ready' "$root/generated/native.c"
grep -q 'bender_native_core_predicate' "$root/generated/native.c"
grep -q 'bender_native_register_predicates' "$root/generated/native.c"
# Continuation emission is narrowed: with no profile, an attempt is
# emitted only at a call PC the static call graph resolves to another
# executor (AI-authored, Phase 3h step 6: a direct native-to-native edge,
# src/core/native_call_edge.c), one per reported edge, and never the former
# trampoline-only attempt. An always-on attempt at every non-terminal call PC
# cost +0.6-1.0% geomean for no measurable benefit.
if grep -q 'bender_native_call_enter' "$root/generated/native.c"; then
    echo "profile-free build emitted a trampoline continuation attempt" >&2; exit 1
fi
static_sel=$(wc -l < "$root/generated/native-continuations.txt" | tr -d ' ')
static_emitted=$(grep -c 'bender_native_edge_call(f' "$root/generated/native.c" || true)
test "$static_sel" = "$static_emitted"
if test "$static_sel" != 0 && grep -v ' static$' "$root/generated/native-continuations.txt"; then
    echo "profile-free build selected a non-static continuation" >&2; exit 1
fi
# Native telemetry is opt-in for --aot images (boot.ben): every image whose
# checks read executor-stats, NATIVE_OPS_STATS, kernel call counts or
# --work-profile counters is built with --native-telemetry.
BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot test/fixtures/native-executor.ben --native --native-telemetry --no-auto-pgo -o "$root/image" > "$root/image-build.log" 2>&1
"$root/image" > "$root/image.log" 2>&1
grep 'image-executor' "$root/image.log"
# AI-authored: an emitted splice boundary must actually attach and execute.
splice=test/fixtures/native-executor-splice.ben
./build/bender "$splice"
BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot "$splice" --native --native-telemetry \
    --no-auto-pgo -o "$root/splice" > "$root/splice-build.log" 2>&1
grep -q 'NX_BOUNDARY([0-9][0-9]*); /\* pusha: VM executes once \*/' \
    "$root/splice-native/native.c"
BENDER_JIT=off "$root/splice" --work-profile "$root/splice.json"
python3 - "$root/splice.json" <<'PY'
import json
import sys

with open(sys.argv[1]) as report:
    rows = json.load(report)["top_native_ops"]
assert any(row["name"] == "sum-with-splice" and row["ops"] > 0
           and row["vm_exits"] > 0 for row in rows), rows
PY
# Stage 2's guarded geti/next/string equality, scratch tuple and FFI alias
# call require the *actual* executor-enabled runtime (the generic C harness
# below also checks budget-1/2 PCs). Build a tiny struct-by-value dylib in
# this private root: the alias wrapper allocates a tuple return under GC
# pressure, so a shortcut that drops argument roots cannot pass this gate.
case "$(uname -s)" in
    Darwin) ops_ext=dylib; ops_link=-dynamiclib ;;
    Linux) ops_ext=so; ops_link=-shared ;;
    *) echo "native-ops fixture requires a POSIX shared library" >&2; exit 1 ;;
esac
${CC:-cc} -O2 -fPIC "$ops_link" test/fixtures/native-executor-ops-lib.c \
    -o "$root/native-ops.$ops_ext"
export BENDER_NATIVE_OPS_LIB="$root/native-ops.$ops_ext"
./build/bender --aot test/fixtures/native-executor-ops-main.ben --native \
    --no-auto-pgo -o "$root/ops-boxed" > "$root/ops-boxed-build.log" 2>&1
BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot \
    test/fixtures/native-executor-ops-main.ben --native --native-telemetry --no-auto-pgo \
    -o "$root/ops-native" > "$root/ops-native-build.log" 2>&1
grep 'indexed-loop' "$root/ops-native-native/native-executors.txt"
grep 'scratch-loop' "$root/ops-native-native/native-executors.txt"
grep 'get-loop' "$root/ops-native-native/native-executors.txt"
grep 'buffer-loop' "$root/ops-native-native/native-executors.txt"
grep 'buffer-guard-loop' "$root/ops-native-native/native-executors.txt"
# The same generated primitive struct writer must accept the scratch array
# fast path and an immutable tuple, with other indexables still going through
# the ordinary bender_getindexed fallback.
grep -q 'if (bender_checktype(v, BENDER_ARRAY))' "$root/ops-native-native/native.c"
grep -q 'else if (bender_checktype(v, BENDER_TUPLE))' "$root/ops-native-native/native.c"
"$root/ops-boxed" > "$root/ops-boxed.out" 2> "$root/ops-boxed.err"
NATIVE_OPS_STATS=1 "$root/ops-native" > "$root/ops-native.out" 2> "$root/ops-native.err"
cmp "$root/ops-boxed.out" "$root/ops-native.out"
grep 'native-ops-global' "$root/ops-native.err"
echo "native geti/next/scratch/alias/GC image parity passed"
# AI-authored: native FFI alias wrappers box :double/:float returns (scalar
# and struct field) with the same NaN rule as bender_ffi_read_one. Every
# NaN payload class must come back as a number, tag-free NaNs bit for bit,
# and the interpreter and the native image must agree on every bit.
${CC:-cc} -O2 -fPIC "$ops_link" test/fixtures/native-nan-alias-lib.c \
    -o "$root/native-nan.$ops_ext"
export BENDER_NATIVE_NAN_LIB="$root/native-nan.$ops_ext"
BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot \
    test/fixtures/native-nan-alias-main.ben --native --no-auto-pgo \
    -o "$root/nan-native" > "$root/nan-native-build.log" 2>&1
grep -q 'return bender_wrap_number_safe(r);' "$root/nan-native-native/native.c"
grep -q 'return bender_wrap_number_safe((double) (r));' "$root/nan-native-native/native.c"
grep -q 'tup\[0\] = bender_wrap_number_safe(in->f0);' "$root/nan-native-native/native.c"
grep -q 'tup\[1\] = bender_wrap_number_safe((double) (in->f1));' "$root/nan-native-native/native.c"
# Reference: the interpreter's own FFI marshaller (bender_ffi_read_one).
./build/bender test/fixtures/native-nan-alias-main.ben > "$root/nan-vm.out"
"$root/nan-native" > "$root/nan-native.out" 2> "$root/nan-native.err"
grep -q '^nan-alias 192 ' "$root/nan-native.out"
grep -q 'ffi aliases installable' "$root/nan-native.err"
cmp "$root/nan-vm.out" "$root/nan-native.out"
echo "native FFI alias NaN canonicalization parity passed"
# AI-authored: the FFI alias decoded-struct cache (32-byte struct argument)
# is tagged with the owning VM (bender_vm_identity) and must keep the
# interpreter's results across hits, misses and collections.
${CC:-cc} -O2 -fPIC "$ops_link" test/fixtures/native-ffi-cache-lib.c \
    -o "$root/native-ffi-cache.$ops_ext"
export BENDER_NATIVE_FFI_CACHE_LIB="$root/native-ffi-cache.$ops_ext"
BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot \
    test/fixtures/native-ffi-cache-main.ben --native --no-auto-pgo \
    -o "$root/ffi-cache-native" > "$root/ffi-cache-native-build.log" 2>&1
grep -q 'ffi_alias_cache_vm_0_0 == bender_vm_identity()' "$root/ffi-cache-native-native/native.c"
./build/bender test/fixtures/native-ffi-cache-main.ben > "$root/ffi-cache-vm.out"
"$root/ffi-cache-native" > "$root/ffi-cache-native.out" 2> "$root/ffi-cache-native.err"
grep -q 'ffi aliases installable' "$root/ffi-cache-native.err"
cmp "$root/ffi-cache-vm.out" "$root/ffi-cache-native.out"
echo "native FFI alias struct cache parity passed"
# AI-authored: ffi/defstruct :kernel getters lowered into tier-A kernels
# load foreign :double/:float bits from native memory. The load applies the
# same NaN rule (arithmetic would otherwise propagate a tag-nibble payload
# into the boxed result), so the native image, where k-add-d and k-mul-f
# run as C kernels, prints exactly the interpreter's bits for every class.
./build/bender --aot test/fixtures/native-nan-struct.ben --native --native-telemetry \
    --no-auto-pgo -o "$root/nan-struct" > "$root/nan-struct-build.log" 2>&1
grep -qx 'k-add-d' "$root/nan-struct-native/native-names.txt"
grep -qx 'k-mul-f' "$root/nan-struct-native/native-names.txt"
test "$(grep -c 'double nxpd_ = (double)' "$root/nan-struct-native/native.c")" = 2
./build/bender test/fixtures/native-nan-struct.ben > "$root/nan-struct-vm.out"
"$root/nan-struct" > "$root/nan-struct.out" 2> "$root/nan-struct.err"
grep -q 'name=k_add_d calls=192 ' "$root/nan-struct.err"
grep -q 'name=k_mul_f calls=192 ' "$root/nan-struct.err"
grep -q '^nan-struct 192 ' "$root/nan-struct.out"
cmp "$root/nan-struct-vm.out" "$root/nan-struct.out"
echo "native defstruct kernel NaN canonicalization parity passed"
# Native-to-native continuation: a 3-deep executor->executor chain, a
# side-effecting callee (exactly-once), a callee that boundary-exits inside
# its own body (stale-`func` detector), a panic three frames deep, recursion
# past the trampoline's chain budget, and an allocating callee.
#
# Two runs of the SAME binary, with the continuation path enabled and
# disabled. Every assertion inside the image must hold both times -- that is
# the differential -- and the counter identity
#   chained call edges + interpreted Bender JOP_CALLs
# must come out to the same total, which is what catches a call executed
# twice or skipped when the callee is pure enough for output to agree.
# The emission is narrowed by :calledges evidence and gated by
# BENDER_EXECUTOR_EDGE_MIN_CALLS, so this leg needs a real profile: --pgo
# collects one, gates the binary against the interpreter, and installs only
# on byte parity.
BENDER_NATIVE_EXECUTORS=1 BENDER_EXECUTOR_EDGE_MIN_CALLS=5 \
    BENDER_EXECUTOR_LEAF_MIN_CALLS=5 ./build/bender --aot \
    test/fixtures/native-continuation.ben \
    --native --pgo '' -o "$root/cont" > "$root/cont-build.log" 2>&1
# Every selected edge is reported, and the emitted C carries exactly one
# attempt per selected PC -- no more, no fewer.
test -s "$root/cont-native/native-continuations.txt"
sel=$(wc -l < "$root/cont-native/native-continuations.txt" | tr -d ' ')
emitted=$(grep -c 'bender_native_edge_call(f' "$root/cont-native/native.c")
echo "continuation emission: selected=$sel emitted=$emitted"
test "$sel" = "$emitted"
"$root/cont" > "$root/cont-on.log" 2>&1
BENDER_NATIVE_NO_CONTINUATION=1 "$root/cont" > "$root/cont-off.log" 2>&1
grep 'native-continuation image passed' "$root/cont-on.log"
grep 'native-continuation image passed' "$root/cont-off.log"
cont_total() { sed -n 's/.*cont-identity total=\([0-9]*\) .*/\1/p' "$1"; }
cont_edges() { sed -n 's/.*continuations=\([0-9]*\) .*/\1/p' "$1"; }
on_total=$(cont_total "$root/cont-on.log")
off_total=$(cont_total "$root/cont-off.log")
on_edges=$(cont_edges "$root/cont-on.log")
off_edges=$(cont_edges "$root/cont-off.log")
echo "continuation identity: on=$on_total off=$off_total edges on=$on_edges off=$off_edges"
test -n "$on_total"
test "$on_total" = "$off_total"
test "$off_edges" = "0"
test "$on_edges" -gt 0
echo "native continuation chain and counter identity passed"
# AI-authored (bytecode increment 3): fannkuch's count-flips frame ends
# exactly at the fiber stack's capacity. Its container reads push nothing,
# so they must stay native; when the executor demanded room for a push it
# never makes, every read exited to the VM (99,504 exits for 5,040 calls
# at size 7), and nothing ever grew the stack.
BENDER_NATIVE_EXECUTORS=1 ./build/bender --aot bench/benchmarksgame/fannkuch.ben --native --native-telemetry \
    --no-auto-pgo -o "$root/fannkuch" > "$root/fannkuch-build.log" 2>&1
"$root/fannkuch" --work-profile - 7 > "$root/fannkuch.out" 2> "$root/fannkuch.prof"
grep -q 'Pfannkuchen(7) = 16' "$root/fannkuch.out"
cf_exits=$(sed -n 's/.*"name":"count-flips","entries":[0-9]*,"ops":[0-9]*,"vm_exits":\([0-9]*\).*/\1/p' "$root/fannkuch.prof" | head -1)
test -n "$cf_exits"
if [ "$cf_exits" -gt 6000 ]; then
    echo "count-flips container reads exit to the VM: $cf_exits exits for 5040 calls" >&2; exit 1
fi
echo "capacity-boundary container reads stay native ($cf_exits exits for 5040 calls)"
# AI-authored (bytecode increment 3 follow-up): the exit count above only
# discriminates when the frame lands exactly at capacity, so also check the
# generated source. Gen-3 fused call headers must not demand push room
# (`f->stacktop + 1 > f->capacity`); the check belongs after the container
# fast path, immediately before the poll / call_enter.
BENDER_NATIVE_EXECUTORS=1 ./build/bender tools/callgraph.ben bench/benchmarksgame/fannkuch.ben \
    --emit-native-lib "$root/fannkuch-generated" > "$root/fannkuch-emit.log" 2>&1
fused_headers=$(grep -c 'f->stacktop != f->stackstart' "$root/fannkuch-generated/native.c" || true)
test "$fused_headers" -gt 0
if grep 'f->stacktop != f->stackstart' "$root/fannkuch-generated/native.c" | grep -q 'f->capacity'; then
    echo "gen-3 fused call header still checks push room early" >&2; exit 1
fi
late_checks=$(grep -c 'if (f->stacktop + 1 > f->capacity) { NX_' "$root/fannkuch-generated/native.c" || true)
test "$late_checks" -gt 0
echo "push-room check is late in generated native.c ($fused_headers fused headers, $late_checks late checks)"
build_case() {
    name=$1
    shift
    cc -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf "$@" -c build/c/bender.c -o "$root/$name.o" > "$root/$name-build.log" 2>&1
    cc -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core "$@" \
       "-DNATIVE_EXECUTOR_C=\"$root/generated/native.c\"" test/native-executor.c "$root/$name.o" \
       -lm -lpthread -ldl -o "$root/$name" >> "$root/$name-build.log" 2>&1
    "$root/$name" test/fixtures/native-executor.ben > "$root/$name.log" 2>&1
    cat "$root/$name.log"
    cc -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core "$@" \
       "-DNATIVE_EXECUTOR_C=\"$root/generated/native.c\"" "-DNATIVE_IDS_H=\"$root/mixed-native-ids.h\"" test/native-executor-mixed.c "$root/$name.o" \
       -lm -lpthread -ldl -o "$root/$name-mixed" >> "$root/$name-build.log" 2>&1
    "$root/$name-mixed" test/fixtures/native-executor.ben > "$root/$name-mixed.log" 2>&1
    cat "$root/$name-mixed.log"
}
build_case budget1 -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=1
build_case budget2 -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2
build_case portable -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NO_COMPUTED_GOTOS
build_case nointerrupt -DBENDER_NATIVE_EXECUTORS -DBENDER_NO_INTERPRETER_INTERRUPT
# Opt-in per-PC retirement census: counts only general emitter branches and
# explicitly reports partial coverage with no gate, so the fused numeric-sum
# region stays uncounted here.
build_case census -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -DBENDER_NATIVE_RETIRE_CENSUS
build_case disabled -DTEST_NATIVE_DISABLED -DBENDER_NO_NATIVE_EXECUTORS
build_case sanitized -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -fsanitize=address,undefined -fno-omit-frame-pointer
echo "native executor matrix passed: $root"

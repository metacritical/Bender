#!/bin/sh
# AI-authored partition emitter regression. Run from the checkout root with
# a native-executor build (build/bender, build/libbender.a and build/bender.h)
# and a POSIX host compiler: sh test/wpo-native-partition.sh
set -eu

bender=${BENDER:-$PWD/build/bender}
runtime=${BENDER_BUILD_DIR:-$(dirname "$bender")}
cc=${CC:-cc}
root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-${TMPDIR:-/tmp}}/wpo-native-partition.XXXXXXXX")
trap 'status=$?; if [ "$status" -eq 0 ] && [ -z "${BENDER_AOT_TEST_ROOT:-}" ]; then
          rm -rf "$root"; else printf "Native partition artifacts: %s\n" "$root" >&2; fi' EXIT

export LC_ALL=C BENDER_NO_PROFILE=1 BENDER_JIT=off BENDER_NATIVE_EXECUTORS=1
export BENDER_NATIVE_CONT_STATIC=1 BENDER_NATIVE_S1A=1 BENDER_NATIVE_S4=1 BENDER_NATIVE_S4_CFUN=1
unset BENDER_AOT_PARTITIONS BENDER_NATIVE_FORCE_DEOPT BENDER_NATIVE_NO_CONTINUATION
unset BENDER_NATIVE_PC0_ENTRY BENDER_NATIVE_TVEC_REGION BENDER_WPO_DIRECT BENDER_WPO_UNBOXED
unset BENDER_NATIVE_MAIN_REGION BENDER_WPO_STATE BENDER_WPO_RECURSIVE
unset BENDER_NATIVE_PRIVATE_CALLS BENDER_NATIVE_CAPTURED_STATE_LEAF BENDER_WPO_SCALAR
export XDG_CACHE_HOME="$root/cache"

# Distinct descriptors with a real backedge, guarded pure-C call, branches
# and bitwise operation. The primary driver uses the worker descriptors in
# direct helper guards and continuation attempts, across native C unit edges.
awk 'BEGIN {
    for (i=0; i<32; ++i) {
        printf "(defn work-%d [n transform]\n", i
        print "  (var total 0)"
        print "  (for i 0 n"
        printf "    (def v (transform (- i %d)))\n", i+3
        printf "    (if (< v %d) (+= total (* v 3)) (-= total (+ v i)))\n", i+7
        print "    (+= total (band i 7)))"
        print "  total)"
    }
    print "(defn driver [n transform]"
    print "  (var total 0)"
    print "  (for r 0 n"
    for (i=0; i<32; ++i) printf "    (+= total (work-%d (+ r 3) transform))\n", i
    print "    nil)"
    print "  total)"
    print "(print (driver 8 math/abs))"
}' > "$root/scale.ben"

emit() {
    dir=$1
    shift
    env "$@" "$bender" tools/callgraph.ben "$source" --emit-native-lib "$dir" \
        > "$dir.log" 2>&1 || { cat "$dir.log" >&2; return 1; }
}

cat > "$root/parts.ben" <<'EOF'
(def [_ dir count] (dyn :args))
(def forms (parse-all (slurp (string dir "/native-parts.jdn"))))
(assert (= 1 (length forms)))
(def parts (first forms))
(assert (and (indexed? parts) (= (scan-number count) (length parts))))
(eachp [i name] parts
  (assert (= name (string "native-part-" (+ i 1) ".c")))
  (print name))
EOF

compile_c() {
    "$cc" -O1 -fwrapv -fno-math-errno -fno-trapping-math -ffp-contract=off \
        -DBENDER_AOT_NATIVE_INIT -DBENDER_NATIVE_TELEMETRY=1 -I "$runtime" -I src/include \
        -Werror=implicit-function-declaration -c "$1" -o "$2"
}

build() (
    dir=$1
    part_count=$2
    mkdir "$dir/objects"
    if [ "$part_count" -ne 0 ]; then
        "$bender" "$root/parts.ben" "$dir" "$part_count" > "$dir/parts"
    else
        : > "$dir/parts"
    fi
    "$bender" tools/mkimage.ben "$source" --native "$dir/native-names.txt" --no-jit \
        "$dir/launcher.c" > "$dir/mkimage.log" 2>&1
    set -- "$dir/objects/launcher.o" "$dir/objects/native.c.o"
    compile_c "$dir/launcher.c" "$1"
    compile_c "$dir/native.c" "$2" &
    pids=$!
    while IFS= read -r part; do
        set -- "$@" "$dir/objects/$part.o"
        compile_c "$dir/$part" "$dir/objects/$part.o" &
        pids="$pids $!"
    done < "$dir/parts"
    failed=0
    for pid in $pids; do
        wait "$pid" || failed=1
    done
    test "$failed" = 0
    "$cc" -o "$dir/image" "$@" "$runtime/libbender.a" -lm -lpthread
)

run() (
    dir=$1 lane=$2
    shift 2
    env "$@" "$dir/image" --work-profile "$dir/$lane.json" \
        > "$dir/$lane.out" 2> "$dir/$lane.err"
    if grep -Eq 'registration refused|tier is inert' "$dir/$lane.err"; then
        cat "$dir/$lane.err" >&2
        exit 1
    fi
    cmp "$root/vm.out" "$dir/$lane.out"
    # Compare deterministic work and per-executor stats, excluding the
    # advisory GC section. This also exercises the shard TLS symbols.
    sed '/"advisory_gc":{/,/^  },/d' "$dir/$lane.json" > "$dir/$lane.work"
    grep -Eq '"native_ops":[1-9][0-9]*' "$dir/$lane.work"
)

source="$root/scale.ben"
"$bender" --no-jit "$source" > "$root/vm.out"
test -s "$root/vm.out"
emit "$root/monolithic"
emit "$root/off" BENDER_AOT_PARTITIONS=0
diff -r "$root/monolithic" "$root/off"
emit "$root/off" BENDER_AOT_PARTITIONS=1
diff -r "$root/monolithic" "$root/off"

emit "$root/split" BENDER_AOT_PARTITIONS=4
emit "$root/repeat" BENDER_AOT_PARTITIONS=4
diff -r "$root/split" "$root/repeat"
for name in native-continuations.txt native-executors.txt native-linked.jdn \
            native-names.txt native-protected.jdn; do
    cmp "$root/monolithic/$name" "$root/split/$name"
done
test "$(grep -c '^BenderNativeStep bender_aot_part_exec_' "$root/split"/native-part-*.c |
    awk -F: '{total += $NF} END {print total}')" = 32
grep -q '&nx_1_code' "$root/split/native.c"
grep -q 'nx_s4_pure_cfun(' "$root/split/native-part-1.c"
for unit in "$root/split"/native*.c; do
    test "$(wc -c < "$unit")" -lt "$(wc -c < "$root/monolithic/native.c")"
done
build "$root/monolithic" 0
build "$root/split" 3
for dir in "$root/monolithic" "$root/split"; do
    run "$dir" native
    run "$dir" forced BENDER_NATIVE_FORCE_DEOPT=1 BENDER_NATIVE_NO_CONTINUATION=1
done
cmp "$root/monolithic/native.work" "$root/split/native.work"
cmp "$root/monolithic/forced.work" "$root/split/forced.work"
grep -Eq '"chained_calls":[1-9][0-9]*' "$root/split/native.work"
grep -Eq '"chained_calls":0,' "$root/split/forced.work"

# Reuse an output directory across downsizing, refusal, and opting out.
emit "$root/repeat" BENDER_AOT_PARTITIONS=2
test -f "$root/repeat/native-part-1.c"
test ! -e "$root/repeat/native-part-2.c"
if env BENDER_AOT_PARTITIONS=4 BENDER_NATIVE_PC0_ENTRY=1 \
    "$bender" tools/callgraph.ben "$source" --emit-native-lib "$root/repeat" \
    > "$root/unsupported.log" 2>&1; then
    exit 1
fi
grep -q 'BENDER_AOT_PARTITIONS is incompatible with BENDER_NATIVE_PC0_ENTRY=1' "$root/unsupported.log"
test ! -e "$root/repeat/native-parts.jdn"
emit "$root/repeat" BENDER_AOT_PARTITIONS=0
for file in "$root/repeat"/native-part*; do test ! -e "$file"; done
for name in native.c native-executors.txt native-continuations.txt; do
    cmp "$root/monolithic/$name" "$root/repeat/$name"
done
if env BENDER_AOT_PARTITIONS=65 "$bender" tools/callgraph.ben "$source" \
    --emit-native-lib "$root/invalid" > "$root/invalid.log" 2>&1; then
    exit 1
fi
grep -q 'BENDER_AOT_PARTITIONS must be a decimal integer from 0 to 64' "$root/invalid.log"

# A request can leave the program monolithic when it has no eligible bodies.
source=test/fixtures/wpo-pgo-cycle.ben
emit "$root/no-bodies"
emit "$root/no-bodies-request" BENDER_AOT_PARTITIONS=4
diff -r "$root/no-bodies" "$root/no-bodies-request"

# Exercise ordinary executors with production typed-vector code and a slot
# receiver that changes type, as well as a nested function attached lazily.
source=test/fixtures/wpo-vector.ben
"$bender" --no-jit "$source" > "$root/vm.out"
emit "$root/vector" BENDER_AOT_PARTITIONS=4
build "$root/vector" 3
run "$root/vector" native
run "$root/vector" forced BENDER_NATIVE_FORCE_DEOPT=1 BENDER_NATIVE_NO_CONTINUATION=1
printf 'Native partitions: 32 split executor bodies; VM, native work, forced fallback and stale-file checks passed\n'

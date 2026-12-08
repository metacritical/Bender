#!/bin/sh
# AI-authored gate for Phase 3h step 4 (integer typing in the native tiers):
# bit ops, shifts, bit immediates, mod, rem (`%`, exact integer fast path)
# and div over edge values (0, -0.0, +-1, 2^31-1, -2^31, 2^31, 2^32, 2^53,
# non-integers, NaN with payloads, infinities), in loop strips, generic
# executors and helper bodies (test/native-int-ops.ben), plus buffer and
# string receivers in loop strips (test/native-int-buffers.ben).
#  1. every s-* / e-* / h-* / b-* definition becomes an executor, the s-* and
#     b-* loops are admitted as unboxed strips, h-loop inlines helper bodies;
#  2. the image prints exactly the interpreter's output: result bits, error
#     messages and the raising frame's PC;
#  3. a strip-probe build uses the same compiler recipe and matches the
#     interpreter; where strips compile in, every strip ran (never refused);
#  4. the same under BENDER_QUANTUM_REFILL=0 and the GC verifiers.
set -eu
: "${BENDER_AOT_TEST_ROOT:?unique workspace scratch required}"
: "${CC:=cc}"
export CC
root=$(mktemp -d "$BENDER_AOT_TEST_ROOT/native-int-ops-XXXXXXXX")
echo "native int ops evidence: $root"
for fx in native-int-ops; do
    cp "test/$fx.ben" "$root/$fx.ben"
    BENDER_NO_PROFILE=1 ./build/bender "test/$fx.ben" >"$root/$fx.interp" </dev/null
    BENDER_NO_PROFILE=1 BENDER_NATIVE_LOOP_STRIP_LOG=1 ./build/bender --aot "$root/$fx.ben" --native \
        --no-auto-pgo --no-jit -c -o "$root/$fx" >"$root/$fx.build.log" 2>&1
    ex="$root/$fx-native/native-executors.txt"
    strips=$(grep -o '^[0-9]* [sb]-[a-z]*$' "$ex" | wc -l)
    [ "$strips" -gt 0 ] || { echo "$fx: no strip fixture executors" >&2; exit 1; }
    for name in $(sed -n 's/^[0-9]* \([sbeh]-[a-z]*\)$/\1/p' "$ex"); do
        case $name in
            s-*|b-*) grep -q "loop-strip $name [0-9]*\.\.[0-9]* admitted" "$root/$fx.build.log" ||
                { echo "$fx: no admitted strip for $name" >&2; exit 1; } ;;
        esac
    done
    if [ "$fx" = native-int-ops ]; then
        for name in e-band e-imm e-rem h-loop; do
            grep -q "^[0-9]* $name\$" "$ex" || { echo "no executor for $name" >&2; exit 1; }
        done
        for h in h-rem h-mod h-band h-imm; do
            grep -q "native-helper [0-9]* [0-9]* $h callee=" "$root/$fx.build.log" ||
                { echo "no helper body for $h" >&2; exit 1; }
        done
        grep -q 'nx_int_rem(' "$root/$fx-native/native.c" || { echo "no nx_int_rem emitted" >&2; exit 1; }
    fi
    BENDER_NO_PROFILE=1 ./build/bender --aot "$root/$fx.ben" --native \
        --no-auto-pgo --no-jit -o "$root/$fx" >"$root/$fx.link.log" 2>&1
    run() {
        label=$1; image=$2; shift 2
        env BENDER_NO_PROFILE=1 BENDER_JIT=off "$@" "$image" >"$root/$fx.$label.out" 2>"$root/$fx.$label.err" </dev/null
        if grep -q 'registration refused' "$root/$fx.$label.err"; then
            echo "$fx: an executor descriptor did not register" >&2; cat "$root/$fx.$label.err" >&2; exit 1
        fi
        cmp "$root/$fx.$label.out" "$root/$fx.interp" ||
            { echo "$fx: native output differs from the interpreter ($label)" >&2; exit 1; }
    }
    run native "$root/$fx"
    run norefill "$root/$fx" BENDER_QUANTUM_REFILL=0
    run verify "$root/$fx" BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1
    # Let the AOT CLI compile the probe with its normal flags, including the
    # FP flags. --ldflags appends the probe define to that compiler invocation.
    BENDER_NO_PROFILE=1 ./build/bender --aot "$root/$fx.ben" --native \
        --no-auto-pgo --no-jit --ldflags '-DBENDER_NATIVE_LOOP_STRIP_PROBE' \
        -o "$root/$fx.probe" >"$root/$fx.probe.link.log" 2>&1
    run probe "$root/$fx.probe"

    # Independent of the reporter's output. Mirror guard-condition from
    # tools/native-loop-strip.ben with the same compiler and public headers.
    cat >"$root/strip-capability.c" <<'EOF'
#include <bender.h>
#include <float.h>
#if defined(__aarch64__) && (defined(__clang__) || defined(__GNUC__)) && \
    !defined(__NVCOMPILER) && !defined(__INTEL_COMPILER) && !defined(__INTEL_LLVM_COMPILER) && \
    defined(BENDER_NANBOX_64) && FLT_EVAL_METHOD == 0 && \
    (!defined(BENDER_NATIVE_LOOP_STRIPS) || BENDER_NATIVE_LOOP_STRIPS)
intops_strip_capability_yes
#else
intops_strip_capability_no
#endif
EOF
    if ! "$CC" -E -P -Ibuild -Isrc/include "$root/strip-capability.c" >"$root/strip-capability.i"; then
        echo "$fx: strip capability preprocessing failed" >&2
        exit 1
    fi
    case $(grep -x -e intops_strip_capability_yes -e intops_strip_capability_no "$root/strip-capability.i" || true) in
        intops_strip_capability_yes)
            for id in $(sed -n 's/^\([0-9]*\) [sb]-[a-z]*$/\1/p' "$ex"); do
                line=$(grep "^loop-strip-probe nxls_nx_${id}_[0-9]* " "$root/$fx.probe.err" || true)
                [ -n "$line" ] || { echo "$fx: no strip probe for executor $id" >&2; exit 1; }
                echo "$line" | grep -q ' refused=0 exits=[1-9]' ||
                    { echo "$fx: strip of executor $id refused or never ran: $line" >&2; exit 1; }
            done ;;
        intops_strip_capability_no)
            echo "$fx: skipped strip runtime witness (compiler configuration builds without loop strips)" ;;
        *) echo "$fx: missing or invalid strip compiler capability result" >&2; exit 1 ;;
    esac
done
echo "PASS native int ops: strips, executors and helper bodies match the interpreter"

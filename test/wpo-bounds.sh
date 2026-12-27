#!/bin/sh
# AI-authored Phase 4A gate. From the checkout root: make all && sh test/wpo-bounds.sh
# Requires the host C compiler and an AArch64 native-executor runtime.
set -eu
: "${CC:=cc}"
export CC BENDER_NO_PROFILE=1 BENDER_JIT=off
unset BENDER_NATIVE_FORCE_DEOPT BENDER_WPO_TVEC_BOUNDS BENDER_WPO_NEST
root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-${TMPDIR:-/tmp}}/wpo-bounds.XXXXXXXX")
echo "typed-vector bounds evidence: $root"

"$CC" -Ibuild -Isrc/include -Isrc/conf -dM -E -x c test/native-int-ranges-support.h \
    >"$root/support.macros"
if ! grep -qx '#define BENDER_TEST_INT_RANGES_SUPPORTED 1' "$root/support.macros"; then
    echo 'SKIP typed-vector bounds: general native loop strips are not supported'
    exit 0
fi
export BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_LOOP_STRIP_EXTRA=1 BENDER_NATIVE_LOOP_STRIP_LOG=1
fixture=test/suite-wpo-bounds.ben
./build/bender --no-jit "$fixture" >"$root/vm.out"
test -s "$root/vm.out"

build() {
    mode=$1; shift
    ./build/bender --aot "$fixture" --native --native-telemetry --no-auto-pgo --no-jit \
        --ldflags '-DBENDER_NATIVE_LOOP_STRIP_PROBE' "$@" -o "$root/$mode" \
        >"$root/$mode.log" 2>&1 || { cat "$root/$mode.log" >&2; exit 1; }
}
build default -c
BENDER_WPO_TVEC_BOUNDS=0 build off
BENDER_WPO_TVEC_BOUNDS=1 build on
cmp "$root/default-native/native.c" "$root/off-native/native.c"
if grep -q 'tvec bounds' "$root/off-native/native.c"; then
    echo 'disabled typed-vector bounds still emits a guard' >&2
    exit 1
fi

strip_name() {
    mode=$1 name=$2
    id=$(awk -v name="$name" '$2 == name {print $1}' "$root/$mode-native/native-executors.txt")
    header=$(sed -n "s/^loop-strip $name \([0-9]*\)\.\.[0-9]* admitted\$/\1/p" "$root/$mode.log")
    test -n "$id" && test -n "$header" || { echo "missing strip for $name" >&2; return 1; }
    printf 'nxls_nx_%s_%s\n' "$id" "$header"
}

body() {
    strip=$(strip_name "$1" "$2")
    awk -v strip="$strip" '
        /^static .*int32_t / && index($0, "int32_t " strip "(Bender ") {found = body = 1}
        body {print}
        /^#undef NXLS_TICK$/ {body = 0}
        END {exit !found}
    ' "$root/$1-native/native.c"
}

body off 'bounds-counted!' >"$root/counted-off.c"
body on 'bounds-counted!' >"$root/counted-on.c"
body on 'bounds-s32!' >"$root/s32-on.c"
body on bounds-zero >"$root/zero-on.c"
body on bounds-length >"$root/length-on.c"
grep -q 'double nxls_ky_' "$root/counted-off.c"
grep -q 'if ((int64_t)0 >= nxls_n0_) goto' "$root/counted-off.c"
test "$(grep -cxF 'if (nxls_n0_ <= 3) NXLS_RETURN(-1); /* tvec bounds */' "$root/counted-on.c")" -eq 1
awk '
    /tvec bounds/ { guarded = 1 }
    /bender_native_poll_cache_view/ { entry_guard = guarded }
    END { exit !entry_guard }
' "$root/counted-on.c"
grep -Eq 'nxls_ld_f64_\(nxls_e0_, nxls_d[0-9]+_l\)' "$root/counted-on.c"
grep -Eq 'nxls_e0_\[nxls_d[0-9]+_l\] = ' "$root/counted-on.c"
grep -q 'nxls_ld_f64_(nxls_e0_, 0)' "$root/counted-on.c"
grep -q 'nxls_e0_\[0\] = ' "$root/counted-on.c"
grep -qF 'if (nxls_n0_ <= 3) NXLS_RETURN(-1); /* tvec bounds */' "$root/s32-on.c"
grep -qF 'if ((double)nxls_si_ != nxls_sv_) goto' "$root/s32-on.c"
grep -qF '__builtin_islessequal(nxls_sv_, 2147483647.0)' "$root/s32-on.c"
grep -qF 'if (nxls_n0_ <= 0) NXLS_RETURN(-1); /* tvec bounds */' "$root/zero-on.c"
grep -Eq 'nxls_ld_f32_\(nxls_e0_, nxls_d[0-9]+_l\)' "$root/zero-on.c"
grep -qF 'if (nxls_n1_ < 0 || nxls_n1_ > INT32_MAX) NXLS_RETURN(-1);' "$root/length-on.c"
grep -qF 'if (nxls_n0_ <= 3) NXLS_RETURN(-1); /* tvec bounds */' "$root/length-on.c"
if grep -Eq 'nxls_ky_|if \(\(int64_t\)0 >= nxls_n0_\) goto' "$root/"*-on.c; then
    echo 'a proven typed-vector access still checks its index in the body' >&2
    exit 1
fi
for name in 'bounds-unproven!' bounds-negative; do
    body on "$name" >"$root/checked.c"
    grep -q 'if ((double)nxls_ix_ != nxls_ky_) goto' "$root/checked.c"
    grep -q '__builtin_isless(nxls_ky_, (double)nxls_n0_)' "$root/checked.c"
    if grep -q 'tvec bounds' "$root/checked.c"; then
        echo "unexpected entry guard in $name" >&2
        exit 1
    fi
done

run() {
    image=$1 label=$2; shift 2
    env "$@" "$root/$image" >"$root/$label.out" 2>"$root/$label.err" ||
        { cat "$root/$label.err" >&2; exit 1; }
    cmp "$root/vm.out" "$root/$label.out"
}
run off off
run on on
run on forced BENDER_NATIVE_FORCE_DEOPT=1
run on norefill BENDER_QUANTUM_REFILL=0
run on verify BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1

for name in 'bounds-counted!' 'bounds-s32!' bounds-zero bounds-length; do
    strip=$(strip_name on "$name")
    grep -E "^loop-strip-probe $strip refused=[0-9]+ exits=[1-9][0-9]* " "$root/on.err"
done
counted=$(strip_name on 'bounds-counted!')
grep -Eq "^loop-strip-probe $counted refused=[1-9][0-9]* " "$root/on.err"
echo 'PASS typed-vector bounds: generated C, entry refusal and native/VM parity'

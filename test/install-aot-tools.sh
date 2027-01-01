#!/bin/sh
# AI-authored regression: `make install` must provide everything an installed
# `bender --aot --native` needs. It installs into a private PREFIX, checks that
# every module the installed tools import is present, then builds and runs a
# tiny native AOT program from outside the repository using only the install.
# Run from the repository root:  make test-install-aot
set -eu
here=$(pwd)
root=$(mktemp -d "${TMPDIR:-/tmp}/bender-install-aot-XXXXXXXX")
trap 'rm -rf "$root"' EXIT HUP INT TERM
prefix="$root/prefix"
${MAKE:-make} install PREFIX="$prefix" LDCONFIG= > "$root/install.log" 2>&1 || {
    cat "$root/install.log" >&2; echo "make install failed" >&2; exit 1; }
tools="$prefix/lib/bender/tools"
test -s "$tools/wpo/stack-heights.ben"
printf '%s\n' '(defn square [x] (* x x)) (defn size-of [items] (length items)) (error (square (size-of "example")))' > "$root/wpo.ben"
"$prefix/bin/bender" "$tools/wpo/driver.ben" "$root/wpo.ben" > "$root/wpo.out"
grep -q '^path=root/0 .* reads=[1-9]' "$root/wpo.out"
./build/bender tools/wpo/driver.ben "$root/wpo.ben" > "$root/wpo.repo"
cmp "$root/wpo.repo" "$root/wpo.out"
BENDER_WPO_NOTES=1 "$prefix/bin/bender" "$tools/callgraph.ben" "$root/wpo.ben" \
    > "$root/notes.stdout" 2> "$root/notes.stderr"
grep -q '^wpo-note .*function="square" .*pc=0 .*kind=numeric-operands ' "$root/notes.stderr"
grep -q '^wpo-note .*function="size-of" .*pc=0 .*kind=length-receiver .*argument "items"' "$root/notes.stderr"
# Every relative module a tool imports (including ./wpo/cfg) -- including the
# tools/callgraph-*.ben phase modules callgraph.ben imports -- and the
# template callgraph slurps from its own directory, must be installed with it.
for tool in "$tools"/*.ben; do
    for dep in $(sed -n 's|^(import \./\([A-Za-z0-9_/-]*\).*|\1|p' "$tool"); do
        test -f "$tools/$dep.ben" || {
            echo "installed $(basename "$tool") imports ./$dep, which is not installed" >&2; exit 1; }
    done
done
# Literal sibling .ben names also include dynamically loaded modules. Compare
# only against real repository tools, so fixture/data names are not required.
for tool in "$tools"/*.ben; do
    for dep in $(grep -oE '"[A-Za-z0-9_-]+\.ben"' "$tool" | tr -d '"' || :); do
        if test -f "tools/$dep" && ! test -f "$tools/$dep"; then
            echo "installed $(basename "$tool") references $dep, which is not installed" >&2; exit 1
        fi
    done
done
test -f "$tools/work-profile-template.c" || {
    echo "work-profile-template.c is not installed beside callgraph.ben" >&2; exit 1; }
# Tools that boot.ben spawns or runs by name (aot-run-tool / aot-tools-dir
# call sites), and files an installed tool slurps from its own directory by
# name (`"/name.ben"` / `"/name.c"` literals) or loads with dofile, must be
# installed as well.
for name in $(grep -E 'tooldir|aot-tools-dir|aot-run-tool' src/boot/boot.ben \
        | grep -oE '"/?[A-Za-z0-9_-]+\.ben"' | tr -d '"/' | sort -u) \
        $(grep -h 'slurp' "$tools"/*.ben | grep -oE '"/[A-Za-z0-9_-]+\.(ben|c)"' | tr -d '"/' | sort -u) \
        $(grep -h 'dofile' "$tools"/*.ben | grep -oE '"[A-Za-z0-9_-]+\.ben"' | tr -d '"' | sort -u); do
    test -f "$tools/$name" || {
        echo "$name is spawned or read by name but is not installed" >&2; exit 1; }
done
test -f "$prefix/lib/bender/build/bender.h" && test -f "$prefix/lib/bender/build/libbender.a" || {
    echo "AOT root build/bender.h or build/libbender.a is not installed" >&2; exit 1; }
for header in src/include/bender-jit-*.h; do
    cmp "$header" "$prefix/lib/bender/build/${header##*/}"
    cmp "$header" "$prefix/include/bender/${header##*/}"
done
# A tiny native-eligible program, built and run from a directory with no
# access to the repository's tools/ or build/ trees.
work="$root/work"
mkdir "$work"
cat > "$work/tiny.ben" <<'EOF'
(defn spin [n]
  (var s 0)
  (for i 0 n (set s (+ s (* i 2))))
  s)
(print (spin 1000))
EOF
cd "$work"
export BENDER_NO_PROFILE=1
XDG_CACHE_HOME="${XDG_CACHE_HOME:-$root/cache}"
export XDG_CACHE_HOME
build_and_check() {
    label=$1
    "$prefix/bin/bender" --aot tiny.ben --native --no-auto-pgo -o tiny > build.log 2>&1 || {
        cat build.log >&2; echo "installed --aot --native build failed ($label)" >&2; exit 1; }
    test -x ./tiny
    ./tiny > image.out
    "$prefix/bin/bender" tiny.ben > vm.out
    cmp image.out vm.out
    test "$(cat image.out)" = 999000
    echo "installed --aot --native build passed ($label)"
    rm -f tiny image.out vm.out
}
# 1. Discovery from the executable's own prefix (<prefix>/lib/bender/tools),
# with no BENDER_TOOLS. Meaningless if a system install would satisfy the
# fallback search paths instead, so skip it then.
if test -f /usr/local/lib/bender/tools/callgraph.ben || test -f /usr/lib/bender/tools/callgraph.ben; then
    echo "skipping prefix discovery: a system-wide bender tools dir exists"
else
    unset BENDER_TOOLS
    build_and_check "prefix discovery"
fi
# 2. Explicit override.
BENDER_TOOLS="$tools"
export BENDER_TOOLS
build_and_check "BENDER_TOOLS"
# Registry pruning only changes the private decoder dictionary. Check
# the payload, normal execution and a core function used only by -e.
# AI-authored by OpenAI GPT-6.3 Astra.
for mode in 0 1; do
    BENDER_WPO_IMAGE_NAMES="$mode" "$prefix/bin/bender" --aot tiny.ben --native \
        --no-auto-pgo --no-jit -o "names$mode" > "names$mode.log" 2>&1 || {
            cat "names$mode.log" >&2; exit 1; }
    grep '^static const unsigned char bender_aot_image\[\]' "names$mode.c" > "image$mode.txt"
    test "$(./names"$mode")" = 999000
    test "$(./names"$mode" -e '(print (string/ascii-upper "ok"))')" = OK
done
cmp image0.txt image1.txt
grep -q '^  "string/ascii-upper",' names0.c
if grep -q '^  "string/ascii-upper",' names1.c; then
    echo "unused registry name survived" >&2; exit 1
fi
# Resolve public modules from the staged prefix (the binary's configured
# module path can still point at the original build prefix).
check_module() {
    name=$1 expected=$2
    cp "$here/test/fixtures/aot-clj/$name.ben" .
    BENDER_PATH="$prefix/lib/bender" \
        "$prefix/bin/bender" --no-jit --aot "$name.ben" --native --no-auto-pgo -o "$name" > "$name.log" 2>&1 || {
        cat "$name.log" >&2; echo "installed $name build failed" >&2; exit 1; }
    test "$(./"$name")" = "$expected"
}
check_module portable-core "portable clj/core: ok"
check_module math-namespaces "math namespaces: ok"
check_module spec-namespaces "spec namespace: ok"
# AI-authored: verify the installed seal module outside the checkout.
cat > sealed.ben <<'EOF'
(defn sealed-sum [n] (var acc 0) (for i 0 n (+= acc i)) acc)
(print (sealed-sum 1000))
EOF
"$prefix/bin/bender" --aot sealed.ben --native --closed-world --no-auto-pgo \
    -o sealed > sealed.log 2>&1 || { cat sealed.log >&2; exit 1; }
grep -q 'closed-world manifest' sealed.log
test "$(./sealed)" = 499500
# AI-authored: the optional report uses a lazy require, outside the import scan.
BENDER_FACTS_REPORT=1 "$prefix/bin/bender" --no-jit "$tools/callgraph.ben" tiny.ben > facts.txt
grep -q '^facts-v1 .*"spin"' facts.txt
"$prefix/bin/bender" --no-jit "$tools/sa-copy-census.ben" facts.txt > census.txt
grep -q '"spin"' census.txt
grep -q ':live-authority :none' census.txt
# A real installed-tool emission must be able to resolve the lazily loaded
# array-scan verifier, and leave its typed original PCs beside generated C.
case "$(uname -s):$(uname -m)" in
    Darwin:arm64)
        # Both passes load modules lazily. Use only the staged library and
        # compare the public opt-out against the same typed input.
        test -s "$tools/wpo/early-call-representation.ben"
        test -s "$tools/wpo/early-private-abi.ben"
        test -s "$tools/wpo/early-call-tokens.ben"
        test -s "$tools/wpo/early-machine-chain.ben"
        test -s "$tools/wpo/early-machine-predicates.ben"
        test -s "$tools/wpo/early-global-predicates.ben"
        test -s "$tools/wpo/early-global-i32.ben"
        test -s "$tools/wpo/early-global-arrays.ben"
        test -s "$tools/wpo/shared-array-storage.ben"
        test -s "$tools/wpo/early-indexed-origins.ben"
        test -s "$tools/wpo/early-machine-i32.ben"
        test -s "$tools/wpo/i32-decode.ben"
        test -s "$tools/wpo/early-machine-chain-vm.ben"
        test -s "$tools/wpo/aot-join-frame.ben"
        test -s "$tools/wpo/early-pair-count.ben"
        test -s "$tools/wpo/aot-pair-count.ben"
        test -s "$tools/wpo/loop-array-indices.ben"
        test -s "$tools/loop-executor-jit-copy.ben"
        test -s "$tools/native-loop-strip-array-reuse.ben"
        # Emit and link with only the installed modules, public headers
        # and static runtime. This catches accidental private includes.
        mkdir chain-test
        ln -s "$tools" tools
        cp "$here/test/fixtures/wpo-array-reuse.ben" array-reuse.ben
        for mode in wpo no-wpo; do
            BENDER_WPO_ARRAY_REUSE=1 BENDER_WPO_ARRAY_REUSE_ENTRY=1 \
                "$prefix/bin/bender" build array-reuse.ben "--$mode" \
                --no-pgo --no-jit --no-incremental -o "array-$mode" >"array-$mode.log" 2>&1 ||
                { cat "array-$mode.log" >&2; exit 1; }
            "./array-$mode" disjoint >"array-$mode.out"
        done
        grep -Fq '/* array read reuse */' array-wpo-native/native.c
        grep -Fq '/* array reuse entry guard */' array-wpo-native/native.c
        test -s array-no-wpo-native/native.c
        if grep -Fq '/* array read reuse */' array-no-wpo-native/native.c; then exit 1; fi
        cmp array-wpo.out array-no-wpo.out
        cp "$here/test/fixtures/wpo-unboxed-length.ben" length.ben
        for mode in wpo no-wpo; do
            BENDER_WPO_UNBOXED=1 BENDER_WPO_UNBOXED_LENGTH=1 \
                BENDER_NATIVE_S1A=0 BENDER_NATIVE_S4=0 BENDER_NATIVE_LOOP_STRIP=0 \
                BENDER_NATIVE_SCALAR_STRIPS=0 BENDER_NATIVE_PRIVATE_CALLS=0 \
                "$prefix/bin/bender" build length.ben "--$mode" \
                --no-pgo --no-jit --no-incremental -o "length-$mode" >"length-$mode.log" 2>&1 ||
                { cat "length-$mode.log" >&2; exit 1; }
            "./length-$mode" scaled >"length-$mode.out"
        done
        grep -Fq '/* WPO guarded array length call */' length-wpo-native/native.c
        test -s length-no-wpo-native/native.c
        if grep -Fq '/* WPO guarded array length call */' length-no-wpo-native/native.c; then exit 1; fi
        cmp length-wpo.out length-no-wpo.out
        cat > pair-count.ben <<'EOF'
(defn count-two [x y] (length [x y]))
(print (count-two 11 23))
EOF
        BENDER_EXECUTOR_LEAF_MIN_CALLS=0 BENDER_WPO_AOT_MACHINE=1 BENDER_WPO_PAIR_COUNT=1 \
            "$prefix/bin/bender" build pair-count.ben --wpo --no-pgo --no-jit --no-incremental \
            -o pair-on >pair-on.log 2>&1 || { cat pair-on.log >&2; exit 1; }
        grep -Eq '^wpo-machine-pair-count [0-9]+ count-two return=3 length=2$' pair-on.log
        test "$(./pair-on)" = 2
        BENDER_WPO_PAIR_COUNT=1 "$prefix/bin/bender" --no-jit -e '
          (import ./tools/jit-executor-unit :as unit :exit true)
          (assert (= :unsupported-configuration ((unit/emit 1 identity) :reason)))'
        BENDER_WPO_ARRAY_TRANSFER=1 "$prefix/bin/bender" --no-jit -e '
          (import ./tools/loop-executor :as lx :exit true)
          (import ./tools/jit-executor-unit :as unit :exit true)
          (def d (disasm (fn [src dst]
            (def n (length dst)) (for i 0 n (put dst i (src i))) dst)))
          (assert (string/find "/* WPO array transfer */" (lx/emit 7 d)))
          (assert (= :unsupported-configuration ((unit/emit 1 identity) :reason)))'
        BENDER_WPO_JIT_COPY=1 "$prefix/bin/bender" --no-jit -e '
          (import ./tools/loop-executor :as lx :exit true)
          (def d (disasm (fn [src dst]
            (def n (length dst)) (for i 0 n (put dst i (src i))) dst)))
          (assert (string/find "bender_native_jit_copy(f,d,s,2)" (lx/emit 7 d)))'
        if grep -q '^#define BENDER_JIT_LOOP_PROBE 1' "$prefix/lib/bender/build/bender.h"; then
            cp "$here/test/fixtures/wpo-jit-copy.ben" copy.ben
            BENDER_WPO_JIT_COPY=1 "$prefix/bin/bender" build copy.ben --production \
                --no-pgo --no-incremental -o copy >copy.log 2>&1 || { cat copy.log >&2; exit 1; }
            grep -q '^wpo-jit-copy ' copy.log
            BENDER_NO_PROFILE=1 BENDER_JIT_LOOPS=1 BENDER_JIT_ARRAY_COPY=1 \
                BENDER_JIT_REPORT=1 ./copy warm >copy.out 2>copy.report
            grep -Eq '^direct-linked-copy: entries=[1-9][0-9]* iterations=[1-9][0-9]*$' copy.report
        fi
        cp "$here/test/wpo-pair-join-machine.ben" chain-test/join.ben
        "$prefix/bin/bender" --no-jit -e '(import ./chain-test/join :as j :exit true) (j/emit) nil'
        BENDER_WPO_PAIR_JOINS=1 "$prefix/bin/bender" --no-jit -e '
          (import ./tools/wpo/early-plan :as plan :exit true)
          (def artifact (plan/build
            "(fn [flag x y] (def p (if flag [(+ x 1) (* y 2)] [(- x 1) (* y 3)])) (- (get p 0) (get p 1)))"
            [] []))
          (assert (= :machine-c (get-in artifact [:guards :pair-joins :backend])) (artifact :reason))'
        BENDER_WPO_PAIR_JOINS=1 BENDER_WPO_JOIN_LENGTH=1 "$prefix/bin/bender" --no-jit -e '
          (import ./tools/wpo/early-plan :as plan :exit true)
          (def artifact (plan/build
            "(fn [flag x y] (def p (if flag [x y] [y x])) (+ (get p 0) (length p)))" [] []))
          (assert (= :machine-c (get-in artifact [:guards :pair-joins :backend])) (artifact :reason))
          (assert (= 1 (length (get-in artifact [:recovery 0 :lengths]))))'
        BENDER_WPO_UNBOXED_LENGTH=1 "$prefix/bin/bender" --no-jit -e '
          (import ./tools/native-unboxed-length :as leaf :exit true)
          (import ./tools/jit-executor-unit :as unit :exit true)
          (assert (= [:array :number] ((leaf/verify (disasm (fn [a x] (+ x (length a))))) :guards)))
          (assert (= :unsupported-configuration ((unit/emit 1 identity) :reason)))'
        BENDER_WPO_UNBOXED_LENGTH_CFG=1 "$prefix/bin/bender" --no-jit -e '
          (import ./tools/native-unboxed-length :as leaf :exit true)
          (import ./tools/jit-executor-unit :as unit :exit true)
          (def d (disasm (fn [flag a b] (length (if flag a b)))))
          (def plan ((leaf/candidate d) :length-plan))
          (assert (plan :cfg))
          (assert (= [:any :array :array] (plan :guards)))
          (assert (= :unsupported-configuration ((unit/emit 1 identity) :reason)))'
        BENDER_WPO_UNBOXED_LENGTH_LOOP=1 "$prefix/bin/bender" --no-jit -e '
          (import ./tools/jit-executor-unit :as unit :exit true)
          (assert (= :unsupported-configuration ((unit/emit 1 identity) :reason)))
          (os/setenv "BENDER_WPO_UNBOXED_LENGTH_CFG" "1")
          (import ./tools/native-unboxed-length :as leaf :exit true)
          (def d (disasm (fn [a] (var s 0) (for i 0 (length a) (+= s (in a i))) s)))
          (def body (leaf/candidate d))
          (def plan (body :length-plan))
          (assert (plan :loop))
          (assert (= [:array] (plan :guards)))
          (def code @"")
          ((body :emit) (fn [& xs] (buffer/push-string code #@xs "\n")) "helper" plan)
          (assert (string/find "if (!nx_ls_read(" code))'
        BENDER_WPO_UNBOXED_LENGTH_I32=0 BENDER_WPO_UNBOXED_LENGTH_WRITE=1 "$prefix/bin/bender" --no-jit -e '
          (import ./tools/jit-executor-unit :as unit :exit true)
          (assert (= :unsupported-configuration ((unit/emit 1 identity) :reason)))
          (os/setenv "BENDER_WPO_UNBOXED_LENGTH_CFG" "1")
          (os/setenv "BENDER_WPO_UNBOXED_LENGTH_LOOP" "1")
          (import ./tools/native-unboxed-length :as leaf :exit true)
          (def body (leaf/candidate (disasm (fn [a] (for i 0 (length a) (put a i i)) (length a)))))
          (def plan (body :length-plan))
          (assert (= 0 (plan :write-arg)))
          (def code @"")
          ((body :emit) (fn [& xs] (buffer/push-string code #@xs "\n")) "helper" plan)
          (assert (string/find "nx_ls_publish(original->data," code))
          (os/setenv "BENDER_WPO_UNBOXED_LENGTH_I32" "1")
          (def signed (leaf/candidate (body :d)))
          (assert (get-in signed [:length-plan :integer]))
          ((signed :emit) (fn [& xs] (buffer/push-string code #@xs "\n"))
                          "signed_helper" (signed :length-plan))
          (assert (string/find "nx_i32_publish(original->data," code))'
        BENDER_WPO_TEXT_LENGTH=1 "$prefix/bin/bender" --no-jit -e '
          (import ./tools/wpo/early-plan :as plan :exit true)
          (def artifact (plan/build "(fn [x] (+ x (length :abc)))" [] []))
          (assert (= :machine-c (get-in artifact [:guards :text-length :backend])) (artifact :reason))'
        BENDER_WPO_TEXT_LENGTH=1 BENDER_WPO_MACHINE_BRANCH_CALLS=1 "$prefix/bin/bender" --no-jit -e '
          (import ./tools/wpo/early-plan :as plan :exit true)
          (def artifact (plan/build `(fn [flag x y]
            (let [a (fn [u v] (+ u (* v (length :abc))))
                  b (fn [u v] (- u v))
                  r (if flag (a x y) (b x y))] r))` [] []))
          (assert (get-in artifact [:guards :branch-calls :selection :text-length]) (artifact :reason))'
        BENDER_WPO_JOIN_LENGTH=1 "$prefix/bin/bender" --no-jit -e '
          (import ./tools/jit-executor-unit :as unit :exit true)
          (assert (= :unsupported-configuration ((unit/emit 1 identity) :reason)))'
        cp "$here/test/wpo-chain-vm.ben" chain-test/emit.ben
        "$prefix/bin/bender" --no-jit chain-test/emit.ben chain.c > chain.flags
        cat > chain-main.c <<'EOF'
#include "chain.c"
int main(void) { return bender_ssa_chain_attach(NULL); }
EOF
        cc -std=c99 -O2 -fno-fast-math -ffp-contract=off -frounding-math -ftrapping-math \
            -Wframe-larger-than=2048 -Werror -I "$prefix/lib/bender/build" chain-main.c \
            "$prefix/lib/bender/build/libbender.a" -lm -ldl -lpthread -o chain-main
        ./chain-main
        rm tools
        test -s "$tools/wpo/spec-candidates.ben"
        cat > named.ben <<'EOF'
(import bender.clj.spec :as s)
(s/def :storage/vec (s/tvec :f64))
(s/def :storage/inputs (s/tuple :storage/vec int?))
(defn increment [v n]
  (var i 0)
  (while (< i n) (put v 0 (+ (in v 0) 1)) (++ i))
  (in v 0))
(s/fdef increment :args :storage/inputs :ret number?)
(print (increment (double-array 1) 1000))
EOF
        BENDER_WPO_SPEC_NAMES=1 BENDER_WPO_NOTES=1 BENDER_PATH="$prefix/lib/bender" \
            "$prefix/bin/bender" build named.ben --wpo --no-pgo --no-jit -o named \
            > named.log 2>&1 || { cat named.log >&2; exit 1; }
        grep -q 'wpo-spec candidate increment param=0 :f64-array' named.log
        test "$(./named)" = 1000
        test -s "$tools/native-loop-strip-index.ben"
        test -s "$tools/native-loop-strip-reuse.ben"
        test -s "$tools/native-loop-strip-induction.ben"
        cat > index.ben <<'EOF'
(defn bump! {:hint {:params [:f64-array :double :double]}} [v k n]
  (var i 0)
  (while (< i n) (put v k (+ (in v k) 1)) (++ i))
  (in v k))
(print (bump! (double-array 4) 2 1000))
EOF
        for mode in wpo no-wpo; do
            BENDER_WPO_VECTOR_INDEX=1 BENDER_WPO_TVEC_BOUNDS=0 \
                BENDER_WPO_VECTOR_REUSE=1 BENDER_WPO_INDUCTION=1 \
                BENDER_PATH="$prefix/lib/bender" "$prefix/bin/bender" build index.ben \
                "--$mode" --no-pgo --no-jit -o "index-$mode" > "index-$mode.log" 2>&1 || {
                cat "index-$mode.log" >&2; exit 1; }
            test "$(./index-$mode)" = 1000
            test -s "index-$mode-native/native.c"
        done
        grep -q 'tvec index dominated bounds' index-wpo-native/native.c
        if grep -q 'tvec index dominated bounds' index-no-wpo-native/native.c; then
            echo 'index proof unexpectedly enabled by --no-wpo' >&2
            exit 1
        fi
        cat > scan.ben <<'EOF'
(defn prefix [features threshold]
  (var i 0)
  (while (< (features i) threshold) (++ i))
  i)
(print (prefix @[-3 -1 0 2] 0))
EOF
        BENDER_NATIVE_EXECUTORS=1 BENDER_NATIVE_ARRAY_REGIONS=1 \
            "$prefix/bin/bender" --aot scan.ben --native --no-auto-pgo -o scan > scan.log 2>&1 || {
            cat scan.log >&2; exit 1; }
        test -s ./scan-native/native-array-scan-types.jdn
        test "$(./scan)" = 2
        ;;
esac
cd "$here"
echo "installed AOT tools regression passed"

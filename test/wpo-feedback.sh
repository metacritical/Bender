#!/bin/sh
# AI-authored AOT feedback interface and compatibility regression.
set -eu

root=$(mktemp -d "${BENDER_AOT_TEST_ROOT:-$PWD/build}/wpo-feedback.XXXXXXXX")
cleanup() {
    status=$?
    if [ "$status" -ne 0 ] || [ -n "${BENDER_AOT_TEST_ROOT:-}" ]; then
        echo "WPO feedback artifacts: $root" >&2
    else
        rm -rf "$root"
    fi
}
trap cleanup EXIT

bender="$PWD/build/bender"
tools="$PWD/tools"
mkdir -p "$root/toolchain/tools" "$root/cache"
ln -s "$PWD/build" "$root/toolchain/build"
ln -s "$PWD/src" "$root/toolchain/src"
for file in "$tools"/*; do
    [ "${file##*/}" = callgraph.ben ] || ln -s "$file" "$root/toolchain/tools/"
done

# Exercise the handoff independently of whichever budget policy is in
# callgraph. Forward everything except the validated profile argument to
# the real compiler, so every run is an actual linked AOT binary.
cat > "$root/toolchain/tools/callgraph.ben" <<'BEN'
(def args (dyn :args))
(def forward @[])
(var j 1)
(while (< j (length args))
  (if (= "--wpo-profile" (args j))
    (do
      (def data (parse (slurp (args (+ j 1)))))
      (assert (= 2 (data :version)))
      (assert (string? (get-in data [:provenance :workload])))
      (assert (= :auto-pgo (get-in data [:provenance :kind])))
      (printf "wpo-test input=%q" (get-in data [:provenance :argv]))
      (each row (data :rows)
        (assert (= (* 2 (length (get-in row [1 :words]))) (length (get-in row [1 :edges]))))
        (assert (not (empty? (get-in row [0 2]))))
        (printf "wpo-test calls=%d name=%s" (get-in row [1 :calls]) (get-in row [0 2])))
      (+= j 2))
    (do (array/push forward (args j)) (++ j))))
(def path (string (os/getenv "WPO_TEST_REAL_TOOLS") "/callgraph.ben"))
(def env (make-env))
(put env :args (tuple path #@forward))
(dofile path :env env :exit true)
BEN

export LC_ALL=C BENDER_WPO_PGO=1 BENDER_WPO_SCALAR=1 BENDER_WPO_BUDGET=1
export BENDER_NATIVE_EXECUTORS=1 BENDER_AUTO_PGO_MIN_CALLS=1
export BENDER_TOOLS="$root/toolchain/tools" WPO_TEST_REAL_TOOLS="$tools"
export XDG_CACHE_HOME="$root/cache" BENDER_JIT=off
unset BENDER_NO_PROFILE BENDER_AUTO_PGO BENDER_PROFILE BENDER_PROFILE_OUT
unset BENDER_NATIVE_FORCE_DEOPT

cd "$root"
cat > leaf.ben <<'BEN'
(def bias 3)
BEN
cat > dep.ben <<'BEN'
(import ./leaf)
(def bias leaf/bias)
BEN
cat > source.ben <<'BEN'
(import ./dep)
(defn alpha [x] (def pair @[x dep/bias]) (+ (get pair 0) (get pair 1)))
(defn beta [x] (def pair @[x dep/bias]) (+ (get pair 1) (get pair 0)))
# An assembled function may have an empty name even with a project source
# map. It must be omitted from the ranking handoff.
(def nameless (asm (assoc (disasm (fn [] 42)) :name "")))
(assert (= 42 (nameless)))
(var total 0)
(def train-a (= "A" (get (dyn :args) 1)))
(for i 0 101
  (set total (+ total (if train-a (alpha i) (beta i)))))
(print total)
BEN

build() {
    label=$1
    shift
    "$bender" --aot source.ben --native --no-jit -o app "$@" >"$label.log" 2>&1 </dev/null || {
        cat "$label.log" >&2
        exit 1
    }
}

compare() {
    label=$1
    workload=$2
    shift 2
    env BENDER_NO_PROFILE=1 "$bender" --no-jit source.ben "$workload" > expected
    env "$@" ./app "$workload" > actual
    cmp expected actual
    cp actual "$label.out"
}

no_evidence() {
    if grep -q '^wpo-test ' "$1.log"; then
        cat "$1.log" >&2
        exit 1
    fi
}

absent() {
    if grep -q "$1" "$2"; then
        cat "$2" >&2
        exit 1
    fi
}

# Start with a genuinely trained binary. Gate replays run without
# collection; the installed binary itself must still collect workload A.
build initial --pgo B
grep -q 'pgo parity ok' initial.log
no_evidence initial
compare disabled-run B BENDER_NO_PROFILE=1
if find cache -name 'wpo-*.jdn' | grep -q .; then
    echo "collection occurred during parity replay or BENDER_NO_PROFILE=1" >&2
    exit 1
fi
compare train-a A
build after-a
grep -q 'pgo parity ok' after-a.log
grep -q 'WPO feedback accepted' after-a.log
grep -q '^wpo-test calls=101 name=alpha$' after-a.log
absent '^wpo-test calls=.* name=beta$' after-a.log

compare train-b B
build after-b
grep -q 'pgo parity ok' after-b.log
grep -q 'WPO feedback accepted' after-b.log
grep -q '^wpo-test calls=101 name=beta$' after-b.log
absent '^wpo-test calls=.* name=alpha$' after-b.log
compare reverse A BENDER_NO_PROFILE=1
compare forced B BENDER_NO_PROFILE=1 BENDER_NATIVE_FORCE_DEOPT=1
cmp train-a.out train-b.out

# Same output and unchanged call identities: changes in transitive
# dependencies, source content, compiler executable or codegen still reject.
cp -p leaf.ben leaf.original
printf '(def bias 4)\n' > leaf.ben
touch -r leaf.original leaf.ben
build stale-dep
grep -q 'WPO feedback rejected .*stale source, dependencies, compiler or options' stale-dep.log
no_evidence stale-dep
mv leaf.original leaf.ben
cp source.ben source.original
sed 's/(for i 0 101/(for i 0 102/' source.original > source.ben
build stale-source
grep -q 'WPO feedback rejected .*stale source, dependencies, compiler or options' stale-source.log
no_evidence stale-source
mv source.original source.ben
(export BENDER_CODEGEN_TYPED_NUM=0; build stale-option)
grep -q 'WPO feedback rejected .*stale source, dependencies, compiler or options' stale-option.log
no_evidence stale-option
printf '#!/bin/sh\nexec "%s" "$@"\n' "$(command -v "${CC:-cc}")" > different-cc
chmod +x different-cc
(export CC="$PWD/different-cc"; build stale-compiler)
grep -q 'WPO feedback rejected .*stale source, dependencies, compiler or options' stale-compiler.log
no_evidence stale-compiler

build disabled --no-auto-pgo
no_evidence disabled
absent 'WPO feedback' disabled.log
compare disabled-binary A
[ "$(find cache -name 'wpo-*.jdn' | wc -l)" -eq 2 ]
(export BENDER_WPO_PGO=0; build disabled-switch)
no_evidence disabled-switch
absent 'WPO feedback' disabled-switch.log

cat > duplicate.ben <<'BEN'
(def path (get (dyn :args) 1))
(def rows (parse (slurp path)))
(spit path (string/format "%j\n" @[#@rows #@rows]))
BEN
for profile in "$XDG_CACHE_HOME"/bender/pgo/wpo-*.jdn; do
    BENDER_NO_PROFILE=1 "$bender" duplicate.ben "$profile"
done
build ambiguous
grep -q 'WPO feedback omitting .* ambiguous profile identities' ambiguous.log
no_evidence ambiguous

for profile in "$XDG_CACHE_HOME"/bender/pgo/wpo-*.jdn; do
    printf '\n@[1 2 3]\n' >> "$profile"
done
build malformed
grep -q 'WPO feedback rejected .*expected one JDN value' malformed.log
no_evidence malformed

echo 'WPO feedback: trained A → B, stale inputs, disabled paths, ambiguous and malformed data verified'

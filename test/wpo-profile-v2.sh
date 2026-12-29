#!/bin/sh
# AI-authored WPO training and held-out parity, separate from timing.
set -eu
root=$(mktemp -d "$PWD/build/wpo-profile-v2.XXXXXXXX")
bender=$PWD/build/bender
src=$PWD/test/fixtures/wpo-profile-v2.ben
export XDG_CACHE_HOME="$root/cache" BENDER_JIT=off BENDER_AUTO_PGO_MIN_CALLS=1
export BENDER_NATIVE_CONT_STATIC=0 BENDER_WPO_INCREMENTAL=0
unset BENDER_NO_PROFILE BENDER_AUTO_PGO BENDER_PROFILE BENDER_PROFILE_OUT
unset BENDER_NATIVE_FORCE_DEOPT BENDER_NATIVE_NO_CONTINUATION BENDER_WPO_TRAIN_VM
cd "$root"
trap 'if [ "$?" -eq 0 ]; then rm -rf "$root"; else echo "inspect $root" >&2; fi' EXIT
build() {
    "$bender" build "$src" --production --no-jit -o app "$@" </dev/null
}
build >cold.log 2>&1
if grep -q 'WPO branch' app-native/native.c; then exit 1; fi
for flush in 0 1; do
    BENDER_WPO_TRAIN_VM=1 BENDER_PROFILE_WEAK_FUNC=1 BENDER_PROFILE_DEF_FLUSH="$flush" \
        ./app reuse >reuse.out
    grep -qx 'WPO FuncDef reuse passed' reuse.out
done
cat > check-calls.ben <<'BEN'
(def dir (string (os/getenv "XDG_CACHE_HOME") "/bender/pgo"))
(def profiles (sort (filter |(and (string/has-prefix? "wpo-" $)
                                  (string/has-suffix? ".jdn" $)) (os/dir dir))))
(def rows (parse (slurp (string dir "/" (last profiles)))))
(def info ((find |(= "accumulate" (get-in $ [0 2])) rows) 1))
(assert (= (keyword (get (dyn :args) 1)) (info :wpo-training)))
(assert (nil? (info :sampled)))
(def edge (find |(and (indexed? $) (= "adjust" ($ 0))) (info :calledges)))
(assert (deep= @["adjust" 1999 0] edge) (string "unexpected call edge: " (describe edge)))
BEN
for n in 1999 1; do
    BENDER_NO_PROFILE=1 "$bender" --no-jit "$src" "$n" >"$n.expected"
    BENDER_WPO_TRAIN_VM=1 ./app "$n" >actual
    cmp "$n.expected" actual
    if [ "$n" = 1999 ]; then "$bender" check-calls.ben vm; fi
    (export BENDER_WPO_TRAIN_VM=1; build) >"$n.log" 2>&1
    grep 'wpo-profile .*accepted=[1-9]' "$n.log"
    grep '^wpo-branch ' "$n.log"
    grep 'WPO branch' app-native/native.c >"$n.branches"
    if [ "$n" = 1999 ]; then
        grep ' adjust 1999$' app-native/native-continuations.txt
    fi
    for held in 1 847 1999; do
        BENDER_NO_PROFILE=1 "$bender" --no-jit "$src" "$held" >oracle
        BENDER_NO_PROFILE=1 ./app "$held" >actual
        cmp oracle actual
        BENDER_NO_PROFILE=1 BENDER_NATIVE_FORCE_DEOPT=1 ./app "$held" >actual
        cmp oracle actual
    done
    if [ "$n" = 1999 ]; then
        # Descriptor installation alone is not a native continuation.
        BENDER_NATIVE_NO_CONTINUATION=1 ./app 1999 >actual
        cmp 1999.expected actual
        "$bender" check-calls.ben mixed
        build >mixed.log 2>&1
        grep -q 'wpo-profile .*accepted=[1-9]' mixed.log
        if grep -q 'WPO branch' app-native/native.c; then exit 1; fi
    fi
done
if cmp -s 1999.branches 1.branches; then echo 'branch did not flip' >&2; exit 1; fi
for profile in "$XDG_CACHE_HOME"/bender/pgo/wpo-*.jdn; do
    printf ' ' >>"$profile"
done
build >mismatch.log 2>&1
grep -q 'profile and workload checksum mismatch' mismatch.log
if grep -q 'WPO branch' app-native/native.c; then exit 1; fi
build --no-pgo >disabled.log 2>&1
if grep -q 'WPO branch' app-native/native.c; then exit 1; fi
echo 'WPO v2: branch reversal, continuation, held-out and disabled parity passed'

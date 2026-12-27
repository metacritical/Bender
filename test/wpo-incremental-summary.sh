#!/bin/sh
# AI-authored Phase 9A regression. From the checkout root, with a built
# Bender and /usr/bin/openssl: BENDER="$PWD/build/bender" sh test/wpo-incremental-summary.sh
set -eu

repo=$PWD
bender=${BENDER:-$repo/build/bender}
root=$(mktemp -d "${TMPDIR:-/tmp}/wpo-incremental-summary.XXXXXXXX")
trap 'rm -rf "$root"' EXIT
export XDG_CACHE_HOME="$root/cache" BENDER_NO_PROFILE=1 LC_ALL=C
unset BENDER_CODEGEN_LEGACY BENDER_CODEGEN_COALESCE BENDER_CODEGEN_SUPEROPS BENDER_CODEGEN_TYPED_NUM

fail() {
    echo "incremental summary: $*" >&2
    cat "$root/"*.err >&2
    exit 1
}

write_shared() {
    printf '(defn shared {:hint {:params [:long] :returns :long}} [x] (+ x %s))\n' "$1" \
        > "$root/shared.ben"
}

write_main() {
    cat > "$root/main.ben" <<EOF
(import ./shared)
(defn client [x] (shared/shared x))
(defn other [x] (- x $1))
(var base 9)
(defn opaque [x] (+ x base))
(print (client 2) " " (other $2) " " (opaque 2))
EOF
}

run() {
    mode=$1 name=$2
    shift 2
    mkdir "$root/gen"
    BENDER_WPO_INCREMENTAL="$mode" "$bender" tools/callgraph.ben "$root/main.ben" \
        --emit-native-lib "$root/gen" "$@" > "$root/$name.out" 2> "$root/$name.err" \
        || fail "$name failed"
    mv "$root/gen" "$root/$name.gen"
}

stat() {
    sed -n "s/^wpo-incremental-summary .* $2=\([0-9][0-9]*\).*/\1/p; \
        s/^wpo-incremental-summary $2=\([0-9][0-9]*\).*/\1/p" "$root/$1.err"
}

count() {
    actual=$(stat "$1" "$2")
    [ "$actual" = "$3" ] || fail "$1: wanted $2=$3, got '$actual'"
}

compare() {
    cmp "$root/$1.out" "$root/$2.out" || fail "$1 and $2 produced different inference"
    diff -r "$root/$1.gen" "$root/$2.gen" || fail "$1 and $2 emitted different artifacts"
}

write_shared 98765
write_main 99.5 2
run 0 clean
[ ! -e "$XDG_CACHE_HOME" ] || fail "disabled run created a cache"
[ -z "$(stat clean hits)" ] || fail "disabled run reported cache activity"
run 1 cold
run 1 warm
rounds=$(awk '/^rets / { print $6 }' "$root/cold.out")
[ "$rounds" -ge 2 ] || fail "expected multiple fixed-point rounds"
scans=$((3 * rounds))
count cold hits 0
count cold misses "$scans"
count warm hits "$scans"
count warm misses 0
count warm declined "$((4 * rounds))"
[ "$(stat warm avoided-insns)" -gt 0 ] || fail "warm run avoided no inference work"
[ "$(stat cold scanned-insns)" -eq "$(( $(stat warm scanned-insns) + $(stat warm avoided-insns) ))" ] \
    || fail "warm work counts disagree with cold"
compare clean cold
compare clean warm

# Same instructions, name and line; only the literal pool changes.
write_main 99.75 2
run 1 leaf-edit
count leaf-edit misses "$rounds"
count leaf-edit hits "$((2 * rounds))"
run 0 leaf-clean
compare leaf-clean leaf-edit

# The callee remains fixed :long -> :long. Its code changes, so both it
# and its dependent client miss. The unrelated leaf must still hit.
write_shared 98766
run 1 shared-edit
count shared-edit misses "$((2 * rounds))"
count shared-edit hits "$rounds"
run 0 shared-clean
compare shared-clean shared-edit

# The leaf's bytecode stays identical, but its live call-site input widens.
write_main 99.75 2.5
run 1 param-edit
count param-edit misses "$rounds"
count param-edit hits "$((2 * rounds))"
run 0 param-clean
compare param-clean param-edit

run 1 policy --int-policy promote
count policy hits 0
run 0 policy-clean --int-policy promote
compare policy-clean policy
(export BENDER_CODEGEN_SUPEROPS=0; run 1 codegen; run 0 codegen-clean)
count codegen hits 0
compare codegen-clean codegen

profile="$root/profile.jdn"
# Line 3 is other's definition, codegen generation 3 under the default VM.
write_profile() {
    printf '@[ [["%s" 3 "other"] @{ :calls %s :params [[:double]] :mins [0] :codegen 3}] ]\n' \
        "$root/main.ben" "$1" > "$profile"
}
write_profile 1
run 1 profile-first --profile "$profile"
count profile-first hits 0
grep -q '^profile-seed other 0 double ' "$root/profile-first.out"
run 1 profile-warm --profile "$profile"
count profile-warm hits "$scans"
write_profile 2
run 1 profile-edit --profile "$profile"
count profile-edit misses "$rounds"
count profile-edit hits "$((2 * rounds))"
run 0 profile-clean --profile "$profile"
compare profile-clean profile-edit
printf '%s\n' 'not-a-profile' > "$profile"
if BENDER_WPO_INCREMENTAL=1 "$bender" tools/callgraph.ben "$root/main.ben" \
    --profile "$profile" > "$root/invalid.out" 2> "$root/invalid.err"; then
    fail "malformed user profile did not fail"
fi
grep -q 'invalid PGO profile' "$root/invalid.err"

# Corrupt every summary batch, then confirm misses and subsequent repair.
for batch in "$XDG_CACHE_HOME"/bender/incremental-v*/inference-summary-*.bin; do
    printf 'broken' > "$batch"
done
run 1 damaged
count damaged hits 0
count damaged misses "$scans"
compare param-clean damaged
run 1 repaired
count repaired hits "$scans"
compare param-clean repaired

# The shared cache also scopes entries by the selected compiler executable.
original_bender=$bender
cp "$bender" "$root/other-bender"
bender="$root/other-bender"
run 1 changed-compiler
count changed-compiler hits 0
count changed-compiler misses "$scans"
compare param-clean changed-compiler
bender=$original_bender
run 0 populated-disabled
[ -z "$(stat populated-disabled hits)" ] || fail "disabled run read the warm cache"
compare param-clean populated-disabled

# Both definitions are retained, so their formerly usable name is now
# ambiguous. Even the first unchanged body must not consume its old entry.
cat > "$root/main.ben" <<'EOF'
(import ./shared)
(defn client [x] (shared/shared x))
(defn other [x] (- x 99.75))
(print (other 2.5))
(defn other [x] (+ x 25.5))
(print (client 2) " " (other 2))
EOF
run 1 ambiguous
grep -q '^ambiguous .* other$' "$root/ambiguous.out"
count ambiguous hits "$((2 * rounds))"
count ambiguous misses 0
count ambiguous declined "$((5 * rounds))"
run 0 ambiguous-clean
compare ambiguous-clean ambiguous

echo "incremental summary checks passed"

#!/bin/sh
# AI-authored: refusal must precede compilation, evaluation and publication.
set -eu
root=$(mktemp -d "$PWD/build/sealed-aot.XXXXXXXX")
trap 'rm -rf "$root"' EXIT
export BENDER_NO_PROFILE=1 XDG_CACHE_HOME="$root/cache"
unset BENDER_AOT_PARTITIONS BENDER_WPO_INCREMENTAL
src="$root/main.ben"
printf 'previous executable\n' > "$root/app"
cp "$root/app" "$root/previous"
refuse() {
    if ./build/bender --aot "$src" --closed-world -o "$root/app" "$@" >"$root/log" 2>&1; then
        echo "unexpected seal acceptance: $*" >&2
        exit 1
    fi
    grep -q -- '--closed-world' "$root/log" || { cat "$root/log"; exit 1; }
    cmp "$root/app" "$root/previous"
    test ! -e "$root/evaluated"
    test ! -e "$root/app.c"
}
cat > "$src" <<'BEN'
(defn sealed-sum [n] (var acc 0) (for i 0 n (+= acc i)) acc)
(print (sealed-sum 1000))
BEN
./build/bender --aot "$src" --native --no-auto-pgo --closed-world -o "$root/valid" \
    >"$root/log" 2>&1 || { cat "$root/log"; exit 1; }
grep -q 'closed-world manifest' "$root/log"
./build/bender --no-jit "$src" > "$root/vm"
"$root/valid" > "$root/native"
BENDER_NATIVE_FORCE_DEOPT=1 "$root/valid" > "$root/forced"
cmp "$root/vm" "$root/native"
cmp "$root/vm" "$root/forced"
refuse --no-auto-pgo
refuse --native
refuse --native --no-auto-pgo --include "$src"
refuse --native --no-auto-pgo --externs "$src"
refuse --native --no-auto-pgo -x "$src"
refuse --native --no-auto-pgo --ldflags -lm
refuse --native --no-auto-pgo --dce
(export BENDER_WPO_INCREMENTAL=1; refuse --native --no-auto-pgo)
(export BENDER_AOT_PARTITIONS=2; refuse --native --no-auto-pgo)
# Simulate an editor replacing the input immediately after verification.
# The analyzer and image generator must still use the admitted bytes.
cp -R tools "$root/tools"
ln -s "$PWD/build" "$root/build"
ln -s "$PWD/src" "$root/src"
{
    printf '%s\n' '(spit (os/getenv "SEALED_EDIT") "(print 12345)\n")'
    cat tools/callgraph.ben
} > "$root/tools/callgraph.ben"
SEALED_EDIT="$src" BENDER_TOOLS="$root/tools" ./build/bender --aot "$src" \
    --native --no-auto-pgo --closed-world -o "$root/snapshot" \
    >"$root/log" 2>&1 || { cat "$root/log"; exit 1; }
grep -Fxq '(print 12345)' "$src"
"$root/snapshot" > "$root/snapshot.out"
cmp "$root/vm" "$root/snapshot.out"
printf '(spit "%s/evaluated" "side effect")\n' "$root" > "$root/side.ben"
printf '(import ./side)\n(print 1)\n' > "$src"
refuse --native --no-auto-pgo
grep -q -- '--closed-world refused:' "$root/log"
printf '(defmacro unsafe [] (spit "%s/evaluated" "macro"))\n(unsafe)\n' "$root" > "$src"
refuse --native --no-auto-pgo
grep -q -- '--closed-world refused:' "$root/log"
echo "Sealed AOT: rejected unsupported inputs without evaluating or publishing"

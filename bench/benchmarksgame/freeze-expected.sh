#!/bin/bash
# AI-authored: regenerate and cross-check source/SBCL performance oracles.
set -euo pipefail
if [[ ${1:-} != '' && ${1:-} != --verify ]] || (( $# > 1 )); then
  echo "usage: $0 [--verify]" >&2; exit 2
fi
mode=${1:-freeze}
dir=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$dir/../.." && pwd)
bender="$root/build/bender"
sbcl=${SBCL:-/opt/homebrew/bin/sbcl}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/bg-freeze.XXXXXX")
echo "Temporary outputs: $tmp" >&2
while IFS='=' read -r key _; do
  case "$key" in BENDER_*|DYLD_*|SBCL_*) unset "$key";; esac
done < <(env)
export LC_ALL=C BENDER_NO_PROFILE=1
hash() { shasum -a 256 "$1" | awk '{print $1}'; }
store() {
  local generated=$1 target=$2
  if [[ $mode == --verify ]]; then
    cmp "$generated" "$target" || { echo "FAIL: $target" >&2; exit 1; }
  else
    cp "$generated" "$target"
  fi
}
"$bender" "$dir/fasta.ben" 400000 > "$tmp/input.fa"
# The 4 MB input is regenerated (gitignored); only its hash is committed.
hash "$tmp/input.fa" > "$tmp/input.hash"
store "$tmp/input.hash" "$dir/expected/perf/input.400000.fa.sha256"
cp "$tmp/input.fa" "$dir/expected/input.400000.fa"
for spec in fasta:700000 binary-trees:16 mandelbrot:1600 revcomp:400000 k-nucleotide:400000 regex-redux:400000 nbody:5000000 spectralnorm:5500 fannkuch:10; do
  name=${spec%:*}; n=${spec#*:}
  "$sbcl" --noinform --no-userinit --no-sysinit --non-interactive --eval \
    "(multiple-value-bind (out warnings failure) (compile-file \"$dir/sbcl/$name.lisp\" :output-file \"$tmp/$name.fasl\") (declare (ignore out warnings)) (when failure (sb-ext:exit :code 1)))" > "$tmp/compile.log"
  case "$name" in
    revcomp|k-nucleotide|regex-redux)
      "$bender" "$dir/$name.ben" < "$tmp/input.fa" > "$tmp/bender.out"
      "$sbcl" --noinform --no-sysinit --no-userinit --non-interactive --load "$tmp/$name.fasl" --eval '(cl-user::game-main)' < "$tmp/input.fa" > "$tmp/sbcl.out" ;;
    *)
      "$bender" "$dir/$name.ben" "$n" > "$tmp/bender.out"
      "$sbcl" --noinform --no-sysinit --no-userinit --non-interactive --load "$tmp/$name.fasl" --eval "(cl-user::game-main $n)" > "$tmp/sbcl.out" ;;
  esac
  cmp "$tmp/bender.out" "$tmp/sbcl.out" || { echo "FAIL: $name Bender/SBCL mismatch; refusing to freeze" >&2; exit 1; }
  size=$(wc -c < "$tmp/bender.out" | tr -d ' ')
  if (( size > 1000000 )); then
    hash "$tmp/bender.out" > "$tmp/hash"
    store "$tmp/hash" "$dir/expected/perf/$name.$n.sha256"
  else
    store "$tmp/bender.out" "$dir/expected/perf/$name.$n.out"
  fi
  echo "OK $name $n $size $(hash "$tmp/bender.out")"
done

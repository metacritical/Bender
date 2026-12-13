#!/bin/bash
# AI-authored. Compares each extended benchmark's current (imperative) Bender
# source with its <name>-idiomatic.ben Clojure-style port: prints instructions
# retired + max RSS for native AOT and the interpreter (task I1).
# Usage: idiomatic-compare.sh REPO_ROOT [bench|check] [name...]
# Correctness (byte-identical or manifest cmp rule) is checked separately
# against expected/ files; see docs/internals/idiomatic-gap.md.
repo=${1:?repo root}; size=${2:-bench}; shift 2 2>/dev/null
names=${*:-binarytrees merkletrees nbody spectral-norm fannkuch-redux nsieve lru coro-prime-sieve json-serde sha256 opensimplex}
ext=$repo/bench/micro/extended
tmp=${TMPDIR:-/tmp}/idiomatic-compare.$$; mkdir -p "$tmp"
args_for() { case "$1:$2" in
  binarytrees:check|merkletrees:check) echo 10;; binarytrees:bench|merkletrees:bench) echo 16;;
  lru:check) echo "100 10000";; lru:bench) echo "1000 10000000";;
  nbody:check) echo 1000;; nbody:bench) echo 8000000;;
  spectral-norm:check) echo 100;; spectral-norm:bench) echo 2800;;
  fannkuch-redux:check) echo 7;; fannkuch-redux:bench) echo 10;;
  nsieve:check) echo 4;; nsieve:bench) echo 12;;
  coro-prime-sieve:check) echo 100;; coro-prime-sieve:bench) echo 1500;;
  json-serde:check) echo "sample 10";; json-serde:bench) echo "sample 10000";;
  sha256:check) echo 2;; sha256:bench) echo 400;;
  opensimplex:check) echo 1;; opensimplex:bench) echo 16;; esac; }
for n in $names; do
  a=$(args_for "$n" "$size")
  case $n in json-serde|sha256) wd=$ext/$n/data;; *) wd=$ext/$n;; esac
  for v in "$n" "$n-idiomatic"; do
    src=$ext/$n/bender/$v.ben
    /usr/bin/env -C "$repo" BENDER_TOOLS="$repo/tools" ./build/bender --aot "$src" --native --no-auto-pgo --no-jit -o "$tmp/$v" >/dev/null 2>&1
    for mode in native interp; do
      if [ $mode = native ]; then cmd="$tmp/$v $a"; else cmd="$repo/build/bender $src $a"; fi
      m=$(/usr/bin/env -C "$wd" BENDER_NO_PROFILE=1 BENDER_LANES=0 BENDER_NUM_THREADS=1 BENDER_JIT=off /usr/bin/time -l $cmd 2>&1 >/dev/null | grep -E 'instructions retired|maximum resident' | awk '{k=($2=="instructions")?"insns":"rss"; printf "%s=%s ",k,$1}')
      echo "$v $mode $a: $m"
    done
  done
done
rm -rf "$tmp"

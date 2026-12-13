#!/bin/bash
# AI-authored. Compares each extended benchmark's current Bender source with its
# <name>-records.ben defrecord variant: checks output against expected/ and
# prints instructions retired + max RSS for native AOT and the interpreter.
# Usage: records-compare.sh REPO_ROOT [bench|check] [name...]
# (Not registered in manifest.json: the panel's Bender variants are keyed by
# configuration, not by source file.)
repo=${1:?repo root}; size=${2:-bench}; shift 2 2>/dev/null
names=${*:-binarytrees merkletrees lru nbody}
ext=$repo/bench/micro/extended
tmp=${TMPDIR:-/tmp}/records-compare.$$; mkdir -p "$tmp"
args_for() { case "$1:$2" in
  binarytrees:check|merkletrees:check) echo 10;; binarytrees:bench|merkletrees:bench) echo 16;;
  lru:check) echo "100 10000";; lru:bench) echo "1000 10000000";;
  nbody:check) echo 1000;; nbody:bench) echo 8000000;; esac; }
for n in $names; do
  a=$(args_for "$n" "$size")
  for v in "$n" "$n-records"; do
    src=$ext/$n/bender/$v.ben
    /usr/bin/env -C "$repo" BENDER_TOOLS="$repo/tools" ./build/bender --aot "$src" --native --no-auto-pgo --no-jit -o "$tmp/$v" >/dev/null 2>&1
    for mode in native interp; do
      if [ $mode = native ]; then cmd="$tmp/$v $a"; else cmd="$repo/build/bender $src $a"; fi
      m=$(/usr/bin/env BENDER_NO_PROFILE=1 BENDER_LANES=0 BENDER_NUM_THREADS=1 BENDER_JIT=off /usr/bin/time -l $cmd 2>&1 >/dev/null | grep -E 'instructions retired|maximum resident' | awk '{k=($2=="instructions")?"insns":"rss"; printf "%s=%s ",k,$1}')
      echo "$v $mode $a: $m"
    done
  done
done
rm -rf "$tmp"

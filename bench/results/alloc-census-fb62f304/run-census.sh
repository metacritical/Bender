#!/bin/sh
# Allocation census runner (see README.md). Usage, from a worktree that has
# tools/alloc-census-general.patch applied and was built with
#   make -j12 CFLAGS="-O2 -g -DBENDER_ALLOC_CENSUS"
#   sh bench/results/alloc-census-fb62f304/run-census.sh OUTDIR
# Each process writes OUTDIR/<workload>/census.tsv.<pid> at exit.
# TTFX_DIR defaults to ../ML/ttfx/janet-port next to this repository.
set -u
OUT=${1:?outdir}
ROOT=$(pwd)
B="$ROOT/build/bender"
HERE="$ROOT/bench/results/alloc-census-fb62f304"
TTFX_DIR=${TTFX_DIR:-$ROOT/../ML/ttfx/janet-port}
export BENDER_NO_PROFILE=1 BENDER_ALLOC_CENSUS=1
mkdir -p "$OUT"

run() { # name, then command
  name=$1; shift
  mkdir -p "$OUT/$name"
  t0=$(date +%s)
  BENDER_ALLOC_CENSUS_OUT="$OUT/$name/census.tsv" "$@" > "$OUT/$name/stdout.txt" 2> "$OUT/$name/stderr.txt"
  echo "$name exit=$? wall_s=$(( $(date +%s) - t0 ))" | tee -a "$OUT/runs.txt"
}

# (a) representative make-test subset (one process per suite; child
# processes the suites spawn dump their own files into the same dir).
SUITES="array boot buffer compile corelib destructure ev fiber-capture gc-stress lazy marsh math multimethod parse peg pp proc specials string struct table tuple value vm"
for s in $SUITES; do
  run "tests" "$B" "test/suite-$s.ben"
done

# (b) ttfx CLI frame loop (22x78 bench text), decrypt and scattered.
TEXT=$(i=0; while [ $i -lt 22 ]; do echo "The quick brown fox jumps over the lazy dog, again and again and again ok"; i=$((i+1)); done)
for eff in decrypt scattered; do
  mkdir -p "$OUT/ttfx-$eff"
  ( cd "$TTFX_DIR" && echo "$TEXT" | BENDER_ALLOC_CENSUS_OUT="$OUT/ttfx-$eff/census.tsv" \
      "$B" bin/ttfx-cli.ben --seed 42 --bench "$eff" > /dev/null 2> "$OUT/ttfx-$eff/stderr.txt" )
  echo "ttfx-$eff exit=$? $(tail -1 "$OUT/ttfx-$eff/stderr.txt")" | tee -a "$OUT/runs.txt"
done

# (c) string/format-heavy.
run "strings" "$B" "$HERE/workloads/strings.ben" 20000

# (d) wave at 100K, single VM and four lanes.
BENDER_LANES=0 run "wave100k-lanes0" "$B" bench/cross-runtime/wave.ben 100000
BENDER_LANES=4 run "wave100k-lanes4" "$B" bench/cross-runtime/wave.ben 100000

# (e) compile-heavy: boot.ben compiled and run into fresh envs.
run "compile-boot" "$B" "$HERE/workloads/compile-boot.ben" 20

#!/bin/sh
# AI-authored exact performance-size oracle gate, no timing acceptance.
set -eu
b=${1:-./build/bender}
out=$(mktemp -d "${TMPDIR:-/tmp}/tvec-perf-oracles.XXXXXXXX")
dir=bench/benchmarksgame
"$b" "$dir/fasta.ben" 400000 > "$out/input.fa"
shasum -a 256 "$out/input.fa" | awk '{print $1}' > "$out/input.hash"
cmp "$out/input.hash" "$dir/expected/perf/input.400000.fa.sha256"
for spec in fasta:700000 binary-trees:16 mandelbrot:1600 revcomp:400000 k-nucleotide:400000 regex-redux:400000 nbody:5000000 spectralnorm:5500 fannkuch:10; do
  name=${spec%:*}; n=${spec#*:}
  case "$name" in
    revcomp|k-nucleotide|regex-redux) "$b" "$dir/$name.ben" < "$out/input.fa" > "$out/$name.out";;
    *) "$b" "$dir/$name.ben" "$n" > "$out/$name.out";;
  esac
  target="$dir/expected/perf/$name.$n"
  if test -f "$target.sha256"; then
    shasum -a 256 "$out/$name.out" | awk '{print $1}' > "$out/$name.hash"
    cmp "$out/$name.hash" "$target.sha256"
  else cmp "$out/$name.out" "$target.out"; fi
  echo "PASS $name $n exact"
done
echo "Artifacts $out"

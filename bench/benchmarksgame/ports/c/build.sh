#!/bin/sh
# AI-authored; build C11 ports, with optional CFLAGS for comparing optimization levels.
set -eu
out=${1:-/private/tmp/bg-c-ports}
mkdir -p "$out"
dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
for name in binary-trees fannkuch fasta k-nucleotide mandelbrot nbody regex-redux revcomp spectralnorm; do
  ${CC:-cc} ${CFLAGS:--O2} -std=c11 "$dir/$name.c" -o "$out/$name" -lm
done

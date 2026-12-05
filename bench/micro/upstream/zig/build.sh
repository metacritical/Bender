#!/bin/sh
# AI-authored build script for the Zig translation of the JuliaLang microbenchmarks.
# Requires zig 0.17+ and an LP64 OpenBLAS (Homebrew `openblas` by default).
# Usage: bench/micro/upstream/zig/build.sh [outdir]   (binary: <outdir>/zig-perf)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out=${1:-${TMPDIR:-/tmp}/bender-micro-zig}
blas=${OPENBLAS_PREFIX:-$(brew --prefix openblas 2>/dev/null || echo /usr/local)}
mkdir -p "$out"
zig build-exe "$here/perf.zig" -OReleaseFast -lc -L"$blas/lib" -lopenblas \
  -femit-bin="$out/zig-perf"
echo "$out/zig-perf"

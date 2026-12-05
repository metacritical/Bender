#!/bin/sh
# AI-authored build script for the Haxe (HashLink HL/C) port of the JuliaLang
# microbenchmarks. Haxe -> C (HL/C) -> clang with the same flags Bender uses for
# its AOT images, so the two compilers' generated C can be compared directly.
# Requires: haxe 4.x, HashLink (headers + libhl), clang.
# Usage: bench/micro/upstream/haxe/build.sh [outdir]   (binary: <outdir>/haxe-perf)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out=${1:-${TMPDIR:-/tmp}/bender-micro-haxe}
prefix=${HASHLINK_PREFIX:-$(brew --prefix 2>/dev/null || echo /usr/local)}
mkdir -p "$out/c"
# haxelib may print a "setup" notice and "Build failed" after the C files are
# generated; the generated C is complete, so only the C compile is authoritative.
haxe --cwd "$here" -cp . -main Perf -hl "$out/c/perf.c" || true
test -f "$out/c/perf.c"
clang -std=c11 -O2 -fno-fast-math -ffp-contract=off -I"$out/c" -I"$prefix/include" \
  "$out/c/perf.c" -L"$prefix/lib" -lhl -lm -o "$out/haxe-perf"
echo "$out/haxe-perf"

#!/bin/sh
# AI-authored opt-in dependency build. Never run by Bender's default build.
# The pin has libtcc's one-argument relocation API and uses RX (not RWX)
# for .text on Darwin. No SDK headers are used by runtime-generated units.
set -eu
test "$(uname -sm)" = "Darwin arm64" || { echo "TinyCC JIT recipe requires arm64 macOS" >&2; exit 1; }
test "$#" = 1 || { echo "usage: sh tools/build-jit-tinycc.sh NEW_DIRECTORY" >&2; exit 2; }
mkdir "$1"
root=$(cd "$1" && pwd -P)
git clone --no-checkout https://github.com/TinyCC/tinycc.git "$root/src"
git -C "$root/src" checkout --detach 79ba990875c3c316f8cd06672896063e38f40887
cd "$root/src"
./configure --enable-static --cc=/usr/bin/clang
make -j4 libtcc.a
printf 'Use --jit=tinycc --jit-tcc-lib "%s/libtcc.a"\n' "$root/src"

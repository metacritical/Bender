#!/bin/sh
set -eu
out=${1:-/private/tmp/bg-rust-ports}
mkdir -p "$out"
dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
for src in "$dir"/*.rs; do name=$(basename "$src" .rs); /opt/homebrew/bin/rustc -C opt-level=3 -C target-cpu=native "$src" -o "$out/$name"; done

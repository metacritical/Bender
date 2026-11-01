#!/bin/sh
# Rebuild the stage-0 compiler from source and record its checksum.
#
# Run from anywhere; paths are resolved relative to this script. The
# resulting binary is the frozen seed for the self-hosting effort.
set -eu
cd "$(dirname "$0")/.."

JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || nproc)}

make clean
make -j"$JOBS"

./build/bender -v
shasum -a 256 build/bender build/bender_boot | tee bootstrap/seed.sha256

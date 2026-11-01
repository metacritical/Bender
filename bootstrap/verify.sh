#!/bin/sh
# Verify the frozen stage-0 seed.
#
# Checks:
#   1. build/bender reports the pinned seed source commit
#   2. build/bender and build/bender_boot match bootstrap/seed.sha256
#   3. a smoke test returns the right answer
#
# The version is pinned in bootstrap/SEED_VERSION rather than taken from
# HEAD: the tag commit adds these files, so HEAD is not the source commit
# the seed was built from.
set -eu
cd "$(dirname "$0")/.."

expected=$(cat bootstrap/SEED_VERSION)
built=$(./build/bender -v 2>&1 | sed 's/.*-//')
if [ "$built" != "$expected" ]; then
    echo "version mismatch: built=$built expected=$expected" >&2
    echo "run ./bootstrap/build-seed.sh against the seed source to rebuild" >&2
    exit 1
fi

if [ -f bootstrap/seed.sha256 ]; then
    shasum -a 256 -c bootstrap/seed.sha256
fi

tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT
printf '(print (+ 1 2))\n' > "$tmp"
out=$(BENDER_NO_PROFILE=1 ./build/bender "$tmp")
if [ "$out" != "3" ]; then
    echo "smoke test failed: got '$out'" >&2
    exit 1
fi

echo "seed ok: $built"

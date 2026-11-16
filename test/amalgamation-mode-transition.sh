#!/bin/sh
# AI-authored regression; run only in a disposable checkout after the wallgate.
# Leaves build products in place. Does not cover simultaneous different modes.
set -eu
MAKE=${MAKE:-make}
if test -e build/.amalgamation-mode.before-transition-test; then
    echo 'choose a fresh disposable checkout' >&2; exit 1
fi
"$MAKE" all
# Model an existing checkout created before the stamp was introduced.
mv build/.amalgamation-mode build/.amalgamation-mode.before-transition-test
"$MAKE" BENDER_NO_AMALG=1 all
grep -q '^/\* Image-only build' build/c/bender.c
"$MAKE" BENDER_NO_AMALG=1 all
grep -q '^/\* Image-only build' build/c/bender.c
"$MAKE" all
grep -q '^/\* Amalgamated build' build/c/bender.c
"$MAKE" BENDER_NO_AMALG=1 all
grep -q '^/\* Image-only build' build/c/bender.c
"$MAKE" all
grep -q '^/\* Amalgamated build' build/c/bender.c
# A working executable and an embedder linked against the archive provide
# additional checks beyond the mode banner; ordinary make test is separate.
./build/bender -e '(assert (= 2 (+ 1 1)))'
"$MAKE" fibertest

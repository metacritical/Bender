#!/bin/sh
# AI-authored flag matrix for main-region division quarantine.
set -eu
for div in 0 1; do for v2 in 0 1; do for strict in 0 1; do
 BENDER_NO_PROFILE=1 BENDER_NATIVE_MAIN_REGION=1 BENDER_NATIVE_MAIN_DIV="$div" BENDER_NATIVE_MAIN_REGION_V2="$v2" BENDER_NATIVE_STRICT_DIV="$strict" ./build/bender test/native-main-divide-shape.ben
done; done; done

#!/bin/sh
# AI-authored focused INDETERMINATE regression; pass an oracle-enabled runtime.
set -eu
runtime=${1:-./build/bender-oracle}
for arena in 0 1; do
    log=$(mktemp)
    BENDER_LANES=0 BENDER_NURSERY_COUNT=1 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 \
        BENDER_GC_ARENA=$arena BENDER_GC_SCOPED_FULLROOTS=0 \
        "$runtime" test/nursery-oracle-narrow.ben > "$log" 2>&1
    grep -q 'nursery oracle: INDETERMINATE' "$log"
    if grep -q 'nursery oracle: FAIL' "$log"; then cat "$log"; exit 1; fi
    grep -q '^300$' "$log"
    # Keep the bounded log as evidence rather than deleting arbitrary paths.
    printf 'narrow arena=%s INDETERMINATE as expected; log=%s\n' "$arena" "$log"
done

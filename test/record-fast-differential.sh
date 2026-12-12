#!/bin/sh
# AI-authored record fast-path differential (records step 7; run by
# `make test-record-fast`). test/record-fast-transcript.ben exercises every
# VM site with a record probe; a -DBENDER_TEST_RECORD_SLOW build (every
# probe misses, the generic path does all the work) must print exactly what
# the default build prints, errors included. Heap addresses inside error
# messages are normalized: the two binaries need not allocate identically.
#   test/record-fast-differential.sh FAST-BENDER SLOW-BENDER
set -eu
fast=$1
slow=$2
out=$(mktemp -d "${TMPDIR:-/tmp}/record-fast-diff.XXXXXXXX")
norm() { sed -E 's/0x[0-9A-Fa-f]+/0xADDR/g'; }
"$fast" test/record-fast-transcript.ben 2>&1 | norm > "$out/fast.out"
"$slow" test/record-fast-transcript.ben 2>&1 | norm > "$out/slow.out"
test -s "$out/fast.out"
diff -u "$out/slow.out" "$out/fast.out"
echo "record fast paths: transcript identical to the generic path ($(wc -l < "$out/fast.out") lines); artifacts $out"

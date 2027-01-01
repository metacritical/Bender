#!/bin/sh
# AI-authored record fast-path differential (records step 7; run by
# `make test-record-fast`). test/record-fast-transcript.ben exercises every
# VM site with a record probe; a -DBENDER_TEST_RECORD_SLOW build (every
# probe misses, the generic path does all the work) must print exactly what
# the default build prints, errors included. Heap addresses inside error
# messages are normalized: the two binaries need not allocate identically.
# Forward the same runner and its arguments to each binary. Check both
# exit codes before normalization so two failed launches cannot match.
# AI-authored by OpenAI GPT-6.3 Astra.
#   sh test/record-fast-differential.sh FAST-BENDER SLOW-BENDER [RUNNER ARGS...]
set -eu
fast=$1
slow=$2
shift 2
out=$(mktemp -d "${TMPDIR:-/tmp}/record-fast-diff.XXXXXXXX")
capture() {
    name=$1
    shift
    if ! "$@" test/record-fast-transcript.ben > "$out/$name.raw" 2>&1; then
        echo "record $name execution failed; see $out/$name.raw" >&2
        exit 1
    fi
    # Wine writes CRLF. Accept either line ending on the marker, but
    # retain the actual bytes when comparing the complete transcripts.
    if ! tr -d '\r' < "$out/$name.raw" | grep -Fxq 'transcript done'; then
        echo "incomplete record transcript; see $out/$name.raw" >&2
        exit 1
    fi
    sed -E 's/0x[0-9A-Fa-f]+/0xADDR/g' "$out/$name.raw" > "$out/$name.out"
}
capture fast "$@" "$fast"
capture slow "$@" "$slow"
diff -u "$out/slow.out" "$out/fast.out"
echo "record fast paths: transcript identical to the generic path ($(wc -l < "$out/fast.out") lines); artifacts $out"

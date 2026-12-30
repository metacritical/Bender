#!/bin/sh
# AI-authored grep gate for the record discriminator
# (docs/internals/records-design.md sections 1.5, 4 and 17).
# bender_abstract_head(p) assumes a BenderAbstractHead before p. A GC record
# is an abstract value with only a bare BenderGCObject header, so calling it
# on an arbitrary abstract value reads out of bounds. Any abstract value
# must go through bender_abstract_type/size/gcobject instead. Every
# remaining use below was audited as non-record by construction; a new use
# (or a changed count) fails until it is audited and listed here.
set -eu
cd "$(dirname "$0")/.."

# file:count  reason
allowed='
src/include/bender.h:2 the declaration and the macro itself
src/core/capi.c:1 C API export of the macro; documented non-record only
src/core/abstract.c:8 begin/end on fresh allocations; refcounts, home teardown (including its deferred post) and decref_maybe_free act on threaded abstracts only
src/core/abstract_record.c:2 slow path after bender_abstract_is_record returned false
src/core/gc_mark.c:4 inside the THREADED_ABSTRACT branch of bender_mark_abstract (records have their own memory type)
src/core/gc_sweep.c:2 keys of bender_vm.threaded_abstracts, which holds threaded abstracts only
src/core/gc_teardown.c:1 keys of bender_vm.threaded_abstracts, which holds threaded abstracts only
src/core/marsh.c:1 inside the THREADED_ABSTRACT branch of marshal_one_abstract
src/core/marsh_claims.h:1 marshal_one_abstract journals only THREADED_ABSTRACT values; each claim pins its header through commit
src/core/ev.c:1 bender_chan_detach_lane examines keys of the threaded_abstracts registry
src/core/proc.c:6 a lane ctl channel and proc mailbox/supervisor channels (known core types)
'

# BusyBox grep has no --include. /dev/null keeps the filename on the last
# batch even when find passes just one file.
actual=$(find src -type f \( -name '*.c' -o -name '*.h' -o -name '*.inc' \) \
    -exec grep -c 'bender_abstract_head(' /dev/null {} + \
    | grep -v ':0$' | grep -v '^src/core/linalg_native_gen.c:' | sort)
tools=$(grep -rl 'bender_abstract_head(' tools 2>/dev/null || true)
expected=$(printf '%s\n' "$allowed" | sed -n 's/^\(src\/[^ ]*:[0-9]*\) .*/\1/p' | sort)

status=0
if [ -n "$tools" ]; then
    echo "abstract-head audit: generated native C must not use bender_abstract_head: $tools" >&2
    status=1
fi
if [ "$actual" != "$expected" ]; then
    echo "abstract-head audit: bender_abstract_head( uses changed; audit each new use for GC records" >&2
    echo "(use bender_abstract_type/size/gcobject for arbitrary abstract values), then update" >&2
    echo "test/check-abstract-head-audit.sh. Diff (expected vs actual):" >&2
    printf '%s\n' "$expected" > "${TMPDIR:-/tmp}/abstract-head-expected.$$"
    printf '%s\n' "$actual" > "${TMPDIR:-/tmp}/abstract-head-actual.$$"
    diff "${TMPDIR:-/tmp}/abstract-head-expected.$$" "${TMPDIR:-/tmp}/abstract-head-actual.$$" >&2 || true
    rm -f "${TMPDIR:-/tmp}/abstract-head-expected.$$" "${TMPDIR:-/tmp}/abstract-head-actual.$$"
    status=1
fi
[ "$status" -eq 0 ] && echo "abstract-head audit: all bender_abstract_head( uses audited"
exit "$status"

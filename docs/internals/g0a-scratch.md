# G0a: detached per-fiber byte scratch

## Inventory at 279a20e6 (before edits)

| Site | Per-call allocation / disposition |
|---|---|
| corelib.c:325 `describe` | GC buffer header + growable malloc bytes, then fresh GC string |
| corelib.c:336 `string` | same |
| corelib.c:347 `symbol` | GC buffer + bytes, then intern lookup (new GC symbol only on miss) |
| corelib.c:358 `keyword` | same, with keyword wrapper |
| string.c:582 `string/format` | GC buffer + bytes, then fresh GC string |
| pp.c:343 `bender_description` | already C-stack buffer, malloc/growth/free bytes + GC string |
| pp.c:354 `bender_to_string` | same on non-byte values; strings/symbols/keywords return existing value |
| pp.c:1102 `bender_formatc` | C-stack buffer malloc/growth/free bytes + GC string |
| string.c:431 `string/replace-all` | C-stack byte buffer + KMP state + GC string; substitution callbacks; outside G0a |
| vm.c:3190 `JOP_MAKE_STRING` | existing stack buffer malloc/free + GC string; outside C helper scope |
| corelib.c:130,258 `expand-path` | buffer is the RETURN VALUE, not throwaway; stays GC-managed |
| corelib.c:369 `buffer` | buffer escapes as result; stays GC-managed |
| pp.c:803,833 pretty/jdn NULL destination | buffer escapes as result; stays GC-managed |
| string.c:368,465 find-all/split | GC arrays are returned, not temporary; unchanged |
| symcache.c:172 `bender_symbol` | lookup hashes caller's bytes; misses copy into new GC symbol; no temp buffer/array/root dance |
| pp.c:965,1134 format specifiers | v/V/p/q/m/n/j append directly to destination, no temporary GC array/buffer/root dance |

Core string/describe/symbol/format inspection found no temporary GC array or
`gcroot`/free dance to remove. Other buffer constructors in IO, PEG and VM
return/retain their buffers and are not these string helpers.

## Design, fixed before implementation

A fiber owns a **raw byte pointer and capacity**, lazily allocated. It never
owns a GC buffer as scratch. Borrow transfers this allocation into a C-stack
`BenderBuffer` with `BENDER_MEM_DISABLED`, and clears the fiber cache *before*
any callbacks. No heap object contains a pointer to the active buffer or its
bytes. No GC values are stored in these bytes. GC cannot trace or free this
malloc allocation; ordinary argument/VM roots still protect input values.

Boundary rules:
- Nested entry cannot see the outer allocation because the cache is empty.
  It gets a separate block. On return the largest returned block wins and
  the other is freed, so nesting never clobbers outer bytes or relocates an
  outstanding pointer.
- Normal return first copies into a fresh GC string (or an interned symbol
  that owns its own copy), then resets the count and returns the block to
  the owning fiber's cache. A caller keeping the result never keeps a view
  into scratch. Scratch contents die at release, independently of the result.
- Panic/longjmp skips release and leaks the detached active malloc block,
  as accepted in the G0a resolved decision and today's MAKE_STRING. The
  cache remains empty or holds a distinct block from a completed inner call;
  it never contains the detached block and cannot dangle/double-free it.
- Fiber destruction frees only its idle cached block. Both fiber constructors
  (ordinary and unmarshal) initialize cache fields, since gcalloc is not zeroing.
- Host calls with no active fiber use an ordinary stack buffer, then free it.

Yield/GC: abstract `tostring` is an arbitrary C callback; it can collect,
reenter these helpers, call Bender code, and yield. Therefore we do NOT assume
these helpers are non-yielding. A borrow captures its owner fiber; bytes and
buffer stay exclusively in that fiber's preserved C frame across suspension.
Other fibers have separate caches; nested same-fiber calls steal only the
idle cache, never the outer buffer. Release uses the captured owner, not a
possibly changed VM-current-fiber pointer. GC while borrowed is safe because
only non-GC bytes are involved and no heap object refers to the active scratch.
The existing abstract API contract must not retain the supplied destination
buffer, just as with MAKE_STRING and the standalone description functions.

`BENDER_SCRATCH_BUFFERS=0` selects the exact original GC-buffer path for the
five constructors, and original stack init/deinit for existing stack helpers.
The switch is read once per VM at initialization (including lane VMs), before
concurrent use, not on every helper call. Default is enabled. Fiber marshal
serializes no cache bytes or pointer; destination starts empty.

## Regression and measurements

`BENDER_ALLOC_COUNT` is a compile-time-only probe using the existing per-VM
work counters plus one buffer-birth counter. It counts every `bender_gcalloc`
without sampling/backtrace overhead. Setting the same environment variable
prints per-VM GC/buffer counts at teardown. Unlike live block counts it cannot
hide births behind a collection. The census patch is a much heavier optional
backtrace/lifetime probe and is not applied to shipping core.

The C regression calls all five builders 1,000 times after warming intern
entries. Expected optimized GC births: string/describe/format 1,000 each,
symbol/keyword zero; expected temp-buffer births zero. The old-path control
expects 1,000 extra births per builder. It runs on an active fiber.

Failing-first evidence: probe build succeeded; new-path assertion on old core
exited 134: `string gc=2000 temp-buffers=1000 expected=1000`. The old-path
control exited 0 with GC births 2000/2000/1000/1000/2000 and exactly 1000
buffer births for each of string/describe/symbol/keyword/format respectively.

After implementation both controls exit 0: enabled births are
1000/1000/0/0/1000 (zero temporary GC buffers), disabled births exactly match
the original 2000/2000/1000/1000/2000. First targeted suite gate passed:
string 69, corelib 114, value 23, pp 32, compile 196, marsh 73 (507 assertions).

Adversarial C fixture `test/c/test-scratch-reentry.c` passes with scratch
enabled: nested builders, explicit collection during borrow, 8192-byte growth,
retained string results, repeated tostring panics, recovery, and actual yield
from tostring with another fiber building strings while suspended. Retained
results also survive explicit collection. No destination is wrapped/rooted by
the final fixture. After 20 panics the cache is still usable by the next call.

### Separate pre-existing C API hazard (not fixed)

Run the fixture with `BENDER_SCRATCH_BUFFERS=0`: exit 139. The original
constructor's GC buffer destination is not rooted, so a native abstract
`tostring` callback calling `bender_collect()` frees the active destination.
Minimal repro: append to destination, collect, append again, invoked through
`(string (scratch-object))`. Native extensions using the C API can reach it;
ordinary Janet-only code cannot install such a callback and built-in tostring
methods do not force collection. It is not fixed here because the kill switch
must preserve the exact old path. Do not mask it by rooting the fixture's
destination (an initial exploration did so; the final fixture does not).
The allocation regression separately validates all five legacy counts without
forced collection inside tostring.

# G1c verification

Base 0fdb2fd9; branch feat/g1c-lane-pages in tmp/wt-g1c. Master untouched.
Scope stops at fiber value stacks. Mailboxes, PID chunks and registries not
converted. Kill switch BENDER_LANE_PAGES=0 read once when VM slab state starts.

Verified source commits:
- b50bfce8: design and failing-first suite (2104/2108 pass, four pool-stat/
  allocation expectations missing; semantic stack/closure/marshal tests pass).
- 1d1ac2d5: lane raw-page get/put/stats, contiguous reuse and side pool bits;
  forged slab magic ignored BEFORE header read; exact base/length return check.
- 6ccef74b: small fiber stack classes256/512/1024/2048, ordinary/unmarshal/
  resize/debug-refresh/deinit conversion; larger stacks remain malloc.
- 37da82e6: HEAP_VERIFY raw-run/side-bit/slot/census audit, hashed return lookup.
- c3b2d084: repeated full-page grow/shrink/return/trim/cross-reuse C fixture.
- e671ea78: explicit no-mid-grow-death and external bitmap trim lifetime notes.
- a54e4a4e: repeatable test/suite-lane-pages.sh fixture runner.
- 7cd4bd9b: skip scanning handed-out prefix when no free run exists.
- 0eac8397: sequential paired load-gated benchmark driver.

## Gates on final source binary

- make: exit0, normal -O2 -g (no count/debug/native-executor switch).
- Affected8 suites (lane-pages/fiber-capture/marsh/proc/lanes/lane-steal/
  gc-minor/gc-stress) × BENDER_LANES unset/0/2:24/24 exit0.
- Clean env-i make test: exit0,129 suite summaries,8612 passed,0 skipped,
  examples loop complete; XDG_CACHE_HOME=tmp/g1c/full/xdg.
- Standard check-lanes:552/552 cases pass,184 per unset/0/2,no timeouts or
  failures. Unique evidence build/lane-g1c-final-20261110-090457.
  Suite assertions8612/8612/8593 (lane-dependent conditional assertions).
- All15 GC suites with BENDER_GC_VERIFY=1, arena0/1:30/30 exit0.
- ASan8 suites (lane-pages/fiber-capture/marsh/proc/lanes/gc-arena/gc-stress/
  gc-minor) × arena0/1:16/16 pass, repeated after final fast-path source edit.
  Standard asan-arena flags: -fsanitize=address -mllvm -asan-stack=0,
  heap/global checks enabled, ASAN_OPTIONS=detect_leaks=0.
- ASan C provider/stack-lifetime fixtures × arena0/1:4/4 pass, with
  HEAP_VERIFY+GC_VERIFY+TRIMalways. Normal C runner has8/8 pass, adding kill0/1.
- Separate BENDER_DEBUG amalgam archive: recursive growth and600 yielding
  fibers pass kill0/1 under HEAP_VERIFY+GC_VERIFY, exercising debug-refresh
  swaps even from full pages. Production archive unchanged by this test.
- Additional C gc-scoped-stale-stamp passes30 work minors; gc-trace-cache
  initialization/reinitialization passes. Optional gc-major-pressure requires
  a NATIVE_EXECUTORS build, so is not applicable to this normal archive.

HEAP_VERIFY performs an O(census) one-to-one ownership audit at every scoped
sweep; it is intentionally tested separately from scoped-minor timing suites.
Audit coverage includes lifetime fixtures, GC stress/trim and ASan. Standard
lane/performance gates do not enable that instrumentation.

## Lifetime invariant

Occupied stack slots are owned by one census fiber each. Free slots are bits,
not linked pointers into memory. Last slot return unlinks both pool page lists
before raw put. Only then does raw put clear external pool ownership bits and
set free bits. Trim sees only wholly-free OS units. Bitmaps live outside the
trimmed region; slab↔pool reuse clears/free/untrims before the new owner sees
bytes. Slab lookup consults pool/free ownership BEFORE reading magic.
Growth and debug refresh allocate/copy/free/swap without callbacks/collection/
yield, so no fiber can die mid-transition. OOM is fatal and leaves the old
slot intact until new allocation succeeds. Captured environments retain fiber
and offsets, not interior stack pointers.

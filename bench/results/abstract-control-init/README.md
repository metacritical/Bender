# Deterministic abstract lifecycle control initialization

Base aa362952; regression a8cb82d4; implementation 237dbff8.
Branch fix/abstract-ctl-init, worktree tmp/wt-ctl.

## Contract

Only two abstract-header birth funnels exist: bender_abstract_begin (all plain
abstract slab and malloc-large paths) and bender_abstract_begin_threaded (malloc
threaded abstracts). Both call bender_abstract_init_controls:

- teardown_started=0: no teardown has begun.
- exported=0: no cross-VM export has happened.
- home_gc_authorized=1: conservative creation authorization, revoked only by a
  complete unvisited home major; partial GC cannot authorize premature teardown.

Plain abstracts do not read these threaded-only controls when the corrected
masked-type checks are obeyed. Setting the same 0/0/1 defaults is safe and
makes fresh, recycled, dirty arena bump and malloc-large births deterministic.
The four masked comparisons from the previous fix remain unchanged.

BENDER_ABSTRACT_CTL_INIT=0 disables ONLY the new plain-abstract initialization.
The setting is cached per thread at first plain birth; set before VM startup.
Unset, 1, or any other value leaves the defence enabled. Threaded initialization
is unconditional even with the kill switch: disabling its pre-existing contract
would introduce a real lifecycle bug, not restore baseline behavior.

## Failing first

Standalone test/c/test-abstract-control-init.c includes the generated amalgam
and uses private slab metadata without any shipping probe hooks. It allocates
a plain object on an arena page, dirties ONLY the three controls in the NEXT
unused bump slot, then constructs another plain object and asserts it landed
at exactly that address. It checks state before any end-user writes.

Baseline aa362952: controls=7/7/7, expected 0/0/1, assertion abort exit134.
After fix: default and explicit1 yield 0/0/1; switch0 preserves 7/7/7;
threaded birth remains 0/0/1 in all three invocations. All three exit0.
Existing test-abstract-finalizers fixture: 12/12 invocations pass
(init unset/0 × arena0/1 × plain/threaded/shutdown), exactly 2,000 hooks each.

Build fixture:

```
make -j8
cc -O2 -g -Isrc/include -Isrc/conf test/c/test-abstract-control-init.c \
  -lm -lpthread -ldl -o tmp/test-abstract-control-init
BENDER_GC_ARENA=1 tmp/test-abstract-control-init
BENDER_GC_ARENA=1 BENDER_ABSTRACT_CTL_INIT=0 tmp/test-abstract-control-init
```

## Verification

- make before/after: exit0.
- Affected ev/ev2/proc/mailbox/tasklet/chan/p2-mailbox/lane and related suites:
  26 × unset/0/2 lane modes = 78/78, explicit exits checked.
- Additional affected suite run with kill switch0 and lanes2: 26/26.
- All 15 GC suites × arena0/1 with BENDER_GC_VERIFY=1: 30/30.
- ASan tools/asan-arena.sh recipe, 14 channel/proc/ev suites × arena off/on:
  28/28, exit0, no AddressSanitizer errors.
- make test with private XDG_CACHE_HOME tmp/ctl/full-xdg-serial: exit0;
  135 suite files plus 47 examples; 129 printed suite summaries: 8,612 passed assertions, 0 skipped.
- Full tools/check-lanes.py standalone serial run, output
  tmp/ctl-lanes-serial-20261011: **552/552 passed**, 184 per unset/0/2
  lane mode, exit0, no failures or timeouts. Per-case exits/provenance archived.

An initial make-test and lane-checker run overlapped suite-callgraph, whose
fixtures use fixed /tmp/cg-* paths despite isolated XDG caches. Both reported
different parity failures. The checker was cancelled and both gates rerun
SEQUENTIALLY. Serial make test callgraph=256/256, exit0. Failed-attempt records
are preserved, not counted as passing verification.

Optional wave benchmark skipped: host actively swapping (4,924 MiB swap used;
vm_stat swapins rose 75,181,391 to 75,181,399 over two seconds). No performance
claims from this host; no benchmark-specific code added.

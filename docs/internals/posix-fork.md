# Fork and the event loop

AI-authored investigation and repair for `os/posix-fork`.

## Failure and cause

On macOS, HEAD b850bea0a27ed7a2bf92eced94b713f63b1cf21c:

```bender
(def p (os/posix-fork))
(if p (print (os/proc-wait p))
  (do (ev/sleep 0.01) (os/exit 23)))
```

Both the default build and `BENDER_LANES=0` print child status `134` and
`bender abort at src/core/ev.c:3701: failed to poll events` (the parent itself
exits 0 unless it propagates that status). A direct child `(os/exit 0)` is a
passing control at HEAD, not a reproducer. `test/fork-minimal.ben` records the
sleep failure and propagates the child status; `test/suite-posix-fork.ben`
contains the exit control and failing ev regressions.

`src/core/os.c:1587` previously returned from fork without repairing any loop
state. `src/core/ev.c:3764` initially creates the kqueue, but macOS closes kqueue
descriptors in the child at fork. The child later invokes `kevent` in
`bender_loop1_impl` with the stale descriptor. `os/exit` at `src/core/os.c:282`
invokes VM teardown, but direct exit does not itself poll. A C test that forks
and calls `_exit` does not enter the event loop and cannot detect this defect.

Upstream Janet master `src/core/os.c`, inspected from
https://raw.githubusercontent.com/janet-lang/janet/master/src/core/os.c,
likewise returns directly in `os_posix_fork` without event-loop repair. Its API
docstring promises nil in the child and a process object in the parent and
states POSIX/Plan 9 availability; it gives no event-loop/thread safety guarantee.
This is a Bender correction, not an upstream-derived patch.

## Repair and supported use

The child rebuilds only the kernel-facing event backend, not its running VM or
scheduler. It keeps queued fibers, active tasks, the timeout heap, channels and
VM identity. Self-pipes and wake mechanisms are private to the child. On Linux,
the child closes its references to epoll, eventfd and timerfd before making new
ones, avoiding shared kernel poll/timer state with the parent. On macOS it does
not close the stale kqueue number (already closed by fork and possibly reused).
A non-owning per-VM registry restores all live stream registrations and their
edge/level mode. Finalization/close unlinks entries. Pending ordinary timers
continue using their original absolute deadlines. Inherited interrupt deadline
workers are marked absent: they cannot be joined or cancelled in the child;
their ordinary event-loop deadlines remain active.

Supported: fork from a single-threaded, quiescent VM, then exit, exec, or continue
Bender code including timers, ordinary channels and watched file descriptors.
Parent and child must coordinate access to inherited OS file descriptions,
which retain POSIX shared offsets and pipe/socket behavior. Tests cover both new
and inherited timer/channel work and pre-fork registered descriptors.

Limits: this does not make arbitrary multithreaded fork safe. Lanes, thread/new,
thread pools, outstanding threaded calls, and interrupt timer pthreads are not
recreated. Do not fork while these are live, while another OS thread may hold a
runtime/library lock, or while cross-thread callbacks are in flight. Fork from a
lane is not supported. Inherited threaded objects/pools and foreign-lane handles
must not be used in the child. Fork is rejected before the syscall if any live
filewatch stream exists, including an unlistened watcher. This intentionally also
rejects watcher-plus-fork-then-exec: use `os/spawn` or create watchers after fork.
It prevents nested kqueue descriptors, which do not survive fork, from aliasing
new backend descriptors in the child. The parent watcher remains usable.
POSIX permits only async-signal-safe operations in a multithreaded child before
exec; this API does not claim that stronger guarantee. Prefer `os/spawn` there.
Signals are blocked across migration and fork. Pending pipe callbacks move to
the VM-owned queue before fork, so both processes inherit them without stealing
events from the shared pipe. The child keeps this queue and its listener counts;
callbacks run normally after repair, not during repair. Signals are restored only
after the new backend is ready. Direct C callers of child repair must arrange
signal blocking before fork and call `bender_ev_fork_prepare` before fork to
preserve pending callbacks in both processes (and check filewatch first).
The registry is intrusive and non-owning: no per-stream allocation, O(1) add,
remove and mode updates, and O(N) traversal/teardown. Its head lives in the VM,
so VM save/load preserves list identity without a pointer into TLS storage.

Plan 9 and Windows do not use this POSIX backend repair. Linux epoll and the
portable poll paths are implemented but require their platform CI; local
validation is macOS kqueue.

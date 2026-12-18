# Bender Machine experiment

The project maintainer's design is to treat Bender bytecode as the application
machine, not just as an interpreter in a shell. The AI-authored prototype in
[`experiments/bender-machine`](../experiments/bender-machine) makes that
distinction concrete. It runs today under the ordinary Bender executable.
It is **not a bootable kernel** and changes no VM opcodes or default libraries.

## Layer the machine

| Layer | Hosted prototype | Possible kernel implementation |
|---|---|---|
| Platform | macOS or another Bender host; the demo only prints the transcript at the end | Existing bootloader, native entry, page allocator, interrupts and physical drivers |
| Virtual CPU and tasks | Bender interpreter, heap, GC, fibers and existing event scheduler | Freestanding Bender interpreter and fibers, with a board-specific wake and timer backend |
| Virtual devices | Per-machine bus, bounded memory console, RAM-backed block device | Same device interfaces backed by UART, virtio block, a disk image, or another Bender service |
| System programs | A Bender monitor using just two device handles | Init, service supervisor, shell, filesystem and other applications in Bender |

The VM is an abstract CPU for Bender programs, not an emulator of the host
CPU. Virtual resources can be backed by real hardware, a host service, or
pure Bender data. The device interface, rather than a pathname, is what stays
the same. A `/dev` tree could be added later as an optional naming layer.

## Devices are more than byte buffers

A stream has an ordered byte flow, an empty-but-open state, and EOF. A block
device has random access with a fixed geometry; it has no stream position.
Both carry bytes, but treating them as the same API would hide information a
shell, filesystem, or driver needs. A future display or timer can likewise
have its own interface instead of pretending to be a writable file.

| Interface | Operations in this experiment |
|---|---|
| `:stream` | `:read max-bytes` returns `[:data bytes]`, `[:again]`, or `[:eof]`. `:write bytes` returns the full count or errors if the bounded queue can't accept it. |
| `:block` | `:geometry` reports `:block-size` and `:blocks`. `:read-block index` returns an immutable byte string. `:write-block index bytes` overwrites exactly one block; `:flush` is a no-op on volatile RAM. |

The bootstrap passes a driver implementation to the bus, attaches it under a
name such as `:disk0`, and gives each client a handle with specific operations.
A read-only handle cannot write; detaching a device revokes its old handles,
even if another driver is attached with the same name. Plugins are trusted
Bender modules exporting methods. There is no automatic plugin discovery or
loading from user input. The machine can swap a backend without changing the
application protocol.

The current interface is synchronous and bounded, with no device callbacks
from interrupt context. Virtual interrupts later should be events or
completions queued for a Bender task, not native handlers re-entering the
interpreter or collector. A disk completion may carry status, partial
progress, or errors; do not claim durability until a real backend implements
that contract.

## Run the hosted boot demo

From the checkout with a built Bender (`make`), run:

```sh
build/bender --no-jit experiments/bender-machine/demo.ben
build/bender --no-jit test/suite-bender-machine.ben
```

The demo attaches a virtual console and disk, schedules the monitor in a
fiber, and drives it with `geometry`, `write`, `read`, and `quit`:

```text
8 blocks of 32 bytes
ok
hello from the Bender Machine
```

The test runs in `make test`. It covers attach and revoke, operation grants,
device namespace isolation, backpressure and EOF, raw fixed-size block I/O,
and a shell that receives partial lines and recovers from bad commands.
With a native C toolchain and Python 3 on the host, run
`make NATIVE_EXECUTORS=1 test-bender-machine` to also compile the demo to a
standalone bytecode image and verify the same transcript outside the checkout.

## What to implement next

1. **Put drivers behind service boundaries where isolation matters.** Keep
   small trusted drivers synchronous initially. Add supervised driver tasks
   with bounded request/completion queues and explicit cancellation when
   hardware needs asynchronous I/O. `proc` actors can later own devices;
   don't send same-VM mutable memory or closure handles across isolated heaps.
   Use a broker and validated capability IDs there. Reuse Bender's task
   scheduler rather than building another scheduler inside each driver.
2. **Boot the same monitor on one emulated board.** Start on ARM64 QEMU `virt`.
   Link a small native platform layer for memory allocation, traps, and
   serial I/O to a VM-only Bender runtime. Host-compile init bytecode and
   embed it in the guest image. Use RAM for the first disk; add virtio block
   only after the console and monitor work. The existing desktop event loop
   depends on host facilities; port a minimal runnable queue and wake/timer
   backend or drive the first bytecode fiber without it. `--no-jit` alone
   is not a freestanding build.
3. **Separate virtual resources from isolation guarantees.** The prototype's
   handles are API-level authority for cooperative, trusted code. They are
   not a sandbox against arbitrary code in the same VM. Before accepting
   untrusted applications, define heap, CPU and mailbox budgets and an
   isolation boundary. Initially avoid raw pointers, FFI and dynamic native
   plugins in the kernel image. Use isolated VMs or native user-mode memory
   protection when that is part of the threat model.

This keeps the part that makes the machine distinct—services and applications
in Bender—independent of whether the underlying platform is a process on macOS
or a native kernel on a virtual board.

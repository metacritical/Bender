"""Controller-only Darwin compiler for trusted, generated C."""

from contextlib import closing, contextmanager
from dataclasses import dataclass
import os
from pathlib import Path
import select
import shutil
import signal
import stat
import subprocess
import sys
import tempfile
import threading
import time


_CLANG = "/usr/bin/clang"
_FLAGS = (
    "-O3", "-std=c99", "-fPIC", "-fno-fast-math", "-ffp-contract=off",
    "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-fvisibility=hidden",
    "-dynamiclib", "-undefined", "dynamic_lookup",
)
_MAX_SOURCE = 256 * 1024
_MAX_DYLIB = 8 * 1024 * 1024
_MAX_DIAGNOSTICS = 16 * 1024
_TIMEOUT = 5.0


class CompileError(RuntimeError):
    """The controller could not produce a usable compilation artifact."""


@dataclass(frozen=True)
class PinnedCompile:
    """Trusted cache recipe: concrete driver, fixed flags and private headers."""
    clang: Path
    flags: tuple
    include: Path


@contextmanager
def _defer_default_sigint():
    """Keep the default Ctrl-C handler from interrupting resource handoffs."""
    if (threading.current_thread() is not threading.main_thread()
            or signal.getsignal(signal.SIGINT) is not signal.default_int_handler):
        yield
        return

    interrupted = False

    def defer(_signum, _frame):
        nonlocal interrupted
        interrupted = True

    try:
        signal.signal(signal.SIGINT, defer)
        yield
    finally:
        signal.signal(signal.SIGINT, signal.default_int_handler)
        if interrupted:
            raise KeyboardInterrupt


class _Diagnostics:
    def __init__(self):
        self.data = bytearray()
        self.truncated = False

    def read(self, fd):
        try:
            chunk = os.read(fd, 64 * 1024)
        except BlockingIOError:
            return True
        available = _MAX_DIAGNOSTICS - len(self.data)
        self.data.extend(chunk[:available])
        self.truncated |= len(chunk) > available
        return bool(chunk)

    def describe(self, message):
        if self.data:
            message += ":\n" + self.data.decode("utf-8", errors="replace").rstrip()
        if self.truncated:
            message += "\n[compiler diagnostics truncated]"
        return message


def _wait_for_exit(proc, deadline, diagnostics):
    fd = proc.stderr.fileno()
    os.set_blocking(fd, False)
    read_event = select.kevent(fd, filter=select.KQ_FILTER_READ)
    # Unlike Popen.poll(), NOTE_EXIT leaves the group leader unreaped until
    # cleanup signals the group, so its numeric ID cannot be recycled. It
    # also wakes independently of whether any process still holds the pipe.
    exit_event = select.kevent(proc.pid, filter=select.KQ_FILTER_PROC,
                               flags=select.KQ_EV_ADD | select.KQ_EV_ONESHOT,
                               fflags=select.KQ_NOTE_EXIT)
    with closing(select.kqueue()) as queue:
        queue.control([read_event], 0)
        try:
            queue.control([exit_event], 0)
        except ProcessLookupError:
            # The leader exited before registration.
            return time.monotonic() < deadline
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                return False
            for event in queue.control(None, 2, remaining):
                if event.filter == select.KQ_FILTER_PROC:
                    return True
                if not diagnostics.read(fd):
                    delete = select.kevent(fd, filter=select.KQ_FILTER_READ,
                                           flags=select.KQ_EV_DELETE)
                    queue.control([delete], 0)


def _kill_and_reap(proc):
    try:
        os.killpg(proc.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    except PermissionError as exc:
        # Darwin can report EPERM for a group with only zombies. Any live
        # clang helpers run with our same credentials and are signalable.
        try:
            os.getpgid(proc.pid)
        except ProcessLookupError:
            pass
        else:
            raise exc
    finally:
        try:
            proc.wait()
        finally:
            proc.stderr.close()


def _run(workdir, include):
    if isinstance(include, PinnedCompile):
        clang, flags, headers = include.clang, include.flags, include.include
    else:
        clang, flags, headers = _CLANG, _FLAGS, include.absolute()
    diagnostics = _Diagnostics()
    deadline = time.monotonic() + _TIMEOUT
    proc = None
    try:
        with _defer_default_sigint():
            proc = subprocess.Popen(
                [clang, *flags, f"-I{headers}", "unit.c", "-o", "unit.dylib"],
                cwd=workdir,
                env={"PATH": "/usr/bin:/bin", "LANG": "C", "LC_ALL": "C",
                     "HOME": str(workdir), "TMPDIR": str(workdir)},
                stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                stderr=subprocess.PIPE, start_new_session=True, close_fds=True,
            )
        exited = _wait_for_exit(proc, deadline, diagnostics)
        # Collect final buffered diagnostics without waiting for EOF from
        # descendants. A single read is enough to capture the retained prefix.
        diagnostics.read(proc.stderr.fileno())
    finally:
        if proc is not None:
            with _defer_default_sigint():
                _kill_and_reap(proc)

    if not exited:
        raise CompileError(diagnostics.describe(f"clang timed out after {_TIMEOUT:g}s"))
    if proc.returncode:
        raise CompileError(diagnostics.describe(f"clang exited with status {proc.returncode}"))


def compile_unit(source: bytes, directory: Path, include) -> Path:
    """Compile trusted C; return a fresh dylib under an existing private parent.

    The caller owns the returned artifact's directory on success; failures
    remove it. The 8 MiB limit is on accepted output, not compiler scratch
    space. The 5 s deadline bounds waiting for compilation; process launch,
    SIGKILL/reap, and filesystem cleanup are synchronous. The controller owns
    the compiler wait status; other threads/handlers must not reap its child.

    A Python unwind (including default Ctrl-C) kills the process group and
    reaps its leader; the OS reaps descendants orphaned by group cancellation.
    This is not a sandbox. Hard controller death (e.g. SIGKILL or an unhandled
    SIGTERM) cannot run Python cleanup on Darwin and may leave the group or a
    private directory behind. Later calls never reuse that directory.
    """
    if not isinstance(source, bytes) or len(source) > _MAX_SOURCE:
        raise CompileError("source must be bytes of at most 256 KiB")
    if sys.platform != "darwin":
        raise CompileError("desktop JIT compilation requires Darwin")

    workdir = None
    try:
        with _defer_default_sigint():
            # mkdtemp creates the directory exclusively with mode 0700.
            workdir = Path(tempfile.mkdtemp(prefix=".compile-", dir=directory.absolute()))
        input_path = workdir / "unit.c"
        with input_path.open("xb") as stream:
            stream.write(source)
        _run(workdir, include)
        output = workdir / "unit.dylib"
        info = output.lstat()
        if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= _MAX_DYLIB:
            raise CompileError("clang output must be a nonempty regular file of at most 8 MiB")
        input_path.unlink()
        workdir = None
        return output
    except (OSError, ValueError) as exc:
        raise CompileError(f"could not compile unit: {exc}") from exc
    finally:
        if workdir is not None:
            with _defer_default_sigint():
                shutil.rmtree(workdir)

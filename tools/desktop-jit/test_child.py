"""Tests for the controller compiler, using real subprocesses on Darwin."""

import fcntl
import os
from pathlib import Path
import shutil
import signal
import stat
import subprocess
import sys
import tempfile
import textwrap
import time
import unittest
from unittest.mock import patch

import child


@unittest.skipUnless(sys.platform == "darwin", "desktop JIT compiler requires Darwin")
class CompileUnitTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.directory = self.root / "units"
        self.directory.mkdir(mode=0o700)
        self.include = self.root / "include with spaces"
        self.include.mkdir()

    def fake_compiler(self, script):
        executable = self.root / "compiler"
        executable.write_text(f"#!{sys.executable}\n" + textwrap.dedent(script))
        executable.chmod(0o700)
        return patch.object(child, "_CLANG", str(executable))

    def compile(self, source=b"int example;"):
        return child.compile_unit(source, self.directory, self.include)

    def assert_no_workdirs(self):
        self.assertEqual(list(self.directory.glob(".compile-*")), [])

    def test_real_clang(self):
        (self.include / "test.h").write_text("#define VALUE 17\n")
        dylib = self.compile(b'#include "test.h"\n'
                             b'extern int runtime_function(int);\n'
                             b'__attribute__((visibility("default")))\n'
                             b'int test_getter(void) { return runtime_function(VALUE); }\n')
        self.assertEqual(dylib.parent.parent, self.directory)
        self.assertEqual(stat.S_IMODE(dylib.parent.stat().st_mode), 0o700)
        self.assertIn(dylib.read_bytes()[:4], (b"\xcf\xfa\xed\xfe", b"\xfe\xed\xfa\xcf"))
        self.assertFalse((dylib.parent / "unit.c").exists())

    def test_fixed_argv_and_clean_environment(self):
        expected = [
            "-O3", "-std=c99", "-fPIC", "-fno-fast-math", "-ffp-contract=off",
            "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-fvisibility=hidden",
            "-dynamiclib", "-undefined", "dynamic_lookup", f"-I{self.include}",
            "unit.c", "-o", "unit.dylib",
        ]
        with self.fake_compiler(f"""\
            import os
            from pathlib import Path
            import sys
            assert sys.argv[1:] == {expected!r}
            assert set(os.environ).isdisjoint(("CPATH", "SDKROOT", "CFLAGS"))
            assert os.environ["PATH"] == "/usr/bin:/bin"
            assert Path(os.environ["TMPDIR"]).samefile(".")
            assert Path.cwd().parent.samefile({str(self.directory)!r})
            assert Path("unit.c").read_bytes() == b"int example;"
            Path("unit.dylib").write_bytes(b"new")
            """), patch.dict(os.environ, {"CPATH": "bad", "SDKROOT": "bad",
                                          "CFLAGS": "bad", "PATH": "bad"}):
            self.assertEqual(self.compile().read_bytes(), b"new")

    def test_failure_bounds_diagnostics_and_discards_partial_output(self):
        with self.fake_compiler("""\
            import sys
            from pathlib import Path
            Path("unit.dylib").write_bytes(b"partial")
            sys.stdout.write("unused stdout" * 100000)
            sys.stderr.write("invalid generated C\\n")
            sys.stderr.write("x" * 200000)
            sys.exit(7)
            """), self.assertRaises(child.CompileError) as caught:
            self.compile()
        message = str(caught.exception)
        self.assertIn("status 7", message)
        self.assertIn("invalid generated C", message)
        self.assertIn("diagnostics truncated", message)
        self.assertNotIn("unused stdout", message)
        self.assertLess(len(message), 17 * 1024)
        self.assert_no_workdirs()

    def test_stale_output_is_never_consumed(self):
        stale = self.directory / "unit.dylib"
        stale.write_bytes(b"stale")
        with self.fake_compiler("""\
            from pathlib import Path
            Path("unit.dylib").write_bytes(b"first")
            """):
            first = self.compile()
        with self.fake_compiler("pass\n"), self.assertRaises(child.CompileError):
            self.compile()
        self.assertEqual(stale.read_bytes(), b"stale")
        self.assertEqual(first.read_bytes(), b"first")
        self.assertEqual(list(self.directory.glob(".compile-*")), [first.parent])

    def test_input_limit_precedes_process_launch(self):
        with patch.object(child.subprocess, "Popen") as spawn:
            with self.assertRaisesRegex(child.CompileError, "256 KiB"):
                self.compile(b"x" * (256 * 1024 + 1))
            spawn.assert_not_called()
        self.assert_no_workdirs()
        with self.fake_compiler("""\
            from pathlib import Path
            assert Path("unit.c").stat().st_size == 256 * 1024
            Path("unit.dylib").write_bytes(b"result")
            """):
            self.assertEqual(self.compile(b"x" * (256 * 1024)).read_bytes(), b"result")

    def test_output_limit(self):
        for size in (0, 8 * 1024 * 1024, 8 * 1024 * 1024 + 1):
            with self.subTest(size=size), self.fake_compiler(f"""\
                with open("unit.dylib", "wb") as output:
                    output.truncate({size})
                """):
                if size != 8 * 1024 * 1024:
                    with self.assertRaisesRegex(child.CompileError, "8 MiB"):
                        self.compile()
                    self.assert_no_workdirs()
                else:
                    dylib = self.compile()
                    self.assertEqual(dylib.stat().st_size, size)
                    shutil.rmtree(dylib.parent)

    def group_compiler(self, leader_exits=False):
        self.ready = self.root / "ready"
        self.lock = self.root / "helper.lock"
        return self.fake_compiler(f"""\
            import fcntl
            import os
            from pathlib import Path
            import time

            read_fd, write_fd = os.pipe()
            helper = os.fork()
            if helper == 0:
                os.close(read_fd)
                if not {leader_exits!r}:
                    os.close(1)
                    os.close(2)
                with open({str(self.lock)!r}, "wb") as lock:
                    fcntl.flock(lock, fcntl.LOCK_EX)
                    os.write(write_fd, b"1")
                    os.close(write_fd)
                    time.sleep(12)
                os._exit(0)
            os.close(write_fd)
            assert os.read(read_fd, 1) == b"1"
            os.close(read_fd)
            Path("unit.dylib").write_bytes(b"not stale")
            ready = Path({str(self.ready)!r})
            pending = ready.with_suffix(".pending")
            pending.write_text(str(os.getpid()))
            pending.rename(ready)
            if not {leader_exits!r}:
                os.close(1)
                os.close(2)
                time.sleep(12)
            """)

    def assert_group_cleaned(self):
        pid = int(self.ready.read_text())
        with self.assertRaises(ChildProcessError):
            os.waitpid(pid, os.WNOHANG)
        # The helper is not our child. Its exclusive lock proves it has stopped
        # without depending on how quickly the OS reaps an orphaned zombie.
        deadline = time.monotonic() + 2
        with self.lock.open("rb") as lock:
            while True:
                try:
                    fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
                    break
                except BlockingIOError:
                    self.assertLess(time.monotonic(), deadline, "helper survived cancellation")
                    time.sleep(0.01)

    def test_timeout_after_both_processes_close_pipes(self):
        with self.group_compiler(), patch.object(child, "_TIMEOUT", 1.0):
            started = time.monotonic()
            with self.assertRaisesRegex(child.CompileError, "timed out"):
                self.compile()
            self.assertLess(time.monotonic() - started, 4)
        self.assert_group_cleaned()
        self.assert_no_workdirs()

    def test_exited_leader_with_helper_holding_pipe(self):
        with self.group_compiler(leader_exits=True):
            started = time.monotonic()
            self.assertEqual(self.compile().read_bytes(), b"not stale")
            self.assertLess(time.monotonic() - started, 4)
        self.assert_group_cleaned()

    def test_keyboard_interrupt_cancels_group(self):
        def interrupt(_proc, deadline, _diagnostics):
            while not self.ready.exists():
                self.assertLess(time.monotonic(), deadline, "helper never started")
                time.sleep(0.01)
            os.kill(os.getpid(), signal.SIGINT)
            self.fail("SIGINT did not interrupt the wait")

        with self.group_compiler(), patch.object(child, "_wait_for_exit", interrupt):
            with self.assertRaises(KeyboardInterrupt):
                self.compile()
        self.assert_group_cleaned()
        self.assert_no_workdirs()

    def test_sigint_during_launch_does_not_lose_child(self):
        launched = []
        popen = subprocess.Popen

        def launch(*args, **kwargs):
            proc = popen(*args, **kwargs)
            launched.append(proc)
            os.kill(os.getpid(), signal.SIGINT)
            return proc

        with self.fake_compiler("import time\ntime.sleep(12)\n"):
            with patch.object(child.subprocess, "Popen", launch):
                with self.assertRaises(KeyboardInterrupt):
                    self.compile()
        self.assertEqual(len(launched), 1)
        self.assertIsNotNone(launched[0].returncode)
        self.assertTrue(launched[0].stderr.closed)
        self.assert_no_workdirs()


if __name__ == "__main__":
    unittest.main()

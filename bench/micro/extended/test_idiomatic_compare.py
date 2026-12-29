"""AI-authored tests for the I1 runner; no Bender build or hardware counters needed."""

import contextlib
import hashlib
import importlib.util
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import textwrap
import unittest
from unittest import mock


spec = importlib.util.spec_from_file_location(
    "idiomatic_compare", Path(__file__).with_name("idiomatic-compare.py")
)
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)


class VerifyTest(unittest.TestCase):
    def test_exact_keeps_raw_bytes(self):
        self.assertTrue(runner.verify(b"\xff\n", b"\xff\n", "exact", None))
        self.assertFalse(runner.verify(b"a\r\n", b"a\n", "exact", None))
        self.assertFalse(runner.verify(b"a\n", b"a\n", "unknown", None))

    def test_numeric_checks_finiteness_tolerance_and_token_count(self):
        self.assertTrue(runner.verify(b"1.00005\n2\n", b"1 2\n", "numeric", 0.0001))
        for bad in (b"1.1 2", b"NaN 2", b"1 inf", b"1", b"1 2 3", b"1 2oops"):
            self.assertFalse(runner.verify(bad, b"1 2\n", "numeric", 0.0001), bad)

    def test_md5_checks_both_raw_lines_and_rejects_extra_output(self):
        lines = [b'{ "key": "\xff" }', b"[]"]
        want = b"".join(hashlib.md5(line).hexdigest().encode() + b"\n" for line in lines)
        actual = b"\n".join(lines) + b"\n"
        self.assertTrue(runner.verify(actual, want, "md5-lines", None))
        self.assertTrue(runner.verify(actual, want, "exact-or-md5-lines", None))
        self.assertTrue(runner.verify(want, want, "exact-or-md5-lines", None))
        self.assertFalse(runner.verify(want, want, "md5-lines", None))
        for bad in (actual + b"\n", actual + b"x\n", b"{}\n[]\n", b"{}\n"):
            self.assertFalse(runner.verify(bad, want, "md5-lines", None), bad)


class ComparisonTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.repo = self.root / "repo with spaces"
        self.ext = self.repo / "bench/micro/extended"
        source = self.ext / "sample/bender"
        source.mkdir(parents=True)
        for filename in ("sample.ben", "sample-idiomatic.ben"):
            (source / filename).touch()
        data = self.ext / "sample/data"
        data.mkdir()
        (data / "input.txt").write_bytes(b"expected\n")
        self.oracle = self.ext / "sample/expected"
        self.oracle.write_bytes(b"expected\n")
        self.manifest = {
            "benchmarks": {
                "sample": {"check": ["check arg"], "bench": ["bench arg"], "cmp": "numeric",
                           "expected": {"check": "sample/expected", "bench": "sample/expected"}},
            },
            "entries": [
                {"benchmark": "sample", "lang": "bender", "src_dir": "sample/bender",
                 "srcs": "{src}/sample.ben", "cwd": "{ext}/sample/data",
                 "check_override": "exact", "env": {}},
            ],
        }
        self.write_manifest()
        self.logs = self.root / "logs"
        self.write_program(self.repo / "build/bender", """
            from pathlib import Path
            import os, shutil, sys
            failure = os.environ.get("I1_TEST_FAILURE")
            args = sys.argv[1:]
            if args[0] == "--aot":
                assert args[2:5] == ["--native", "--no-auto-pgo", "--no-jit"]
                assert os.environ["BENDER_EXEC_DEBUG"] == "1"
                print("native-skip 1 example unknown ABI")
                binary = Path(args[-1])
                binary.with_suffix(".c").touch()
                if failure == "build":
                    print("build failure", file=sys.stderr)
                    sys.exit(9)
                if failure != "no executable":
                    shutil.copy2(__file__, binary)
            else:
                native = Path(__file__).name == "app"
                if not native:
                    assert args[0] == "--no-jit"
                assert args[-1:] == ["check arg"]
                assert "BENDER_PROFILE" not in os.environ
                output = Path("input.txt").read_bytes()
                if native and failure == "native CRLF":
                    output = output.replace(b"\\n", b"\\r\\n")
                sys.stdout.buffer.write(output)
                if native and failure == "run":
                    sys.exit(8)
                if not native and failure == "vm output":
                    sys.stdout.buffer.write(b"extra\\n")
                if native and failure == "native output":
                    sys.stdout.buffer.write(b"extra\\n")
                if native:
                    print("native_init: registered 1 wrappers", file=sys.stderr)
                    if failure == "stderr":
                        print("native_init: runtime warning", file=sys.stderr)
        """)
        meter = self.root / "fake-time"
        self.write_program(meter, """
            import os, subprocess, sys
            from pathlib import Path
            assert sys.argv[1:3] == ["-l", "-o"]
            stats = "  123  instructions retired\\n  456  maximum resident set size\\n"
            if os.environ.get("I1_TEST_FAILURE") == "missing counters":
                stats = "  456  maximum resident set size\\n"
            if os.environ.get("I1_TEST_FAILURE") == "duplicate counters":
                stats += stats
            Path(sys.argv[3]).write_text(stats)
            sys.exit(subprocess.run([sys.executable, *sys.argv[4:]]).returncode)
        """)
        timer = mock.patch.object(runner, "timing_tool", return_value=str(meter))
        timer.start()
        self.addCleanup(timer.stop)

        # Run the fixture programs through Python, including on Windows where
        # a script with an executable bit and shebang is not a native program.
        popen = subprocess.Popen

        def launch_fixture(argv, **kwargs):
            return popen([sys.executable, *argv], **kwargs)

        launcher = mock.patch.object(runner.subprocess, "Popen", new=launch_fixture)
        launcher.start()
        self.addCleanup(launcher.stop)

    @staticmethod
    def write_program(path, code):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(textwrap.dedent(code), encoding="utf-8")
        path.chmod(0o755)

    def write_manifest(self):
        (self.ext / "manifest.json").write_text(json.dumps(self.manifest))

    def invoke(self, failure="", names=()):
        stdout, stderr = io.StringIO(), io.StringIO()
        with mock.patch.dict(os.environ, {"I1_TEST_FAILURE": failure, "BENDER_PROFILE": "1"}):
            with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
                status = runner.main([str(self.repo), "check", *names, "--log-dir", str(self.logs)])
        for record in self.logs.glob("*-build.cmd.json"):
            binary = Path(json.loads(record.read_text())["argv"][-1])
            self.assertFalse(binary.parent.exists(), binary.parent)
        return status, stdout.getvalue(), stderr.getvalue()

    def test_success_retains_build_and_run_receipts_for_both_pairs(self):
        status, stdout, stderr = self.invoke(names=("sample",))
        self.assertEqual(status, 0, stderr)
        self.assertEqual(stdout, (self.logs / "results.tsv").read_text())
        self.assertEqual(len(stdout.splitlines()), 5)
        for source in ("sample", "sample-idiomatic"):
            self.assertIn("native-skip", (self.logs / f"{source}-build.stdout").read_text())
            for mode in ("native", "vm"):
                self.assertIn(f"sample\t{source}\t{mode}\t'check arg'\t123\t456\n", stdout)
                self.assertTrue((self.logs / f"{source}-{mode}.time").is_file())

    def test_all_failures_keep_logs_but_emit_no_results(self):
        for failure, reason in (
            ("build", "exit 9"), ("no executable", "missing executable"),
            ("run", "exit 8"), ("stderr", "unexpected stderr"),
            ("vm output", "sample-vm.stdout: output does not match"),
            ("native output", "sample-native.stdout: output does not match"),
            ("native CRLF", "sample-native.stdout: output does not match"),
            ("missing counters", "missing or invalid instructions retired"),
            ("duplicate counters", "missing or invalid instructions retired"),
        ):
            with self.subTest(failure=failure):
                self.logs = self.root / failure
                status, stdout, stderr = self.invoke(failure)
                self.assertEqual((status, stdout), (1, ""))
                self.assertIn(reason, stderr)
                self.assertTrue((self.logs / "sample-build.stderr").is_file())
                self.assertFalse((self.logs / "results.tsv").exists())

    def test_missing_oracle_unknown_row_and_unknown_comparator_fail_before_build(self):
        self.oracle.unlink()
        status, _, stderr = self.invoke()
        self.assertEqual(status, 1)
        self.assertIn(repr(str(self.oracle)), stderr)
        self.logs = self.root / "unknown row"
        status, _, stderr = self.invoke(names=("other",))
        self.assertEqual(status, 1)
        self.assertIn("unknown benchmark: other", stderr)
        self.logs = self.root / "unknown comparator"
        self.manifest["entries"][0]["check_override"] = "unknown"
        self.write_manifest()
        status, _, stderr = self.invoke()
        self.assertEqual(status, 1)
        self.assertIn("unsupported comparator", stderr)
        self.assertEqual(list(self.root.glob("*/*-build.cmd.json")), [])


class LivePrerequisiteTest(unittest.TestCase):
    def test_unsupported_host_fails_without_building_or_reporting(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            logs = root / "logs"
            stdout, stderr = io.StringIO(), io.StringIO()
            with mock.patch.object(runner.sys, "platform", "win32"):
                with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
                    status = runner.main([str(root), "--log-dir", str(logs)])
            self.assertEqual((status, stdout.getvalue()), (1, ""))
            self.assertIn("requires macOS /usr/bin/time -l", stderr.getvalue())
            self.assertEqual(list(logs.iterdir()), [])


if __name__ == "__main__":
    unittest.main()

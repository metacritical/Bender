"""AI-authored checks for the Phase 8.5 native C job prototype."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from wpo_native_jobs import BuildFailure, FIXTURE, ROOT, NativeCommand, build, run_batch


class NativeJobs(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.work = Path(directory.name)
        self.env = dict(os.environ, BENDER_NO_PROFILE="1", BENDER_JIT="off")
        self.output = self.work / "app"

    def test_commands_keep_flags_and_link_order(self):
        stock = self.work / "stock image"
        prefix = ["cc", "-O3", '-DSOURCE_TAG="some value"', "-I", "include path"]
        sources = [f"{stock}.c", f"{stock}-native/native.c"]
        tail = ["runtime/libbender.a", "-framework", "Metal", "-lm", "-lpthread"]
        cmd = NativeCommand.from_stock([*prefix, *sources, *tail, "-o", str(stock)], stock)
        compiles = cmd.compile(self.work)
        for label, source, (actual_label, argv) in zip(("launcher", "native"), sources, compiles):
            self.assertEqual(actual_label, label)
            self.assertEqual(list(argv), [*prefix, "-c", source, "-o", str(self.work / f"{label}.o")])
        label, argv = cmd.link(self.work, self.output)
        self.assertEqual(label, "link")
        self.assertEqual(list(argv), [*prefix, str(self.work / "launcher.o"), str(self.work / "native.o"),
                                      *tail, "-o", str(self.output)])
        with self.assertRaisesRegex(ValueError, "unsupported"):
            NativeCommand.from_stock([*prefix, *sources, "extra.c", *tail, "-o", str(stock)], stock)

    def test_two_jobs_can_overlap(self):
        rendezvous = """
from pathlib import Path
import sys
import time
Path(sys.argv[1]).touch()
deadline = time.monotonic() + 5
while not Path(sys.argv[2]).exists():
    if time.monotonic() > deadline:
        sys.exit("the peer did not start")
    time.sleep(0.01)
"""
        jobs = (
            ("launcher", [sys.executable, "-c", rendezvous, "launcher.started", "native.started"]),
            ("native", [sys.executable, "-c", rendezvous, "native.started", "launcher.started"]),
        )
        self.assertEqual(run_batch(jobs, self.work, self.env)["stages"], ["launcher", "native"])

    def test_compile_errors_skip_link_and_preserve_output(self):
        launcher = self.work / "launcher.c"
        native = self.work / "native.c"
        native.write_text("#error native rejected\n")
        cmd = NativeCommand((os.environ.get("CC", "cc"),), (str(launcher), str(native)), ())
        self.output.write_bytes(b"previous output")
        cases = (
            (1, "#error launcher rejected\n", ("launcher",), 1),
            (2, "#error launcher rejected\n", ("launcher", "native"), 1),
            (1, "int main(void) { return 0; }\n", ("native",), 2),
            (2, "int main(void) { return 0; }\n", ("native",), 1),
        )
        for jobs, launcher_source, labels, calls in cases:
            launcher.write_text(launcher_source)
            with self.subTest(jobs=jobs, failures=labels), patch(
                "wpo_native_jobs.run_batch", wraps=run_batch
            ) as batch:
                with self.assertRaises(BuildFailure) as error:
                    build(cmd, jobs, self.output, self.work, self.env)
                self.assertEqual(tuple(failure[0] for failure in error.exception.failures), labels)
                for label in labels:
                    self.assertIn(f"{label} rejected", str(error.exception))
                self.assertEqual(batch.call_count, calls)
                self.assertEqual(self.output.read_bytes(), b"previous output")
                self.assertFalse(list(self.work.glob(".native-jobs-*")))

    def test_partial_link_failure_preserves_output(self):
        driver = """
from pathlib import Path
import sys
Path(sys.argv[-1]).write_bytes(b"partial output")
if "-c" not in sys.argv[1:]:
    sys.exit("link rejected")
"""
        cmd = NativeCommand((sys.executable, "-c", driver), ("launcher.c", "native.c"), ())
        self.output.write_bytes(b"previous output")
        with self.assertRaisesRegex(BuildFailure, "link: exit 1\nlink rejected"):
            build(cmd, 2, self.output, self.work, self.env)
        self.assertEqual(self.output.read_bytes(), b"previous output")
        self.assertFalse(list(self.work.glob(".native-jobs-*")))

    def test_real_aot_parity(self):
        bender = ROOT / "build/bender"
        vm = subprocess.check_output([bender, "--no-jit", FIXTURE], cwd=ROOT, env=self.env)
        self.assertTrue(vm)
        stdout = subprocess.check_output(
            [sys.executable, "-B", ROOT / "bench/wpo_native_jobs.py", "--pairs", "2"],
            cwd=ROOT, env=self.env,
        )
        report = json.loads(stdout)
        self.assertEqual(report["stdout_sha256"], hashlib.sha256(vm).hexdigest())
        self.assertEqual(set(report["object_sha256"]), {"launcher", "native"})
        self.assertEqual([run["jobs"] for run in report["runs"]], [1, 2, 2, 1])
        for run in report["runs"]:
            compiles = [["launcher"], ["native"]] if run["jobs"] == 1 else [["launcher", "native"]]
            self.assertEqual([phase["stages"] for phase in run["phases"]], [*compiles, ["link"]])


if __name__ == "__main__":
    unittest.main()

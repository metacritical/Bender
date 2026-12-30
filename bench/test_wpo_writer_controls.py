"""Exercise the independent writer evidence checks without compiling an image.

AI-authored by OpenAI GPT-6.3 Astra.
"""
import csv
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import wpo_writer_controls as controls


class WriterControls(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.path = Path(temp.name)
        self.out = self.path / "moved"
        self.out.mkdir()
        root = Path("/original/root")
        out = Path("/original/capture")
        cli = str(root / "build/bender")
        cc = "/usr/bin/cc"
        report = dict(schema="wpo-writer-controls-v1", revision="a" * 40, version="1.0-aaaaaaaaa",
                      compiler="test cc", toolchain=dict.fromkeys(controls.TOOLCHAIN, "b" * 64),
                      settings=dict(controls.write.common_settings(root, out, cc),
                                    BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0"),
                      builds={}, rounds=4)
        (self.out / "version.out").write_text(report["version"])
        (self.out / "cc-version.out").write_text(report["compiler"])
        src = controls.SOURCE.name
        (self.out / src).write_bytes(controls.SOURCE.read_bytes())
        for arm in controls.ARMS:
            trace = arm + ".compiler-argv"
            (self.out / trace).write_bytes(b"trace")
            (self.out / arm).write_bytes(arm.encode())
            (self.out / (arm + "-probe")).write_bytes(b"probe")
            settings = dict(controls.build_settings(arm), CC=str(out / "record-cc"),
                            BENDER_NATIVE_EXECUTORS="1", PAIR_COUNT_CC_TRACE=str(out / trace))
            report["builds"][arm] = dict(argv=[cli, "--aot", src, *controls.AOT_FLAGS, "-o", str(out / arm)],
                                         settings=settings, link=[], probe_link=[], sites={})
        for name, empty in (("check_compile", []), ("probe_command", []), ("check_markers", {})):
            mock = patch.object(controls, name, return_value=empty)
            mock.start()
            self.addCleanup(mock.stop)

        def sample(phase, pair):
            work, arm = pair
            label = f"{phase}-{work}-{arm}"
            probe = phase == "probe"
            argv = [cli, "--no-jit", src] if arm == "vm" else [f"./{arm}{'-probe' if probe else ''}"]
            row = dict(workload=work, arm=arm, artifact=label, elapsed_ms=1, argv=[*argv, work, "4"])
            stderr = b""
            if probe:
                hits = 0 if arm == "wpo" else 4
                counts = dict(length=hits, write=hits, i32=hits, forward=4 if arm == "forward" else 0)
                row["counts"] = counts
                stderr = "".join(f"wpo-unboxed {k}={v}\n" for k, v in counts.items() if v).encode()
            (self.out / (label + ".out")).write_bytes(controls.oracle(work, 4))
            (self.out / (label + ".err")).write_bytes(stderr)
            return row

        for work in controls.WORKLOADS:
            (self.out / (work + ".expected")).write_bytes(controls.oracle(work, 4))
        report["vm"] = [sample("check", (w, "vm")) for w in controls.WORKLOADS]
        report["probes"] = [sample("probe", (w, a)) for w in controls.WORKLOADS for a in controls.ARMS]
        report["warmups"] = [sample("warmup", (w, a)) for w in controls.WORKLOADS for a in controls.ARMS[::-1]]
        report["blocks"] = [[sample(f"block-{i}", pair) for pair in order]
                            for i, order in enumerate(controls.block_orders(), 1)]
        report["loads"] = [[1, 1] for _ in report["blocks"]]
        report["median_ms"] = {w: dict.fromkeys(controls.ARMS, 1) for w in controls.WORKLOADS}
        report["files"] = {p.name: controls.sha256(p.read_bytes()) for p in self.out.iterdir()}
        self.report = report

    def verify(self, dest=None):
        (self.out / "results.json").write_text(json.dumps(self.report))
        return controls.verify(self.out, dest)

    def test_relocated(self):
        csv_path = self.path / "out.csv"
        self.assertEqual(self.verify(csv_path), self.report["median_ms"])
        with csv_path.open() as stream:
            self.assertEqual(len(list(csv.DictReader(stream))), 64)
        with self.assertRaises(FileExistsError):
            self.verify(csv_path)

    def test_tampered(self):
        for record, key, value in [(self.report, "version", "1.0-"),
                                   (self.report["blocks"][0][0], "elapsed_ms", float("nan")),
                                   (self.report["blocks"][0][0], "arm", "entry"),
                                   (self.report["probes"][3]["counts"], "forward", 0),
                                   (self.report["median_ms"]["sum"], "exact", 2),
                                   (self.report["loads"][0], 1, -1)]:
            with self.subTest(key=key):
                old, record[key] = record[key], value
                with self.assertRaises(ValueError):
                    self.verify()
                record[key] = old

    def test_rehashed_wrong_output(self):
        name = self.report["blocks"][-1][-1]["artifact"] + ".out"
        (self.out / name).write_bytes(b"0\n")
        self.report["files"][name] = controls.sha256(b"0\n")
        with self.assertRaisesRegex(ValueError, "wrong output"):
            self.verify()


if __name__ == "__main__":
    unittest.main()

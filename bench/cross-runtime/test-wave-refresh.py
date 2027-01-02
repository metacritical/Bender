"""AI-authored receipt reduction and download checks (no hardware required)."""
import csv
import hashlib
import json
from pathlib import Path
import runpy
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
refresh = runpy.run_path(str(HERE / "refresh-wave.py"))
medians = refresh["medians"]
write_report = runpy.run_path(str(HERE / "wave-table.py"))["write_report"]


class WaveRefresh(unittest.TestCase):
    def test_game_balance(self):
        for names in ("ab", "abcde"):
            blocks = [refresh["game_order"](tuple(names), i) for i in range(10)]
            for name in names:
                for column in zip(*blocks):
                    self.assertEqual(column.count(name), 10 // len(names))
                for other in names:
                    if name != other:
                        self.assertEqual(sum(b.index(name) < b.index(other) for b in blocks), 5)

    def test_game_requires_matching_profile_and_result_even_for_zero_kernels(self):
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "out"
            exe.write_bytes(b"binary")
            src = HERE / "wave-fiber.ben"
            folder = Path(d) / "out.optimization"
            folder.mkdir()
            (Path(d) / "out-native").mkdir()
            (Path(d) / "out-native/native.c").write_text("/* test */")
            (folder / "production.log").write_text(
                "wpo-scalar-budget requested=256 effective=256 selected=0 reason=ranked\nnative-lib 0 kernels test\n")
            data = dict(flags={}, backend="c", profile_accepted=True, source_sha256=refresh["sha"](src),
                        binary_sha256=refresh["sha"](exe),
                        commands=[["vm", "build", "source", "--no-incremental", "--production",
                                   "--backend", "c", "--no-jit", "--shared-pgo", "-o", "out"]],
                        training_stdout_sha256=hashlib.sha256(b"fibers=1000000 result=1000000\n").hexdigest())
            path = folder / "build.json"
            path.write_text(json.dumps(data))
            self.assertEqual(refresh["game_build"](exe, src, 1000000)["native_kernels"], 0)
            for bad in ({"profile_accepted": False}, {"training_stdout_sha256": "wrong"},
                        {"flags": {"BENDER_WPO_NEST": "1"}}, {"binary_sha256": "wrong"}):
                path.write_text(json.dumps({**data, **bad}))
                with self.assertRaises(ValueError):
                    refresh["game_build"](exe, src, 1000000)

    def test_native_peer_needs_every_launch(self):
        good = {"ok": True, "wall_s": 0.012, "peak_rss_bytes": 1024,
                "phase": {"spawn_ms": 4, "wave_ms": 5, "total_ms": 9}}
        blocks = [{"order": ["natalie-fiber"], "rows": {"natalie-fiber": row}}
                  for row in (good, {"ok": False})]
        self.assertEqual(medians(blocks)["natalie-fiber"], {"passes": 1, "attempts": 2})

    def test_failed_rows_are_visible_but_not_scored(self):
        host = {"load": [3.5], "free_percent": 32, "swap": "example"}
        good = {"ok": True, "n": 100, "exit": 0, "wall_s": 0.012,
                "phase": {"spawn_ms": 4, "wave_ms": 5, "total_ms": 9},
                "before": host, "peak_rss_bytes": 2**20}
        rejected = {**good, "ok": False, "exit": 1, "wall_s": 120, "guard": "timeout"}
        blocks = [{"order": ["a", "b"], "rows": {"a": good, "b": rejected}},
                  {"order": ["b", "a"], "rows": {"a": rejected, "b": rejected}}]
        summary = medians(blocks)
        self.assertEqual(summary["a"]["passes"], 1)
        self.assertEqual(summary["a"]["wall_ms"], 12)
        self.assertEqual(summary["b"], {"passes": 0, "attempts": 2})
        data = {"revision": "example", "hops": 100, "blocks": blocks, "medians": summary,
                "builds": {}, "audits": {"fiber-auto": {"jit_units": 0, "jit_entries": 0}}}
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            write_report(data, out)
            md = (out / "README.md").read_text()
            self.assertIn("| a | 1/2 | 4.000 | 5.000 | 9.000 | 12.000 | 1.000 |", md)
            self.assertIn("| b | 0/2 | — |", md)
            self.assertIn("timeout", md)
            with (out / "milliseconds.csv").open() as f:
                rows = list(csv.DictReader(f))
            self.assertEqual(len(rows), 4)
            self.assertEqual(rows[2]["runtime"], "b")
            self.assertEqual(rows[2]["guard"], "timeout")

    def test_attribution_ratios_use_matched_blocks(self):
        host = {"load": [4.0], "free_percent": 40, "swap": "example"}
        def row(total, spawn):
            return {"ok": True, "n": 100, "exit": 0, "wall_s": 1,
                    "phase": {"spawn_ms": spawn, "wave_ms": 1, "total_ms": total},
                    "before": host, "peak_rss_bytes": 2**20}
        blocks = [
            {"order": ["old-default", "new-default"], "rows": {"old-default": row(10, 5), "new-default": row(20, 10)}},
            {"order": ["new-default", "old-default"], "rows": {"old-default": row(30, 15), "new-default": row(20, 10)}},
        ]
        data = {"revision": "unused", "runtime_builds": {"old": {}, "new": {}}, "hops": 100,
                "blocks": blocks, "medians": medians(blocks), "builds": {},
                "instructions": {"old-default": 100, "new-default": 200},
                "audits": {}}
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            write_report(data, out)
            md = (out / "README.md").read_text()
            self.assertIn("| old-default | 1.000 | 1/2 | 100 |", md)
            self.assertIn("| new-default | 1.000 | 0/2 | 200 |", md)


if __name__ == "__main__":
    unittest.main()

"""AI-authored regression tests for the serial Native/WPO panel reducer."""
import csv
import json
from pathlib import Path
import tempfile
import unittest

import wpo_panel as panel
from full_report import write


class Panel(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.host = dict(platform="test", machine="arm64", cpu_count=4)
        for section, suites in panel.SECTIONS.items():
            for enabled in (False, True):
                target = self.root / (section + ("-on" if enabled else "-off"))
                (target / "panel").mkdir(parents=True)
                arms = [panel.NATIVE] if enabled else [panel.NATIVE, "c"]
                config = dict(arms=arms, suites=suites, wpo=enabled, jobs=1, blocks=5,
                              requested_passes=["BENDER_WPO_" + k for k in panel.PASSES] if enabled else [])
                (target / "configuration.json").write_text(json.dumps(config))
                packet = dict(jobs=1, blocks=5, smoke=False, host=self.host, suites={})
                game = {}
                if section == "micro":
                    rows = dict.fromkeys(panel.SUITES["eight-row"], 1 if enabled else 2)
                    samples = [dict(rc=0, rows=rows, block=i) for i in range(5)]
                    packet["suites"]["eight-row"] = dict(samples=dict.fromkeys(arms, samples))
                else:
                    # Deliberately omit extended results to exercise unscored rows.
                    for case in panel.SUITES["game"]:
                        runs = [dict(pair=i, attempt=0, status=0, stdout_sha256="a" * 64,
                                     arm=panel.game_name(arm), elapsed_ns=1000)
                                for arm in arms for i in range(5)]
                        attempts = [dict(pair=i, attempt=0, flagged=i == 4) for i in range(5)]
                        game[case] = dict(oracle_sha256="a" * 64, runs=runs, pair_attempts=attempts)
                    (target / "game").mkdir()
                    (target / "game/results.json").write_text(json.dumps(game))
                (target / "panel/results.json").write_text(json.dumps(packet))
                write(target, panel.inventory(arms, suites), arms, packet, game, {}, 5, {}, wpo=enabled)

    def test_partial(self):
        rows = panel.panel(self.root)
        stats = panel.summary(rows)
        self.assertEqual((stats["faster"], stats["tied"], stats["slower"], stats["unscored"]),
                         (8, 9, 0, 11))
        self.assertEqual(stats["wpo_over_native"]["matched"], 17)
        self.assertEqual(rows[-1]["wpo_load_flagged"], "1")
        self.assertIsNone(rows[8]["wpo_over_c"])

    def reject(self, filename, mutate):
        path = self.root / filename
        original = path.read_text()
        data = json.loads(original)
        mutate(data)
        path.write_text(json.dumps(data))
        with self.assertRaises(ValueError):
            panel.panel(self.root)
        path.write_text(original)

    def test_configuration(self):
        for key, value in [("wpo", False), ("jobs", 2), ("blocks", 4), ("requested_passes", [])]:
            self.reject("panel-on/configuration.json", lambda d: d.update({key: value}))
        self.reject("micro-on/panel/results.json", lambda d: d["host"].update(machine="other"))

    def test_game_attempts(self):
        case = panel.SUITES["game"][0]
        for key in ["runs", "pair_attempts"]:
            self.reject("panel-on/game/results.json", lambda d: d[case][key][1].update(pair=0))
        self.reject("panel-on/game/results.json", lambda d: d[case]["runs"][0].update(stdout_sha256="x"))

    def test_csv_mismatch(self):
        path = self.root / "micro-on/results.csv"
        with path.open() as stream:
            rows = list(csv.DictReader(stream))
        for key, value in [("samples_ms", "1;1;1;1;9"), ("median_ms", "2"), ("jobs", "3")]:
            with path.open("w", newline="") as stream:
                out = csv.DictWriter(stream, rows[0].keys())
                out.writeheader()
                out.writerows([dict(rows[0], **{key: value}), *rows[1:]])
            with self.assertRaises(ValueError):
                panel.panel(self.root)


if __name__ == "__main__":
    unittest.main()

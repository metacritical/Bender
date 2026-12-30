"""Validate the Game panel's offline checks. AI-authored by OpenAI GPT-6.3 Astra."""
from copy import deepcopy
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import wpo_game_progress as panel


class GameProgress(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.report = dict(revision="a" * 40, version="1.0.0-aaaaaaaaa", driver="b" * 64,
                           status="complete", cases={})
        self.report["input"] = panel.write_verified_stdin(self.folder / "input.fa")
        for name in panel.CASES:
            work = self.folder / name
            work.mkdir()
            expected = panel.expected(name)
            case = dict(sources=panel.sources(name), expected=expected, builds={}, blocks=[])
            self.report["cases"][name] = case
            for arm, flags in panel.ARMS.items():
                image = work / arm
                image.write_text(f"{name}/{arm}")
                row = dict(argv=panel.command(Path("/original"), "/usr/bin/clang", name, arm),
                           flags=flags.copy(), binary=panel.digest(image))
                if arm != "c":
                    code = work / f"{arm}-native/native.c"
                    code.parent.mkdir()
                    code.write_text(f"/* {arm} */")
                    row.update(generated=panel.digest(code), sites=panel.sites(code))
                case["builds"][arm] = row
            for i, order in enumerate([list(panel.ARMS), *panel.orders()], -1):
                runs = {a: dict(status=0, stdout=expected, ns=10**9 if i < 0 else (i + 1) * 10**6)
                        for a in order}
                case["blocks"].append(dict(index=i, order=order, before=[1, 2, 3], after=[1, 2, 3], runs=runs))

    def check(self, report):
        (self.folder / "results.json").write_text(json.dumps(report))
        return panel.verify(self.folder)

    def test_checks(self):
        rows = self.check(self.report)
        self.assertEqual(len(rows), 288)
        self.assertEqual({row[7] for row in rows}, {4.5})
        for arm in panel.ARMS:
            for position in range(4):
                self.assertEqual(sum(order[position] == arm for order in panel.orders()), 2)
        for change in (
                lambda c: c["blocks"].pop(),
                lambda c: c["blocks"][0]["runs"]["wpo"].update(stdout="x"),
                lambda c: c["blocks"][2]["order"].reverse(),
                lambda c: c["blocks"][3]["runs"]["c"].update(ns=True),
                lambda c: c["blocks"][4].update(after=[1, 0, -1]),
                lambda c: c["builds"]["experimental"]["flags"].clear(),
                lambda c: c["builds"]["wpo"]["argv"].remove("--no-pgo"),
                lambda c: c["builds"]["native"].update(generated="x"),
                lambda c: c["builds"]["c"].update(binary="x")):
            copy = deepcopy(self.report)
            change(copy["cases"]["nbody"])
            with self.assertRaises(ValueError):
                self.check(copy)


if __name__ == "__main__":
    unittest.main()

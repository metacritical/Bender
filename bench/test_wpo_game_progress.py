"""Validate the Game panel's offline checks. AI-authored by OpenAI GPT-6.3 Astra."""
from copy import deepcopy
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import wpo_game_progress as panel
import wpo_revision_report as revisions


class RevisionPair(unittest.TestCase):
    def test_published_schedule_and_controls(self):
        # Use the retained schedule so warm-up, order, revision identity and
        # experiment separation stay reproducible. AI-authored by OpenAI GPT-6.3 Astra.
        source = revisions.DATA / "wpo-revisions-3ec1a423f.json"
        data = json.loads(source.read_text(encoding="utf-8"))

        def verify(report):
            return revisions.verify(report, revisions.FIRST, revisions.SECOND)

        rows = verify(data)
        self.assertEqual(len(rows), 11)
        data["cases"]["nbody"]["blocks"][0]["ns"]["wpo"] = 10**14
        self.assertEqual(verify(data), rows)
        for change in (
                lambda r: r["tools"]["wpo"].update(revision=revisions.FIRST),
                lambda r: r["cases"]["fasta"]["blocks"].pop(),
                lambda r: r["cases"]["fasta"]["blocks"][1]["ns"].update(c=0),
                lambda r: r["cases"]["fannkuch"]["builds"]["wpo"].update(permutation=True),
                lambda r: r["cases"]["fannkuch"]["median_ms"].update(wpo=1),
                lambda r: r["cases"]["spectralnorm"].update(stdout="bad"),
                lambda r: r["permutation_control"]["ns"].reverse(),
                lambda r: r["table_control"]["flags"].clear()):
            altered = deepcopy(data)
            change(altered)
            with self.assertRaises(ValueError):
                verify(altered)

    def test_production_policy(self):
        source = revisions.DATA / "wpo-revisions-4c22f9112.json"
        data = json.loads(source.read_text(encoding="utf-8"))

        def verify(report):
            return revisions.verify(report, revisions.SECOND, revisions.THIRD)

        self.assertEqual(len(verify(data)), 9)
        for change in (
                lambda r: r.update(full_parity=False),
                lambda r: r.update(table_control={}),
                lambda r: r["cases"]["k-nucleotide"]["builds"]["wpo"].update(reuse=1),
                lambda r: r["cases"]["k-nucleotide"]["builds"]["wpo"]["sites"].update(table=0),
                lambda r: r["cases"]["fannkuch"]["builds"]["wpo"].update(fills=0),
                lambda r: r["cases"]["fannkuch"]["builds"]["wpo"].update(permutation=True),
                lambda r: r["cases"]["fasta"]["builds"]["wpo"].update(generated="e" * 64),
                lambda r: r["over_c"].update(wpo=0.01)):
            altered = deepcopy(data)
            change(altered)
            with self.assertRaises(ValueError):
                verify(altered)

    def test_counters_and_forced_recovery(self):
        matched = revisions.stage1.load(revisions.DATA, "wpo-revisions-4c22f9112")
        probes = revisions.stage1.load(revisions.CURRENT, "probes")
        self.assertEqual(revisions.probes.backedges(7), (5040, 0, 51))
        self.assertEqual(len(list(revisions.probe_rows(matched, probes))), 2)
        for change in (
                lambda p: p["fannkuch"]["disabled"]["flags"].clear(),
                lambda p: p["k-nucleotide"]["probe"].update(generated="a" * 64),
                lambda p: p["k-nucleotide"]["results"]["small"]["stderr"].reverse(),
                lambda p: p["fannkuch"]["results"]["performance"].update(commits=0),
                lambda p: p["fannkuch"]["results"]["small"]["stderr"].__setitem__(1, "bad\n")):
            altered = deepcopy(probes)
            change(altered["cases"])
            with self.assertRaises(ValueError):
                list(revisions.probe_rows(matched, altered))

    def test_peer_images(self):
        matched = revisions.stage1.load(revisions.DATA, "wpo-revisions-4c22f9112")
        panel, go, languages = (revisions.stage1.load(revisions.CURRENT, k)
                                for k in ("paired", "go", "languages"))
        # Each session must use the same compiler. Go reuses production
        # executables, while the seven-runtime comparison rebuilds them.
        # AI-authored by OpenAI GPT-6.3 Astra.
        self.assertEqual(len(revisions.current_rows(matched, panel, go, languages)), 21)
        for change in (
                lambda p, g, l: p.update(driver="0" * 64),
                lambda p, g, l: p["tools"].update(c="Apple clang version 20"),
                lambda p, g, l: p["cases"]["fasta"]["sources"].update(extra="0" * 64),
                lambda p, g, l: p["cases"]["fasta"]["binaries"].update(extra="0" * 64),
                lambda p, g, l: p["cases"]["nbody"]["blocks"].reverse(),
                lambda p, g, l: p["cases"]["nbody"]["blocks"][0]["ns"].update(c=False),
                lambda p, g, l: p["wpo_over"].update(extra=1.0),
                lambda p, g, l: g.update(go="go version go1.26.0 darwin/arm64"),
                lambda p, g, l: l["tools"].update(rust="rustc 1.80.0"),
                lambda p, g, l: l.update(platform="different host"),
                lambda p, g, l: l["cases"]["nbody"].update(native_c="f" * 64),
                lambda p, g, l: p["cases"]["fannkuch"].update(generated="0" * 64),
                lambda p, g, l: g["cases"]["nbody"]["binaries"].update(wpo="0" * 64),
                lambda p, g, l: l["flags"].remove("I32_WRITERS"),
                lambda p, g, l: l["cases"]["binary-trees"]["attempts"][-1]["ns"].update(c=0)):
            altered = deepcopy((panel, go, languages))
            change(*altered)
            with self.assertRaises(ValueError):
                revisions.current_rows(matched, *altered)


class GameProgress(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name).resolve()
        # Absolute paths include a drive on Windows. The fixture never
        # invokes either compiler. AI-authored by OpenAI GPT-6.3 Astra.
        original = self.folder / "original"
        cc = str(original / "bin/clang")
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
                row = dict(argv=panel.command(original, cc, name, arm),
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

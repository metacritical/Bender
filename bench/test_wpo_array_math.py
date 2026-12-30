"""Offline tests of N-body timing and probe evidence. AI-authored by OpenAI GPT-6.2 Sol Fast."""

from collections import Counter
import csv
import json
from pathlib import Path, PurePosixPath
import tempfile
import unittest
from unittest.mock import patch

import wpo_array_math as bench
from wpo_pair_count import AOT_FLAGS, CC_OPTIONS, METAL, NO_TELEMETRY


ROOT = PurePosixPath("/original checkout")
OUT = PurePosixPath("/original capture")
CC = "/usr/bin/cc"
OBJDUMP = "/usr/bin/objdump"
HEADER = bytes.fromhex("cffaedfe0c0000010000000002000000") + bytes(16)
SOURCE = b"#include <inttypes.h>\nstatic BenderNativeStep nx_2(void) {\n"


def source_site(callee, pc, *markers):
    return b"\n".join((bench.SHARED_MARKER, *markers,
                       b"if (nx_wpo_unboxed_%d(x)) {" % callee,
                       b"  NX_RETIRE(%d); NX_WPO_LENGTH_HIT();" % pc,
                       b"  NX_WPO_WRITE_HIT();" if bench.WRITE_MARKER in markers else b"",
                       b"}\nNX_BOUNDARY(%d); }\n" % pc))


def disassembly(arm):
    text = f"{arm}:\tfile format mach-o arm64\nDisassembly of section __TEXT,__text:\n".encode()
    text += b"0000000100000300 <_main>:\n100000300:\tret\n"
    if arm.startswith(("multi", "dense")):
        text += (b"0000000100000310 <_nx_2>:\n"
                 b"100000310:\tbl\t0x100000320 <_nx_wpo_unboxed_3>\n"
                 b"100000314:\tbl\t0x100000330 <_nx_wpo_unboxed_4>\n"
                 b"100000318:\tret\n"
                 b"0000000100000320 <_nx_wpo_unboxed_3>:\n100000320:\tcmp\tw0, #0\n100000324:\tret\n"
                 b"0000000100000330 <_nx_wpo_unboxed_4>:\n100000330:\tcmp\tw0, #0\n100000334:\tret\n")
    if arm in ("multi-probe", "dense-probe"):
        text += b"0000000100000340 <_nbody_site_report>:\n100000340:\tret\n"
    return text


class CaptureFixture(unittest.TestCase):
    dense = False

    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.capture = Path(scratch.name) / "moved-capture"
        self.capture.mkdir()
        self.files = {}
        for name, (source, _) in bench.CANONICAL.items():
            self.retain(name, (bench.GAME / source).read_bytes())
        arms, probes = bench.panel_arms(self.dense)
        for arm in (*arms, *probes):
            self.retain(arm, HEADER + arm.encode())
            self.retain(f"{arm}.log", b"")
            self.retain(f"{arm}.disassembly", disassembly(arm))
        for arm in arms[:-1]:
            launcher, native = bench.generated_files(arm)
            argv = [CC, *CC_OPTIONS, *AOT_FLAGS, NO_TELEMETRY,
                    '-DBENDER_AOT_SRC_HASH="1"', '-DBENDER_AOT_PATH_TAG="2"',
                    "-I", ROOT / "build", "-I", ROOT / "src/include",
                    OUT / launcher, OUT / native, ROOT / "build/libbender.a", *METAL,
                    "-lm", "-lpthread", "-o", OUT / arm]
            self.retain(f"{arm}.compiler-argv", ("\0".join(map(str, argv)) + "\0\0").encode())
            self.retain(launcher, b"/* launcher */\n")
            manifest = b"2 main\n3 energy\n4 advance\n"
            stock = SOURCE
            if arm in ("multi", "dense"):
                stock += source_site(3, 6, bench.MARKERS["math"])
                markers = tuple(bench.MARKERS.values())
                if arm == "dense":
                    markers += (bench.DENSE_MARKER,)
                stock += source_site(4, 9, *markers)
            stock += b"}\n"
            self.retain(native, stock)
            self.retain(bench.manifest_file(arm), manifest)
            sites = bench.generated_sites(arm, stock, manifest, self.dense)
            self.retain(bench.probe_source(arm), bench.instrument(stock, sites))
        builds = bench.build_plan(ROOT, OUT, CC, OBJDUMP, self.dense)
        sites, links = bench.inspect_builds(self.read, builds, ROOT, OUT, CC, OBJDUMP, self.dense)
        groups = {}
        for group, order in bench.run_groups(self.dense):
            runs = []
            for n, arm in order:
                stdout, stderr = bench.run_files(group, arm, n)
                out = self.read(f"nbody.{n}.out")
                err = (b"wpo-unboxed length=2\nnbody-site 0=2\nnbody-site 1=0\n"
                       if arm == "multi-probe" else b"")
                if arm == "dense-probe":
                    err = b"wpo-unboxed length=5\nwpo-unboxed write=3\nnbody-site 0=2\nnbody-site 1=3\n"
                self.retain(stdout, out)
                self.retain(stderr, err)
                run = dict(bench.receipt(arm, n, self.files), exit=0)
                run.update(bench.check_output(out, err, 0, arm, n, out, sites[arm.removesuffix("-probe")]))
                if group.startswith("block-"):
                    run["elapsed_ms"] = float(arms.index(arm) + 1)
                runs.append(run)
            groups[group] = dict(runs=runs)
            if group.startswith("block-"):
                groups[group].update(load_before=[1.2, 1.5, 1.4], load_after=[1.1, 1.4, 1.5])
        self.report = dict(schema=bench.DENSE_SCHEMA if self.dense else bench.SCHEMA,
                           revision="a" * 40, version="2.0.0-aaaa",
                           platform="macOS ARM64 test fixture", root=str(ROOT), out=str(OUT), cc=CC, objdump=OBJDUMP,
                           settings=bench.common_settings(ROOT, OUT, CC),
                           toolchain=dict.fromkeys(bench.transfer.TOOLCHAIN, "a" * 64),
                           files=self.files, builds=builds, sites=sites, links=links, groups=groups,
                           **bench.summarize(groups, sites, links, self.dense))

    def read(self, name):
        return (self.capture / name).read_bytes()

    def retain(self, name, raw):
        path = self.capture / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(raw)
        self.files[name] = bench.sha256(raw)

    def verify(self, **options):
        (self.capture / "results.json").write_text(json.dumps(self.report), encoding="utf-8")
        with (patch.object(bench.subprocess, "run", side_effect=AssertionError("verification is offline")),
              patch.object(bench, "GAME", self.capture / "unavailable")):
            return bench.verify(self.capture, **options)


class EvidenceTest(CaptureFixture):
    def test_moved_capture_keeps_timings_for_unreached_paths(self):
        verified = self.verify()
        counts = verified["coverage"]["5000000"]
        self.assertEqual(counts["math"]["math"]["status"], "no-emission")
        self.assertEqual(counts["multi"]["math"]["status"], "hit")
        self.assertEqual(counts["multi"]["advance"]["status"], "no-hit")
        self.assertEqual(counts["multi"]["multi"]["status"], "no-hit")
        self.assertEqual(verified["paired"]["5000000"]["multi_vs_math"], {"wins": 0, "median_ratio": 1.5})
        csv_path = self.capture.parent / "verified.csv"
        bench.export_csv(verified, csv_path)
        with csv_path.open(encoding="utf-8", newline="") as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 64)
        self.assertEqual(set(Counter((row["n"], row["arm"], row["position"]) for row in rows).values()), {2})
        row = next(row for row in rows if row["arm"] == bench.LABELS["multi"])
        self.assertEqual((row["load_before_1m"], row["advance_status"]), ("1.2", "no-hit"))
        self.assertNotIn("dense_status", row)
        with self.assertRaisesRegex(ValueError, "schema"):
            self.verify(dense=True)

    def test_retained_counters_and_numeric_branch_targets_are_checked(self):
        name = "probe-multi-probe-1000.err"
        original = self.read(name)
        self.retain(name, original.replace(b"length=2", b"length=3"))
        with self.assertRaisesRegex(ValueError, "stock commit totals"):
            self.verify()
        self.retain(name, original)
        arm = "multi"
        text = disassembly(arm).replace(b"0x100000330", b"0x100000320")
        self.retain(f"{arm}.disassembly", text)
        with self.assertRaisesRegex(ValueError, "linked branches"):
            self.verify()
        self.report["links"][arm] = bench.linked_edges(arm, HEADER, text, self.report["sites"][arm])
        self.report.update(bench.summarize(self.report["groups"], self.report["sites"], self.report["links"]))
        self.assertEqual(self.verify()["coverage"]["1000"][arm]["advance"]["status"], "link-gap")


class DenseEvidenceTest(CaptureFixture):
    dense = True

    def test_dense_panel_is_verified_and_exported_offline(self):
        verified = self.verify()
        self.assertEqual(tuple(verified["median_ms"]["1000"]), ("wpo", "multi", "dense", "c"))
        for arm in ("wpo", "multi", "dense"):
            settings = verified["builds"][arm]["settings"]
            self.assertEqual(settings["BENDER_WPO_ARRAY_DENSE"], "1" if arm == "dense" else "0")
            self.assertEqual(settings["BENDER_WPO_ARRAY_MULTI"], "0" if arm == "wpo" else "1")
        for n in bench.SIZES:
            counts = verified["coverage"][str(n)]
            self.assertEqual(counts["multi"]["dense"]["status"], "disabled")
            self.assertEqual(counts["dense"]["dense"], dict(sites=1, linked_sites=1, commits=3, status="hit"))
        self.assertEqual(verified["paired"]["5000000"]["dense_vs_multi"], {"wins": 0, "median_ratio": 1.5})
        csv_path = self.capture.parent / "verified.csv"
        bench.export_csv(verified, csv_path)
        with csv_path.open(encoding="utf-8", newline="") as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 64)
        self.assertEqual(set(Counter((row["n"], row["arm"], row["position"]) for row in rows).values()), {2})
        row = next(row for row in rows if row["arm"] == bench.LABELS["dense"])
        self.assertEqual((row["dense_status"], row["dense_commits"]), ("hit", "3"))

    def test_dense_marker_on_energy_cannot_qualify_advance(self):
        arm = "dense"
        native = bench.generated_files(arm)[1]
        marker = bench.DENSE_MARKER + b"\n"
        source = self.read(native).replace(marker, b"")
        source = source.replace(b"if (nx_wpo_unboxed_3", marker + b"if (nx_wpo_unboxed_3")
        self.retain(native, source)
        sites = bench.generated_sites(arm, source, self.read(bench.manifest_file(arm)), self.dense)
        self.retain(bench.probe_source(arm), bench.instrument(source, sites))
        self.report["sites"][arm] = sites
        with self.assertRaisesRegex(ValueError, r"dense N=1000:.*no-emission"):
            self.verify()

    def test_dense_marker_is_rejected_in_controls(self):
        native = bench.generated_files("multi")[1]
        source = self.read(native).replace(bench.SHARED_MARKER, bench.SHARED_MARKER + b"\n" + bench.DENSE_MARKER, 1)
        self.retain(native, source)
        with self.assertRaisesRegex(ValueError, "multi: dense marker with switch disabled"):
            self.verify()

    def test_dense_advance_needs_positive_commits_at_each_size(self):
        arm = "dense-probe"
        n = bench.SIZES[-1]
        self.retain(bench.run_files("probe", arm, n)[1],
                    b"wpo-unboxed length=2\nnbody-site 0=2\nnbody-site 1=0\n")
        run = next(run for run in self.report["groups"]["probe"]["runs"] if run["n"] == n and run["arm"] == arm)
        run.update(length_hits=2, write_commits=0, site_hits=[2, 0])
        with self.assertRaisesRegex(ValueError, rf"dense N={n}:.*no-hit"):
            self.verify()

    def test_dense_advance_needs_a_linked_call_in_both_images(self):
        for arm in ("dense", "dense-probe"):
            with self.subTest(arm=arm):
                name = f"{arm}.disassembly"
                text = self.read(name)
                without_advance = text.replace(b"0x100000330", b"0x100000320")
                self.retain(name, without_advance)
                sites = self.report["sites"]["dense"]
                self.report["links"][arm] = bench.linked_edges(arm, HEADER, without_advance, sites)
                with self.assertRaisesRegex(ValueError, r"dense N=1000:.*link-gap"):
                    self.verify()
                self.retain(name, text)
                self.report["links"][arm] = bench.linked_edges(arm, HEADER, text, sites)


if __name__ == "__main__":
    unittest.main()

"""AI-authored offline checks for exporting retained VM chain evidence."""
import contextlib
import csv
import hashlib
import io
import json
from pathlib import Path
import runpy
import struct
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
export = runpy.run_path(str(ROOT / "bench/wpo_chain_report.py"))["export"]
REVISION = "abc1234567" * 4
BITS = struct.pack(">d", 1_333_343_333_350_000.0).hex()


def fixture():
    work = "/original capture"
    build = "/checkout/build"
    cli = build + "/bender"
    identity = [
        ["git", "rev-parse", "HEAD"], [cli, "-v"],
        ["git", "status", "--porcelain"], ["git", "log", "-1", "--format=%h"],
    ]

    def capture(case, expression, target, harness, extra_flags):
        binary = f"{case}/{target}"
        return [
            [cli, "--no-jit", "test/wpo-chain-vm.ben", case + "/chain.c", expression],
            ["ccache", "clang", "-std=c99", "-O2", "-UNDEBUG", "-Wall", "-Wextra",
             "-Wno-unused-function", "-fno-fast-math", "-frounding-math", "-ftrapping-math",
             "-ffp-contract=off", "-Wframe-larger-than=2048", "-Werror", *extra_flags,
             "-I", case, "-I", build, "-I", "src/include", "-I", "src/conf", "-iquote",
             "src/core", harness, build + "/libbender.a", "-lm", "-ldl", "-lpthread", "-o", binary],
            [binary],
        ]

    commands = identity.copy()
    for i, (expr, expected) in enumerate([
        ("(+ u v)", 15), ("(- u v)", 9), ("(/ u v)", 4), ("(+ u 2)", 14),
        ("(- v 2)", 1), ("(* v 2)", 6), ("(/ u 2)", 6),
    ]):
        commands.extend(capture(f"{work}/{i}", expr, "check", "test/wpo-chain-vm.c",
                                [f"-DCHAIN_EXPECTED={expected}"]))
    commands.extend(capture(work, "(* u v)", "check", "test/wpo-chain-vm.c", []))
    commands.extend(capture(work, "(* u v)", "probe", "bench/wpo_chain_vm.c", ["-DCHAIN_PROBE"])[1:])
    commands.extend(capture(work, "(* u v)", "bench", "bench/wpo_chain_vm.c", [])[1:])
    commands.extend(identity)

    probe = [["block", "order", "mode", "calls", "bits", "attempts", "hits"]]
    timed = [["block", "order", "mode", "calls", "bits", "ms"]]
    for block in range(1, 13):
        modes = ["unregistered", "attached"]
        if block % 2 == 0:
            modes.reverse()
        for order, mode in enumerate(modes, 1):
            key = [str(block), str(order), mode, "200000", BITS]
            if mode == "attached":
                elapsed = {11: "2.500000", 12: "3.000000"}.get(block, "1.250000")
                counts = ["199000", "198000"]
            else:
                elapsed, counts = "2.500000", ["0", "0"]
            probe.append(key + counts)
            timed.append(key + [elapsed])
    hashes = {name: hashlib.sha256(name.encode()).hexdigest()
              for name in ("bender", "libbender.a", "bender.h", "check", "probe", "bench")}
    receipt = {"revision": REVISION, "version": "1.0.0-" + REVISION[:9],
               "commands": commands, "sha256": hashes}
    return receipt, probe, timed


class ChainReportTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.directory = Path(directory.name)
        self.destination = self.directory / "export.csv"

    def write_capture(self, receipt, probe, timed):
        files = {"chain.c": b"/* synthetic chain fixture */\n"}
        for name, rows in (("probe.csv", probe), ("samples.csv", timed)):
            text = io.StringIO(newline="")
            csv.writer(text, lineterminator="\n").writerows(rows)
            files[name] = text.getvalue().encode()
        for name, data in files.items():
            (self.directory / name).write_bytes(data)
            receipt["sha256"][name] = hashlib.sha256(data).hexdigest()
        (self.directory / "build.json").write_text(json.dumps(receipt), encoding="utf-8")

    def assert_rejected(self, reason):
        with self.assertRaisesRegex(ValueError, reason):
            export(self.directory, self.destination)
        self.assertFalse(self.destination.exists())

    def test_export_from_only_retained_files(self):
        self.write_capture(*fixture())
        with contextlib.redirect_stdout(io.StringIO()) as summary:
            export(self.directory, self.destination)

        rows = self.destination.read_text().splitlines()
        self.assertEqual(len(rows), 25)
        self.assertEqual(rows[0], "revision,block,order,mode,calls,bits,elapsed_ms,probe_attempts,probe_hits")
        self.assertEqual(rows[1], f"{REVISION},1,1,unregistered,200000,{BITS},2.500000,0,0")
        self.assertEqual(rows[3], f"{REVISION},2,1,attached,200000,{BITS},1.250000,199000,198000")
        self.assertIn("unregistered median: 2.500000 ms", summary.getvalue())
        self.assertIn("attached median: 1.250000 ms", summary.getvalue())
        self.assertIn("attached 10, unregistered 1, ties 1", summary.getvalue())
        with self.assertRaises(FileExistsError):
            export(self.directory, self.destination)
        self.assertEqual(self.destination.read_text().splitlines(), rows)

    def test_tampering_breaks_each_retained_hash(self):
        for name in ("chain.c", "probe.csv", "samples.csv"):
            with self.subTest(name=name):
                self.write_capture(*fixture())
                path = self.directory / name
                path.write_bytes(path.read_bytes() + b"\n")
                self.assert_rejected(f"hash mismatch: {name}")

    def test_bad_identity_or_command_receipt(self):
        for reason, mutate in [
            ("revision/version", lambda r: r.update(version="1.0.0-012345678")),
            ("artifact hashes", lambda r: r["sha256"].pop("libbender.a")),
            ("distinct", lambda r: r["sha256"].update(probe=r["sha256"]["bench"])),
            ("timed compile", lambda r: r["commands"][-6].insert(2, "-DCHAIN_PROBE=0")),
            ("timed compile", lambda r: r["commands"][-6].insert(2, "-DBENDER_CHAIN_HIT()=tick()")),
            ("timed compile", lambda r: r["commands"][-6].insert(2, "@flags.rsp")),
            ("timed compile", lambda r: r["commands"][-6].insert(2, "instrument.c")),
            ("compile/run", lambda r: r["commands"][-8].remove("-DCHAIN_PROBE")),
            ("compile/run", lambda r: r["commands"][-8].insert(2, "-g")),
            ("compile/run", lambda r: r["commands"][-5].__setitem__(0, "/original capture/probe")),
        ]:
            with self.subTest(reason=reason):
                receipt, probe, timed = fixture()
                mutate(receipt)
                self.write_capture(receipt, probe, timed)
                self.assert_rejected(reason)

    def test_resealed_invalid_rows(self):
        cases = [
            ("probe", 0, 5, "ms", "probe.csv layout"),
            ("timed", 0, 5, "hits", "samples.csv layout"),
            ("both", 1, 2, "attached", "unexpected work"),
            ("both", 3, 1, "2", "unexpected work"),
            ("both", 1, 3, "199999", "unexpected work"),
            ("both", 2, 4, "0000000000000000", "checksum"),
            ("probe", 1, 5, "1", "probe counts"),
            ("probe", 1, 6, "1", "probe counts"),
            ("probe", 2, 6, "197999", "probe counts"),
            ("probe", 2, 5, "200001", "probe counts"),
            ("probe", 2, 5, "197999", "probe counts"),
            ("probe", 2, 6, "-1", "probe counts"),
        ]
        cases.extend(("timed", 1, 5, elapsed, "elapsed time") for elapsed in ("0", "-1", "nan", "inf"))
        for kind, row, column, value, reason in cases:
            with self.subTest(kind=kind, row=row, column=column, value=value):
                receipt, probe, timed = fixture()
                if kind != "timed":
                    probe[row][column] = value
                if kind != "probe":
                    timed[row][column] = value
                self.write_capture(receipt, probe, timed)
                self.assert_rejected(reason)

        receipt, probe, timed = fixture()
        self.write_capture(receipt, probe[:-2], timed[:-2])
        self.assert_rejected("layout")


if __name__ == "__main__":
    unittest.main()
